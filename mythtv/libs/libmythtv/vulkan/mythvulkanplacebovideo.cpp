// C++
#include <algorithm>
#include <cstring>
#include <unistd.h>

// Qt
#include <QGuiApplication>
#include <QVulkanInstance>

// MythTV
#include "libmythbase/mythlogging.h"
#include "libmythui/mythdisplay.h"
#include "libmythui/mythmainwindow.h"
#include "libmythui/vulkan/mythcombobuffervulkan.h"
#include "libmythui/vulkan/mythdebugvulkan.h"
#include "libmythui/vulkan/mythpaintervulkan.h"
#include "libmythui/vulkan/mythshadersvulkan.h"
#include "libmythui/vulkan/mythshadervulkan.h"
#include "libmythui/vulkan/mythuniformbuffervulkan.h"
#include "libmythui/vulkan/mythwindowvulkan.h"
#include "vulkan/mythvulkanplacebovideo.h"

#if CONFIG_VAAPI
extern "C"
{
#include "libavutil/hwcontext.h"
#include "libavutil/hwcontext_vaapi.h"
#include <va/va.h>
#include <va/va_drmcommon.h>
}
#endif

#if CONFIG_NVDEC
// clang-format off
extern "C"
{
#include "libavutil/log.h"
#define FFNV_LOG_FUNC(logctx, msg, ...)                 \
    av_log(logctx, AV_LOG_ERROR, msg, __VA_ARGS__)
#define FFNV_DEBUG_LOG_FUNC(logctx, msg, ...)           \
    av_log(logctx, AV_LOG_DEBUG, msg, __VA_ARGS__)
#include <ffnvcodec/dynlink_loader.h>
#include "libavutil/hwcontext_cuda.h"
}
// clang-format on
#endif

#if CONFIG_DRM
#include <libdrm/drm_fourcc.h>
extern "C"
{
#include "libavutil/hwcontext_drm.h"
}
#endif

extern "C"
{
#include <libplacebo/log.h>
#include <libplacebo/renderer.h>
#include <libplacebo/utils/upload.h>
#include <libplacebo/vulkan.h>
}

#define LOC QString("VKPlaceboVid: ")

namespace
{
const char* PlSysName(pl_color_system sys)
{
    switch (sys)
    {
        case PL_COLOR_SYSTEM_BT_601:
          return "BT.601";
        case PL_COLOR_SYSTEM_BT_709:
          return "BT.709";
        case PL_COLOR_SYSTEM_SMPTE_240M:
          return "SMPTE-240M";
        case PL_COLOR_SYSTEM_BT_2020_NC:
          return "BT.2020-ncl";
        case PL_COLOR_SYSTEM_BT_2020_C:
          return "BT.2020-cl";
        case PL_COLOR_SYSTEM_RGB:
          return "RGB";
        case PL_COLOR_SYSTEM_YCGCO:
          return "YCgCo";
        default:
          return "Unknown";
    }
}

const char* PlLevelsName(pl_color_levels levels)
{
    switch (levels)
    {
        case PL_COLOR_LEVELS_LIMITED:
          return "limited";
        case PL_COLOR_LEVELS_FULL:
          return "full";
        default:
          return "unknown";
    }
}

const char* PlPrimariesName(pl_color_primaries prim)
{
    switch (prim)
    {
        case PL_COLOR_PRIM_BT_601_525:
          return "BT.601 (525)";
        case PL_COLOR_PRIM_BT_601_625:
          return "BT.601 (625)";
        case PL_COLOR_PRIM_BT_709:
          return "BT.709";
        case PL_COLOR_PRIM_BT_2020:
          return "BT.2020";
        case PL_COLOR_PRIM_DCI_P3:
          return "DCI-P3";
        case PL_COLOR_PRIM_DISPLAY_P3:
          return "Display-P3";
        default:
          return "Unknown";
    }
}

const char* PlTransferName(pl_color_transfer trc)
{
    switch (trc)
    {
        case PL_COLOR_TRC_BT_1886:
          return "BT.1886";
        case PL_COLOR_TRC_SRGB:
          return "sRGB";
        case PL_COLOR_TRC_LINEAR:
          return "Linear";
        case PL_COLOR_TRC_GAMMA22:
          return "Gamma 2.2";
        case PL_COLOR_TRC_GAMMA28:
          return "Gamma 2.8";
        case PL_COLOR_TRC_PQ:
          return "PQ (HDR10)";
        case PL_COLOR_TRC_HLG:
          return "HLG";
        default:
          return "Unknown";
    }
}
} // anonymous namespace

static void pl_vulkan_log_cb(void* /*priv*/, enum pl_log_level level,
                             const char* msg)
{
    switch (level)
    {
        case PL_LOG_FATAL:
        case PL_LOG_ERR:
          LOG(VB_GENERAL, LOG_ERR, LOC + QString("[ERR] %1").arg(msg));
          break;
        case PL_LOG_WARN:
          LOG(VB_PLAYBACK, LOG_WARNING, LOC + QString("[WARN] %1").arg(msg));
          break;
        case PL_LOG_INFO:
          LOG(VB_PLAYBACK, LOG_INFO, LOC + QString("[INFO] %1").arg(msg));
          break;
        default:
          LOG(VB_PLAYBACK, LOG_DEBUG, LOC + QString("[DBG] %1").arg(msg));
          break;
    }
}

MythVulkanPlaceboVideo::MythVulkanPlaceboVideo(MythVulkanObject* Vulkan,
                                               MythVideoColourSpace* ColourSpace,
                                               MythVideoBounds* Bounds,
                                               const MythVideoProfilePtr& VideoProfile,
                                               const QString& Profile)
    : MythVideoGPU(Vulkan->Render(), ColourSpace, Bounds, VideoProfile, Profile)
    , MythVulkanObject(Vulkan)
{
    // Verify that both the colourspace tracker and Vulkan device handles are
    // valid before initializing the video renderer.
    if (!m_videoColourSpace || !IsValidVulkan())
        return;

    connect(m_vulkanRender, &MythRenderVulkan::DoFreeResources, this,
            &MythVulkanPlaceboVideo::DoFreeResources);

    // Initialize the libplacebo Vulkan context and the quad blitter pipeline
    // used to composite the rendered video texture into QVulkanWindow.
    if (!InitPlacebo() || !InitBlitPipeline())
    {
        LOG(VB_GENERAL, LOG_ERR,
            LOC + "Failed to initialize Vulkan libplacebo video renderer");
        CleanupBlitPipeline();
        CleanupPlacebo();
        return;
    }

    // Advertise hardware picture adjustment support (brightness, contrast,
    // saturation, and hue) handled by libplacebo.
    m_videoColourSpace->SetSupportedAttributes
        (static_cast<PictureAttributeSupported>(kPictureAttributeSupported_Brightness |
                                                kPictureAttributeSupported_Contrast |
                                                kPictureAttributeSupported_Colour |
                                                kPictureAttributeSupported_Hue));

    m_valid = true;
}

MythVulkanPlaceboVideo::~MythVulkanPlaceboVideo()
{
     if (IsValidVulkan() && m_vulkanFuncs &&
         m_vulkanWindow->graphicsQueue())
     {
        m_vulkanFuncs->vkQueueWaitIdle(m_vulkanWindow->graphicsQueue());
     }

    MythVulkanPlaceboVideo::ResetFrameFormat();
    CleanupBlitPipeline();
    CleanupPlacebo();
}

void MythVulkanPlaceboVideo::DoFreeResources()
{
    if (IsValidVulkan() && m_vulkanFuncs &&
        m_vulkanWindow->graphicsQueue())
    {
        m_vulkanFuncs->vkQueueWaitIdle(m_vulkanWindow->graphicsQueue());
    }

    ResetFrameFormat();
    CleanupBlitPipeline();
    CleanupPlacebo();

    m_vulkanDevice = VK_NULL_HANDLE;
    m_vulkanFuncs  = nullptr;
    m_lastSwapSize = { 0, 0 };
}

bool MythVulkanPlaceboVideo::EnsureVulkanReady()
{
    if (!m_vulkanRender || !m_vulkanWindow || !m_vulkanWindow->isExposed())
        return false;

    VkDevice currentDev = m_vulkanWindow->device();
    if (!currentDev || !m_vulkanWindow->defaultRenderPass() ||
        m_vulkanWindow->swapChainImageSize().isEmpty())
    {
        return false;
    }

    if (currentDev != m_vulkanDevice || !m_plRenderer || !m_blitPipeline)
    {
        m_vulkanDevice = currentDev;
        m_vulkanFuncs =
            m_vulkanWindow->vulkanInstance()->deviceFunctions(m_vulkanDevice);
        m_lastSwapSize  = { 0, 0 };
        m_outputTexSize = { 0, 0 };

        if (!m_vulkanFuncs || !InitPlacebo() || !InitBlitPipeline())
        {
            CleanupBlitPipeline();
            CleanupPlacebo();
            return false;
        }
    }

    return true;
}

bool MythVulkanPlaceboVideo::InitPlacebo()
{
    if (m_plRenderer)
        return true;

    // Create the libplacebo logger routed to MythTV's logging system.
    struct pl_log_params logParams = {};
    logParams.log_cb               = pl_vulkan_log_cb;
    logParams.log_level            = VERBOSE_LEVEL_CHECK(VB_PLAYBACK, LOG_DEBUG)
                                     ? PL_LOG_DEBUG
                                     : PL_LOG_INFO;

    m_plLog = pl_log_create(PL_API_VER, &logParams);
    if (!m_plLog)
        return false;

    // Query the physical device feature chain, keeping only the features that
    // are valid without extra VkDeviceCreateInfo pNext structs in Qt5's
    // QVulkanWindow (using standard fences instead of timeline semaphores).
    // Enable both hostQueryReset and timelineSemaphore required by libplacebo
    // v7.360+, and pass the corresponding KHR/EXT extension names in
    // s_devExts so libplacebo resolves the extension function pointers.
    VkPhysicalDeviceVulkan12Features features12 {};
    features12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    features12.hostQueryReset    = VK_TRUE;
    features12.timelineSemaphore = VK_TRUE;

    VkPhysicalDeviceFeatures2 features2 {};
    features2.sType    = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    features2.pNext    = &features12;
    features2.features = m_vulkanRender->GetPhysicalDeviceFeatures();

    static const std::array<const char*, 9> s_devExts = {
        VK_KHR_SWAPCHAIN_EXTENSION_NAME,    "VK_EXT_host_query_reset",
        "VK_KHR_timeline_semaphore",        "VK_KHR_push_descriptor",
        "VK_KHR_sampler_ycbcr_conversion",  "VK_EXT_external_memory_dma_buf",
        "VK_EXT_image_drm_format_modifier", "VK_KHR_external_memory_fd",
        "VK_KHR_external_semaphore_fd",
    };

    // Import the existing Vulkan instance, physical device, logical device,
    // and graphics queue owned by QVulkanWindow into libplacebo.
    auto*                          qInst = m_vulkanWindow->vulkanInstance();
    struct pl_vulkan_import_params importParams = {};
    importParams.instance = qInst->vkInstance();
    importParams.get_proc_addr = [](VkInstance /*inst*/, const char* name)
    {
        auto* vkInst = MythRenderVulkan::GetVulkanRender()
                           ->GetVulkanWindow()
                           ->vulkanInstance();
        return vkInst->getInstanceProcAddr(name);
    };
    importParams.phys_device    = m_vulkanWindow->physicalDevice();
    importParams.device         = m_vulkanDevice;
    importParams.extensions     = s_devExts.data();
    importParams.num_extensions = static_cast<int>(s_devExts.size());
    importParams.queue_graphics.index =
        m_vulkanWindow->graphicsQueueFamilyIndex();
    importParams.queue_graphics.count = 1;
    importParams.features             = &features2;

    m_plVulkan = pl_vulkan_import(m_plLog, &importParams);
    if (!m_plVulkan || !m_plVulkan->gpu)
    {
        LOG(VB_GENERAL, LOG_ERR, LOC + "pl_vulkan_import failed");
        CleanupPlacebo();
        return false;
    }

    // Create the high-level libplacebo image renderer on top of the imported
    // Vulkan GPU handle.
    m_plRenderer = pl_renderer_create(m_plLog, m_plVulkan->gpu);
    if (!m_plRenderer)
    {
        CleanupPlacebo();
        return false;
    }

    LOG(VB_GENERAL, LOG_INFO, LOC + "Initialized libplacebo Vulkan renderer");

    LOG(VB_PLAYBACK, LOG_INFO,
        LOC + QString("%1 scaler so using %2 quality rendering parameters.")
        .arg(m_bicubicUpsize ? "Bicubic" : "Bilinear")
        .arg(m_bicubicUpsize ? "High" : "Default"));

    return true;
}

void MythVulkanPlaceboVideo::CleanupPlacebo()
{
    CleanupNVDECInterop();
#if CONFIG_NVDEC
    if (m_cudaFuncs)
    {
        auto* cu = static_cast<CudaFunctions*>(m_cudaFuncs);
        cuda_free_functions(&cu);
        m_cudaFuncs = nullptr;
    }
#endif

    if (m_plVulkan && m_plVulkan->gpu)
    {
        if (m_texHeld && m_plOutputTex)
        {
            struct pl_vulkan_release_params relParams = {};
            relParams.tex                             = m_plOutputTex;
            relParams.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            pl_vulkan_release_ex(m_plVulkan->gpu, &relParams);
            m_texHeld = false;
        }

        if (m_holdSem.sem && m_vulkanFuncs && m_vulkanDevice)
        {
            m_vulkanFuncs->vkDestroySemaphore(m_vulkanDevice,
                                              m_holdSem.sem,
                                              nullptr);
            m_holdSem = { VK_NULL_HANDLE, 0 };
        }

        for (auto it = m_vaapiCache.begin(); it != m_vaapiCache.end(); ++it)
        {
            for (auto& p : it->planes)
            {
                if (p)
                    pl_tex_destroy(m_plVulkan->gpu, &p);
            }
        }
        m_vaapiCache.clear();
        m_activePlanes.fill(nullptr);

        for (auto& plane : m_plPlanes)
        {
            if (plane)
                pl_tex_destroy(m_plVulkan->gpu, &plane);
        }

        if (m_plOutputTex)
            pl_tex_destroy(m_plVulkan->gpu, &m_plOutputTex);
        if (m_nvdecStagingBuf)
            pl_buf_destroy(m_plVulkan->gpu, &m_nvdecStagingBuf);
    }
    if (m_plRenderer)
        pl_renderer_destroy(&m_plRenderer);
    if (m_plVulkan)
        pl_vulkan_destroy(&m_plVulkan);
    if (m_plLog)
        pl_log_destroy(&m_plLog);
}

void MythVulkanPlaceboVideo::CleanupNVDECInterop()
{
#if CONFIG_NVDEC
    if (m_cudaFuncs && (m_cudaExtDevPtr || m_cudaExtMem))
    {
        auto*      cu    = static_cast<CudaFunctions*>(m_cudaFuncs);
        CUcontext  dummy = nullptr;
        const bool pushed =
            m_cudaExtCtx &&
            (cu->cuCtxPushCurrent(static_cast<CUcontext>(m_cudaExtCtx)) ==
             CUDA_SUCCESS);

        if (m_cudaExtDevPtr && cu->cuMemFree)
            cu->cuMemFree(static_cast<CUdeviceptr>(m_cudaExtDevPtr));
        if (m_cudaExtMem && cu->cuDestroyExternalMemory)
            cu->cuDestroyExternalMemory(static_cast<CUexternalMemory>(m_cudaExtMem));

        if (pushed)
            cu->cuCtxPopCurrent(&dummy);

        if (m_cudaDevRef)
        {
            auto* ref = static_cast<AVBufferRef*>(m_cudaDevRef);
            av_buffer_unref(&ref);
            m_cudaDevRef = nullptr;
        }
    }
#endif
    m_cudaExtDevPtr = 0;
    m_cudaExtMem    = nullptr;
    m_cudaExtCtx    = nullptr;
}

bool MythVulkanPlaceboVideo::InitBlitPipeline()
{
    // Create the textured quad shader (DefaultVertex450 + DefaultFragment450)
    // used to composite the libplacebo output texture into QVulkanWindow.
    if (!m_blitShader)
    {
        std::vector<int> stages = { DefaultVertex450, DefaultFragment450 };
        m_blitShader            = MythShaderVulkan::Create(this, stages);
        if (!m_blitShader)
            return false;
    }

    // Create the graphics pipeline with dynamic viewport and scissor states.
    if (!m_blitPipeline)
    {
        QRect viewport(QPoint { 0, 0 }, m_vulkanWindow->size());
        std::vector<VkDynamicState> dynamic = { VK_DYNAMIC_STATE_VIEWPORT,
            VK_DYNAMIC_STATE_SCISSOR };
        m_blitPipeline =
            m_vulkanRender->CreatePipeline(m_blitShader, viewport, dynamic);
        if (!m_blitPipeline)
            return false;
    }

    // Create descriptor pool and uniform buffer for the Set 0 orthographic
    // projection matrix.
    if (!m_projectionPool)
    {
        const auto&                sizes = m_blitShader->GetPoolSizes(0);
        VkDescriptorPoolCreateInfo pool {
            VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, nullptr,     0, 1,
            static_cast<uint32_t>(sizes.size()),           sizes.data()
        };
        if (m_vulkanFuncs->vkCreateDescriptorPool(m_vulkanDevice, &pool,
                                                  nullptr, &m_projectionPool) !=
            VK_SUCCESS)
        {
            return false;
        }
    }

    if (!m_projectionUniform)
    {
        m_projectionUniform =
            MythUniformBufferVulkan::Create(this, sizeof(float) * 16);
        if (!m_projectionUniform)
            return false;
    }

    if (!m_projectionDesc)
    {
        VkDescriptorSetLayout       layout = m_blitShader->GetDescSetLayout(0);
        VkDescriptorSetAllocateInfo alloc {};
        alloc.sType          = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        alloc.descriptorPool = m_projectionPool;
        alloc.descriptorSetCount = 1;
        alloc.pSetLayouts        = &layout;
        if (m_vulkanFuncs->vkAllocateDescriptorSets(m_vulkanDevice, &alloc,
                                                    &m_projectionDesc) !=
            VK_SUCCESS)
        {
            return false;
        }

        VkDescriptorBufferInfo buffdesc = m_projectionUniform->GetBufferInfo();
        VkWriteDescriptorSet   write {};
        write.sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet          = m_projectionDesc;
        write.dstBinding      = 0;
        write.descriptorType  = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        write.descriptorCount = 1;
        write.pBufferInfo     = &buffdesc;
        m_vulkanFuncs->vkUpdateDescriptorSets(m_vulkanDevice, 1, &write, 0,
                                              nullptr);
    }

    // Create descriptor pool, descriptor set, and linear sampler for Set 1
    // (the libplacebo output video texture).
    if (!m_texturePool)
    {
        const auto&                sizes = m_blitShader->GetPoolSizes(1);
        VkDescriptorPoolCreateInfo pool {
            VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, nullptr,     0, 1,
            static_cast<uint32_t>(sizes.size()),           sizes.data()
        };
        if (m_vulkanFuncs->vkCreateDescriptorPool(m_vulkanDevice, &pool,
                                                  nullptr,
                                                  &m_texturePool) != VK_SUCCESS)
        {
            return false;
        }
    }

    if (!m_textureDesc)
    {
        VkDescriptorSetLayout       layout = m_blitShader->GetDescSetLayout(1);
        VkDescriptorSetAllocateInfo alloc {};
        alloc.sType          = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        alloc.descriptorPool = m_texturePool;
        alloc.descriptorSetCount = 1;
        alloc.pSetLayouts        = &layout;
        if (m_vulkanFuncs->vkAllocateDescriptorSets(m_vulkanDevice, &alloc,
                                                    &m_textureDesc) !=
            VK_SUCCESS)
        {
            return false;
        }
    }

    if (!m_blitSampler)
    {
        m_blitSampler =
            m_vulkanRender->CreateSampler(VK_FILTER_LINEAR, VK_FILTER_LINEAR);
        if (!m_blitSampler)
            return false;
    }

    return true;
}

void MythVulkanPlaceboVideo::CleanupBlitPipeline()
{
    delete m_projectionUniform;
    m_projectionUniform = nullptr;
    delete m_blitShader;
    m_blitShader = nullptr;

    if (IsValidVulkan())
    {
        if (m_outputImageView)
        {
            m_vulkanFuncs->vkDestroyImageView(m_vulkanDevice, m_outputImageView,
                                              nullptr);
        }
        if (m_blitPipeline)
        {
            m_vulkanFuncs->vkDestroyPipeline(m_vulkanDevice, m_blitPipeline,
                                             nullptr);
        }
        if (m_texturePool)
        {
            m_vulkanFuncs->vkDestroyDescriptorPool(m_vulkanDevice,
                                                   m_texturePool, nullptr);
        }
        if (m_projectionPool)
        {
            m_vulkanFuncs->vkDestroyDescriptorPool(m_vulkanDevice,
                                                   m_projectionPool, nullptr);
        }
        if (m_blitSampler)
        {
            m_vulkanFuncs->vkDestroySampler(m_vulkanDevice, m_blitSampler,
                                            nullptr);
        }
    }

    m_outputImageView = MYTH_NULL_DISPATCH;
    m_blitPipeline    = MYTH_NULL_DISPATCH;
    m_texturePool     = MYTH_NULL_DISPATCH;
    m_textureDesc     = MYTH_NULL_DISPATCH;
    m_projectionPool  = MYTH_NULL_DISPATCH;
    m_projectionDesc  = MYTH_NULL_DISPATCH;
    m_blitSampler     = MYTH_NULL_DISPATCH;
}

void MythVulkanPlaceboVideo::ResetFrameFormat()
{
    if (m_plVulkan && m_plVulkan->gpu)
    {
        if (m_texHeld && m_plOutputTex)
        {
            struct pl_vulkan_release_params relParams = {};
            relParams.tex                             = m_plOutputTex;
            relParams.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            pl_vulkan_release_ex(m_plVulkan->gpu, &relParams);
            m_texHeld = false;
        }
        for (auto it = m_vaapiCache.begin(); it != m_vaapiCache.end(); ++it)
        {
            for (auto& p : it->planes)
            {
                if (p)
                    pl_tex_destroy(m_plVulkan->gpu, &p);
            }
        }
        m_vaapiCache.clear();
        m_vaapiFramesCtx = nullptr;
        m_activePlanes.fill(nullptr);
        for (auto& plane : m_plPlanes)
        {
            if (plane)
                pl_tex_destroy(m_plVulkan->gpu, &plane);
        }
    }
    if (m_plRenderer)
        pl_renderer_flush_cache(m_plRenderer);
    m_planeCount      = 0;
    m_loggedColorInfo = false;
    m_loggedMaxLuma   = -1.0F;
    m_loggedMaxCll    = -1.0F;
    m_loggedMaxFall   = -1.0F;
    m_savedMaxLuma    = 0.0F;
    m_savedMinLuma    = 0.0F;
    m_savedMaxCll     = 0.0F;
    m_savedMaxFall    = 0.0F;
    MythVideoGPU::ResetFrameFormat();
}

void MythVulkanPlaceboVideo::ResetTextures()
{
    if (m_plVulkan && m_plVulkan->gpu)
    {
        if (m_vulkanFuncs && m_vulkanWindow && m_vulkanWindow->graphicsQueue())
            m_vulkanFuncs->vkQueueWaitIdle(m_vulkanWindow->graphicsQueue());

        for (auto it = m_vaapiCache.begin(); it != m_vaapiCache.end(); ++it)
        {
            for (auto& p : it->planes)
            {
                if (p)
                    pl_tex_destroy(m_plVulkan->gpu, &p);
            }
        }
        m_vaapiCache.clear();
        m_vaapiFramesCtx = nullptr;
        m_activePlanes.fill(nullptr);
    }
    if (m_plRenderer)
        pl_renderer_flush_cache(m_plRenderer);
    m_planeCount = 0;
}

void MythVulkanPlaceboVideo::StartFrame()
{
    if (!m_valid || !EnsureVulkanReady())
        return;

    // Tell the renderer that we are requesting a frame start and trigger
    // QVulkanWindow synchronously.
    m_vulkanRender->SetFrameExpected(true);
    QEvent update(QEvent::UpdateRequest);
    QGuiApplication::sendEvent(m_vulkanWindow, &update);
    if (!m_vulkanRender->GetFrameStarted())
        m_vulkanRender->SetFrameExpected(false);
}

bool MythVulkanPlaceboVideo::PrepareVAAPIFrame(MythVideoFrame* Frame)
{
#if CONFIG_VAAPI
    auto* framesRef = reinterpret_cast<AVBufferRef*>(Frame->m_priv.at(1));
    if (!framesRef || !framesRef->data)
        return false;

    auto* hwFrames = reinterpret_cast<AVHWFramesContext*>(framesRef->data);
    if (!hwFrames->device_ctx || !hwFrames->device_ctx->hwctx)
        return false;

    auto* vaDevCtx =
        reinterpret_cast<AVVAAPIDeviceContext*>(hwFrames->device_ctx->hwctx);
    VADisplay vaDpy = vaDevCtx->display;
    auto      vaSurf =
        static_cast<VASurfaceID>(reinterpret_cast<uintptr_t>(Frame->m_buffer));
    if (!vaDpy || vaSurf == VA_INVALID_ID)
        return false;

    const VideoFrameType swType =
        (hwFrames->sw_format == AV_PIX_FMT_P010)
        ? FMT_P010
        : ((hwFrames->sw_format == AV_PIX_FMT_P016) ? FMT_P016 : FMT_NV12);

    if (Frame->m_width != m_videoDim.width() ||
        Frame->m_height != m_videoDim.height() || m_inputType != FMT_VAAPI ||
        m_outputType != swType || hwFrames != m_vaapiFramesCtx)
    {
        ResetFrameFormat();
        m_inputType      = FMT_VAAPI;
        m_outputType     = swType;
        m_videoDim       = QSize(Frame->m_width, Frame->m_height);
        m_vaapiFramesCtx = hwFrames;
    }

    vaSyncSurface(vaDpy, vaSurf);

    const auto surfKey = reinterpret_cast<uintptr_t>(Frame->m_buffer);
    auto       cached  = m_vaapiCache.find(surfKey);
    if (cached == m_vaapiCache.end())
    {
        VADRMPRIMESurfaceDescriptor drmDesc {};
        VAStatus                    status =
            vaExportSurfaceHandle(vaDpy, vaSurf,
                                  VA_SURFACE_ATTRIB_MEM_TYPE_DRM_PRIME_2,
                                  VA_EXPORT_SURFACE_READ_ONLY |
                                  VA_EXPORT_SURFACE_SEPARATE_LAYERS,
                                  &drmDesc);
        if (status != VA_STATUS_SUCCESS || drmDesc.num_layers < 1)
        {
            LOG(VB_GENERAL, LOG_ERR,
                LOC + QString("vaExportSurfaceHandle failed (%1)").arg(status));
            return false;
        }

        const bool is16Bit  = (swType == FMT_P010 || swType == FMT_P016);
        const int  compBits = is16Bit ? 16 : 8;

        VaapiTexEntry entry;
        entry.count = drmDesc.num_layers;

        for (uint32_t i = 0; i < drmDesc.num_layers && i < 4U; ++i)
        {
            const auto&    layer  = *(drmDesc.layers + i);
            const uint32_t objIdx = *(layer.object_index + 0);
            const auto&    obj    = *(drmDesc.objects + objIdx);

            const int numComps = (i == 0U) ? 1 : 2;
            pl_fmt fmt = pl_find_fmt(m_plVulkan->gpu, PL_FMT_UNORM, numComps,
                                     compBits, compBits, PL_FMT_CAP_SAMPLEABLE);
            if (!fmt)
                continue;

            struct pl_tex_params texParams = {};
            texParams.w = (i == 0U) ? Frame->m_width : (Frame->m_width >> 1);
            texParams.h = (i == 0U) ? Frame->m_height : (Frame->m_height >> 1);
            texParams.format                    = fmt;
            texParams.sampleable                = true;
            texParams.import_handle             = PL_HANDLE_DMA_BUF;
            texParams.shared_mem.handle.fd      = obj.fd;
            texParams.shared_mem.size           = obj.size;
            texParams.shared_mem.offset         = *(layer.offset + 0);
            texParams.shared_mem.drm_format_mod = obj.drm_format_modifier;
            texParams.shared_mem.stride_w       = *(layer.pitch + 0);

            entry.planes.at(i) = pl_tex_create(m_plVulkan->gpu, &texParams);
        }

        for (uint32_t o = 0; o < drmDesc.num_objects; ++o)
        {
            const auto& obj = *(drmDesc.objects + o);
            if (obj.fd >= 0)
                close(obj.fd);
        }

        cached = m_vaapiCache.insert(surfKey, entry);
    }

    m_activePlanes = cached->planes;
    m_planeCount   = cached->count;
    m_videoColourSpace->UpdateColourSpace(Frame);
    m_discontinuityCounter = Frame->m_frameCounter;
    m_lastRotation         = Frame->m_rotation;
    m_lastPrimaries        = Frame->m_colorprimaries;
    m_lastTransfer         = Frame->m_colortransfer;
    m_lastChromaLoc        = Frame->m_chromalocation;
    m_lastColorShifted     = true;
    m_lastHdrMetadata      = Frame->m_hdrMetadata;
    return (m_planeCount > 0 && m_activePlanes.at(0) != nullptr);
#else
    (void)Frame;
    return false;
#endif
}

// Transfer an NVDEC (CUDA) decoded frame into libplacebo Vulkan
// textures.  Fast path: allocate a device-local Vulkan pl_buf
// exported via opaque FD and import it into CUDA so cuMemcpy2DAsync
// copies VRAM -> VRAM on-GPU.  Fallback: if external memory
// export/import is unavailable, stage through a host-mapped pl_buf
// (VRAM -> Host RAM -> Vulkan upload).
bool MythVulkanPlaceboVideo::PrepareNVDECFrame(MythVideoFrame* Frame)
{
#if CONFIG_NVDEC
    if (Frame->m_pixFmt != AV_PIX_FMT_CUDA || !Frame->m_buffer ||
        !Frame->m_priv.at(1))
    {
        return false;
    }

    auto* devRef = reinterpret_cast<AVBufferRef*>(Frame->m_priv.at(1));
    if (!devRef || !devRef->data)
        return false;

    auto* hwDevCtx = reinterpret_cast<AVHWDeviceContext*>(devRef->data);
    if (!hwDevCtx->hwctx)
        return false;

    auto* cudaDevCtx = reinterpret_cast<AVCUDADeviceContext*>(hwDevCtx->hwctx);
    if (!cudaDevCtx || !cudaDevCtx->cuda_ctx)
        return false;

    if (!m_cudaFuncs)
    {
        CudaFunctions* loaded = nullptr;
        if (cuda_load_functions(&loaded, nullptr) != 0 || !loaded)
            return false;
        m_cudaFuncs = loaded;
    }
    auto* cu = static_cast<CudaFunctions*>(m_cudaFuncs);

    auto cudaBuffer = reinterpret_cast<CUdeviceptr>(Frame->m_buffer);
    const VideoFrameType swType =
        (Frame->m_swPixFmt == AV_PIX_FMT_NONE)
        ? FMT_NV12
        : MythAVUtil::PixelFormatToFrameType(static_cast<AVPixelFormat>(Frame->m_swPixFmt));
    const bool   is16Bit   = MythVideoFrame::ColorDepth(swType) > 8 ||
                             swType == FMT_P010 || swType == FMT_P016;
    const size_t compBytes = is16Bit ? 2U : 1U;

    if (Frame->m_width != m_videoDim.width() ||
        Frame->m_height != m_videoDim.height() || m_inputType != FMT_NVDEC ||
        m_outputType != swType)
    {
        ResetFrameFormat();
        m_inputType  = FMT_NVDEC;
        m_outputType = swType;
        m_videoDim   = QSize(Frame->m_width, Frame->m_height);
    }

    CUcontext dummy = nullptr;
    cu->cuCtxPushCurrent(cudaDevCtx->cuda_ctx);

    const size_t rowBytes  = static_cast<size_t>(Frame->m_width) * compBytes;
    const size_t lumaBytes = rowBytes * static_cast<size_t>(Frame->m_height);
    const size_t chromaBytes =
        rowBytes * static_cast<size_t>(Frame->m_height >> 1);

    const size_t totalBytes = lumaBytes + chromaBytes;

    // Recreate staging buffer if missing, too small, or CUDA context changed
    if (!m_nvdecStagingBuf || m_nvdecStagingBuf->params.size < totalBytes ||
        (m_cudaExtMem && m_cudaExtCtx != cudaDevCtx->cuda_ctx))
    {
        CleanupNVDECInterop();
        if (m_nvdecStagingBuf)
            pl_buf_destroy(m_plVulkan->gpu, &m_nvdecStagingBuf);

        // 1. Try allocating a device-local Vulkan VRAM buffer exported via FD
        const bool canExportFd =
            (m_plVulkan->gpu->export_caps.buf & PL_HANDLE_FD) &&
            cu->cuImportExternalMemory && cu->cuExternalMemoryGetMappedBuffer;

        if (canExportFd)
        {
            struct pl_buf_params devParams = {};
            devParams.size                 = totalBytes;
            devParams.memory_type          = PL_BUF_MEM_DEVICE;
            devParams.storable             = true;
            devParams.export_handle        = PL_HANDLE_FD;

            m_nvdecStagingBuf = pl_buf_create(m_plVulkan->gpu, &devParams);
            if (m_nvdecStagingBuf &&
                m_nvdecStagingBuf->shared_mem.handle.fd >= 0)
            {
                // Duplicate FD because CUDA takes ownership of the FD
                // passed to cuImportExternalMemory, while libplacebo
                // also closes its own FD.
                const int dupFd =
                    ::dup(m_nvdecStagingBuf->shared_mem.handle.fd);
                if (dupFd >= 0)
                {
                    CUDA_EXTERNAL_MEMORY_HANDLE_DESC extDesc {};
                    extDesc.type = CU_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD;
                    extDesc.handle.fd = dupFd;
                    extDesc.size      = m_nvdecStagingBuf->shared_mem.size;

                    CUexternalMemory extMem = nullptr;
                    if (cu->cuImportExternalMemory(&extMem, &extDesc) ==
                        CUDA_SUCCESS)
                    {
                        CUDA_EXTERNAL_MEMORY_BUFFER_DESC bufDesc {};
                        bufDesc.offset = m_nvdecStagingBuf->shared_mem.offset;
                        bufDesc.size   = totalBytes;

                        CUdeviceptr mappedPtr = 0;
                        if (cu->cuExternalMemoryGetMappedBuffer(&mappedPtr,
                                                extMem,
                                                &bufDesc) == CUDA_SUCCESS)
                        {
                            m_cudaExtMem    = extMem;
                            m_cudaExtDevPtr = static_cast<uint64_t>(mappedPtr);
                            m_cudaExtCtx    = cudaDevCtx->cuda_ctx;
                            m_cudaDevRef    = av_buffer_ref(devRef);
                            LOG(VB_PLAYBACK, LOG_INFO,
                                LOC + QString("NVDEC->Vulkan VRAM interop "
                                              "active (%1 MB)")
                                .arg(totalBytes / (1024 * 1024)));
                        }
                        else
                        {
                            cu->cuDestroyExternalMemory(extMem);
                        }
                    }
                    else
                    {
                        ::close(dupFd);
                    }
                }

                // If CUDA import failed, release the device buffer so
                // host fallback runs
                if (!m_cudaExtDevPtr)
                    pl_buf_destroy(m_plVulkan->gpu, &m_nvdecStagingBuf);
            }
        }

        // Fallback: host-mapped buffer if external memory import
        // isn't supported
        if (!m_nvdecStagingBuf)
        {
            struct pl_buf_params hostParams = {};
            hostParams.size                 = totalBytes;
            hostParams.host_mapped          = true;
            hostParams.memory_type          = PL_BUF_MEM_HOST;
            if (!pl_buf_recreate(m_plVulkan->gpu, &m_nvdecStagingBuf,
                                 &hostParams))
            {
                cu->cuCtxPopCurrent(&dummy);
                return false;
            }
        }
    }

    bool ok = true;
    for (uint i = 0; i < 2U; ++i)
    {
        const int planeH = (i == 0U) ? Frame->m_height : (Frame->m_height >> 1);
        const size_t planeOffset = (i == 0U) ? 0U : lumaBytes;

        CUDA_MEMCPY2D cpy {};
        cpy.srcMemoryType = CU_MEMORYTYPE_DEVICE;
        cpy.srcDevice =
            cudaBuffer + static_cast<CUdeviceptr>(Frame->m_offsets.at(i));
        cpy.srcPitch     = static_cast<size_t>(Frame->m_pitches.at(i));
        cpy.dstPitch     = rowBytes;
        cpy.WidthInBytes = rowBytes;
        cpy.Height       = static_cast<size_t>(planeH);

        if (m_cudaExtDevPtr)
        {
            // Fast path: 100% on-GPU VRAM -> VRAM copy!
            cpy.dstMemoryType = CU_MEMORYTYPE_DEVICE;
            cpy.dstDevice     = static_cast<CUdeviceptr>(m_cudaExtDevPtr) +
                                static_cast<CUdeviceptr>(planeOffset);
        }
        else
        {
            // Fallback path: VRAM -> Host RAM copy
            cpy.dstMemoryType = CU_MEMORYTYPE_HOST;
            cpy.dstHost       = m_nvdecStagingBuf->data + planeOffset;
        }

        if (cu->cuMemcpy2DAsync(&cpy, cudaDevCtx->stream) != CUDA_SUCCESS)
        {
            ok = false;
            break;
        }
    }

    if (ok && cu->cuStreamSynchronize(cudaDevCtx->stream) != CUDA_SUCCESS)
        ok = false;

    cu->cuCtxPopCurrent(&dummy);

    if (!ok)
        return false;

    for (uint i = 0; i < 2U; ++i)
    {
        const int planeW = (i == 0U) ? Frame->m_width : (Frame->m_width >> 1);
        const int planeH = (i == 0U) ? Frame->m_height : (Frame->m_height >> 1);

        struct pl_plane_data data  = {};
        data.type                  = PL_FMT_UNORM;
        data.width                 = planeW;
        data.height                = planeH;
        *(data.component_size + 0) = static_cast<int>(compBytes * 8U);
        *(data.component_map + 0)  = (i == 0U) ? PL_CHANNEL_Y : PL_CHANNEL_CB;
        if (i == 1U)
        {
            *(data.component_size + 1) = static_cast<int>(compBytes * 8U);
            *(data.component_map + 1)  = PL_CHANNEL_CR;
            data.pixel_stride          = compBytes * 2U;
        }
        else
        {
            data.pixel_stride = compBytes;
        }
        data.row_stride = rowBytes;
        data.buf        = m_nvdecStagingBuf;
        data.buf_offset = (i == 0U) ? 0U : lumaBytes;

        if (!pl_upload_plane(m_plVulkan->gpu, nullptr, &m_plPlanes.at(i),
                             &data))
        {
            return false;
        }
    }

    m_planeCount = 2;
    m_videoColourSpace->UpdateColourSpace(Frame);
    m_discontinuityCounter = Frame->m_frameCounter;
    m_lastRotation         = Frame->m_rotation;
    m_lastPrimaries        = Frame->m_colorprimaries;
    m_lastTransfer         = Frame->m_colortransfer;
    m_lastChromaLoc        = Frame->m_chromalocation;
    m_lastColorShifted     = true;
    m_lastHdrMetadata      = Frame->m_hdrMetadata;
    return true;
#else
    (void)Frame;
    return false;
#endif
}

bool MythVulkanPlaceboVideo::PrepareDRMPrimeFrame(MythVideoFrame* Frame)
{
#if CONFIG_DRM
    auto* drmDesc = reinterpret_cast<AVDRMFrameDescriptor*>(Frame->m_buffer);
    if (!drmDesc || drmDesc->nb_layers < 1 || drmDesc->nb_objects < 1)
        return false;

    const uint32_t firstFourcc = drmDesc->layers[0].format;
    const bool     is16Bit =
        (firstFourcc == DRM_FORMAT_P010 || firstFourcc == DRM_FORMAT_P016 ||
         firstFourcc == DRM_FORMAT_R16);
    const bool is3Plane =
        (drmDesc->nb_layers == 3) || (drmDesc->layers[0].nb_planes == 3);
    const VideoFrameType swType =
        is16Bit ? FMT_P010 : (is3Plane ? FMT_YV12 : FMT_NV12);

    if (Frame->m_width != m_videoDim.width() ||
        Frame->m_height != m_videoDim.height() || m_inputType != FMT_DRMPRIME ||
        m_outputType != swType)
    {
        ResetFrameFormat();
        m_inputType  = FMT_DRMPRIME;
        m_outputType = swType;
        m_videoDim   = QSize(Frame->m_width, Frame->m_height);
    }

    const int compBits = is16Bit ? 16 : 8;
    uint      planeIdx = 0;

    for (int l = 0; l < drmDesc->nb_layers && planeIdx < 4U; ++l)
    {
        const AVDRMLayerDescriptor& layer = drmDesc->layers[l];
        for (int p = 0; p < layer.nb_planes && planeIdx < 4U; ++p, ++planeIdx)
        {
            if (m_plPlanes.at(planeIdx))
                pl_tex_destroy(m_plVulkan->gpu, &m_plPlanes.at(planeIdx));

            const AVDRMPlaneDescriptor& plane = layer.planes[p];
            if (plane.object_index < 0 ||
                plane.object_index >= drmDesc->nb_objects)
                continue;

            const AVDRMObjectDescriptor& obj =
                drmDesc->objects[plane.object_index];

            const int numComps = (planeIdx == 0U || is3Plane) ? 1 : 2;
            pl_fmt fmt = pl_find_fmt(m_plVulkan->gpu, PL_FMT_UNORM, numComps,
                                     compBits, compBits, PL_FMT_CAP_SAMPLEABLE);
            if (!fmt)
                continue;

            struct pl_tex_params texParams = {};
            texParams.w =
                (planeIdx == 0U) ? Frame->m_width : (Frame->m_width >> 1);
            texParams.h =
                (planeIdx == 0U) ? Frame->m_height : (Frame->m_height >> 1);
            texParams.format               = fmt;
            texParams.sampleable           = true;
            texParams.import_handle        = PL_HANDLE_DMA_BUF;
            texParams.shared_mem.handle.fd = obj.fd;
            texParams.shared_mem.size      = obj.size;
            texParams.shared_mem.offset    = static_cast<size_t>(plane.offset);
            texParams.shared_mem.drm_format_mod = obj.format_modifier;
            texParams.shared_mem.stride_w = static_cast<size_t>(plane.pitch);

            m_plPlanes.at(planeIdx) =
                pl_tex_create(m_plVulkan->gpu, &texParams);
        }
    }

    // Note: Do NOT close(obj.fd) here! Unlike vaExportSurfaceHandle,
    // AVDRMFrameDescriptor owns the file descriptors for the lifetime of the
    // AVFrame.
    m_planeCount = planeIdx;
    m_videoColourSpace->UpdateColourSpace(Frame);
    m_discontinuityCounter = Frame->m_frameCounter;
    m_lastRotation         = Frame->m_rotation;
    m_lastPrimaries        = Frame->m_colorprimaries;
    m_lastTransfer         = Frame->m_colortransfer;
    m_lastChromaLoc        = Frame->m_chromalocation;
    m_lastColorShifted     = is16Bit;
    m_lastHdrMetadata      = Frame->m_hdrMetadata;
    return (m_planeCount > 0 && m_plPlanes.at(0) != nullptr);
#else
    (void)Frame;
    return false;
#endif
}

void MythVulkanPlaceboVideo::PrepareFrame(MythVideoFrame* Frame,
                                          FrameScanType /*Scan*/)
{
    if (!m_valid || !EnsureVulkanReady())
    {
        if (Frame)
            m_discontinuityCounter = Frame->m_frameCounter;
        return;
    }

    // Paused redraw (Frame == nullptr): re-render existing planes if present
    if (!Frame)
    {
        if (m_plPlanes.at(0) != nullptr || m_activePlanes.at(0) != nullptr)
            RenderWithPlacebo(nullptr);
        return;
    }

    if (Frame->m_type == FMT_NONE || Frame->m_width < 1 || Frame->m_height < 1)
        return;

    if (Frame->m_type == FMT_VAAPI)
    {
        if (PrepareVAAPIFrame(Frame))
            RenderWithPlacebo(Frame);
        return;
    }

    if (Frame->m_type == FMT_NVDEC)
    {
        if (PrepareNVDECFrame(Frame))
            RenderWithPlacebo(Frame);
        return;
    }

    if (Frame->m_type == FMT_DRMPRIME)
    {
        if (PrepareDRMPrimeFrame(Frame))
            RenderWithPlacebo(Frame);
        return;
    }

    if (MythVideoFrame::HardwareFormat(Frame->m_type) || !Frame->m_buffer ||
        !MythVideoFrame::YUVFormat(Frame->m_type))
    {
        return;
    }

    const uint planes = MythVideoFrame::GetNumPlanes(Frame->m_type);
    if (planes < 1 || planes > 3)
        return;

    // Reset cached plane textures if the video resolution or pixel format
    // changed.
    if (Frame->m_width != m_videoDim.width() ||
        Frame->m_height != m_videoDim.height() || Frame->m_type != m_inputType)
    {
        ResetFrameFormat();
        m_inputType  = Frame->m_type;
        m_outputType = Frame->m_type;
        m_videoDim   = QSize(Frame->m_width, Frame->m_height);
    }

    m_planeCount = planes;
    m_videoColourSpace->UpdateColourSpace(Frame);
    m_discontinuityCounter = Frame->m_frameCounter;

    // Snapshot frame colour and HDR metadata for paused redraws.
    m_lastRotation     = Frame->m_rotation;
    m_lastPrimaries    = Frame->m_colorprimaries;
    m_lastTransfer     = Frame->m_colortransfer;
    m_lastChromaLoc    = Frame->m_chromalocation;
    m_lastColorShifted = Frame->m_colorshifted;
    m_lastHdrMetadata  = Frame->m_hdrMetadata;

    const bool isSemiPlanar = MythVideoFrame::FormatIsNV12(Frame->m_type) ||
                              Frame->m_type == FMT_P010 ||
                              Frame->m_type == FMT_P016;
    const bool is16Bit = (MythVideoFrame::ColorDepth(Frame->m_type) > 8) ||
                         Frame->m_type == FMT_P010 || Frame->m_type == FMT_P016;
    const size_t compBytes = is16Bit ? 2U : 1U;

    // Upload each YUV plane directly from CPU memory into a libplacebo Vulkan
    // texture via pl_upload_plane.
    for (uint i = 0; i < planes; ++i)
    {
        int planeW = Frame->m_width;
        int planeH = Frame->m_height;
        if (i > 0)
        {
            if (MythVideoFrame::FormatIs420(Frame->m_type) || isSemiPlanar)
            {
                planeW >>= 1;
                planeH >>= 1;
            }
            else if (MythVideoFrame::FormatIs422(Frame->m_type))
            {
                planeW >>= 1;
            }
        }

        const bool           twoComp = (i == 1U) && isSemiPlanar;
        struct pl_plane_data data    = {};
        data.type                    = PL_FMT_UNORM;
        data.width                   = planeW;
        data.height                  = planeH;

        *(data.component_size + 0) = static_cast<int>(compBytes * 8U);
        *(data.component_pad + 0)  = 0;
        *(data.component_map + 0) =
            (i == 0U) ? PL_CHANNEL_Y
            : (i == 1U ? PL_CHANNEL_CB : PL_CHANNEL_CR);

        if (twoComp)
        {
            *(data.component_size + 1) = static_cast<int>(compBytes * 8U);
            *(data.component_pad + 1)  = 0;
            *(data.component_map + 1)  = PL_CHANNEL_CR;
            data.pixel_stride          = compBytes * 2U;
        }
        else
        {
            data.pixel_stride = compBytes;
        }

        data.row_stride = static_cast<size_t>(Frame->m_pitches.at(i));
        data.pixels     = Frame->m_buffer + Frame->m_offsets.at(i);

        if (!pl_upload_plane(m_plVulkan->gpu, nullptr, &m_plPlanes.at(i),
                             &data))
        {
            LOG(VB_GENERAL, LOG_ERR,
                LOC + QString("pl_upload_plane failed on plane %1").arg(i));
            return;
        }
    }

    // Run libplacebo rendering into our offscreen RGBA target texture before
    // QVulkanWindow begins its swapchain render pass.
    RenderWithPlacebo(Frame);
}

bool MythVulkanPlaceboVideo::RenderWithPlacebo(MythVideoFrame* Frame)
{
    if (!m_plVulkan || !m_plRenderer || m_planeCount == 0U)
        return false;

    const QSize targetSize = m_displayVideoRect.size();
    if (targetSize.isEmpty())
        return false;

    // Recreate the offscreen RGBA output texture and its Vulkan
    // VkImageView whenever the target video display dimensions
    // change.
    if (!m_plOutputTex || m_outputTexSize != targetSize)
    {
        if (m_texHeld && m_plOutputTex)
        {
            struct pl_vulkan_release_params relParams = {};
            relParams.tex                             = m_plOutputTex;
            relParams.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            pl_vulkan_release_ex(m_plVulkan->gpu, &relParams);
            m_texHeld = false;
        }

        // Match QVulkanWindow's 10-bit UNORM swapchain (rgb10a2 = 4
        // bytes/px) first to halve memory bandwidth vs rgba16hf (8
        // bytes/px) on 4K60 iGPUs.
        pl_fmt outFmt = pl_find_named_fmt(m_plVulkan->gpu, "rgb10a2");
        const auto reqCaps =
            static_cast<pl_fmt_caps>(PL_FMT_CAP_RENDERABLE |
                                     PL_FMT_CAP_SAMPLEABLE);

        if (!outFmt || (outFmt->caps & reqCaps) != reqCaps)
        {
            outFmt = pl_find_named_fmt(m_plVulkan->gpu, "bgr10a2");
        }
        if (!outFmt || (outFmt->caps & reqCaps) != reqCaps)
        {
            outFmt = pl_find_fmt(m_plVulkan->gpu, PL_FMT_FLOAT, 4, 16, 16,
                                 reqCaps);
        }
        if (!outFmt)
        {
            outFmt = pl_find_fmt(m_plVulkan->gpu, PL_FMT_UNORM, 4, 8, 8,
                                 reqCaps);
        }
        if (!outFmt)
        {
            LOG(VB_GENERAL, LOG_ERR,
                LOC + "Failed to find suitable libplacebo output format");
            return false;
        }

        struct pl_tex_params texParams = {};
        texParams.w                    = targetSize.width();
        texParams.h                    = targetSize.height();
        texParams.format               = outFmt;
        texParams.sampleable           = true;
        texParams.renderable           = true;

        if (!pl_tex_recreate(m_plVulkan->gpu, &m_plOutputTex, &texParams))
        {
            LOG(VB_GENERAL, LOG_ERR, LOC + "Failed to recreate output pl_tex");
            return false;
        }

        m_outputTexSize = targetSize;

        if (m_outputImageView)
        {
            m_vulkanFuncs->vkDestroyImageView(m_vulkanDevice, m_outputImageView,
                                              nullptr);
            m_outputImageView = MYTH_NULL_DISPATCH;
        }

        VkFormat vkFmt = VK_FORMAT_UNDEFINED;
        VkImage  vkImg =
            pl_vulkan_unwrap(m_plVulkan->gpu, m_plOutputTex, &vkFmt, nullptr);
        if (!vkImg || vkFmt == VK_FORMAT_UNDEFINED)
        {
            LOG(VB_GENERAL, LOG_ERR, LOC + "pl_vulkan_unwrap failed");
            return false;
        }
        m_outputImage = vkImg;

        VkImageViewCreateInfo viewInfo {};
        viewInfo.sType    = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        viewInfo.image    = vkImg;
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format   = vkFmt;
        viewInfo.subresourceRange.aspectMask     = VK_IMAGE_ASPECT_COLOR_BIT;
        viewInfo.subresourceRange.baseMipLevel   = 0;
        viewInfo.subresourceRange.levelCount     = 1;
        viewInfo.subresourceRange.baseArrayLayer = 0;
        viewInfo.subresourceRange.layerCount     = 1;

        if (m_vulkanFuncs->vkCreateImageView(m_vulkanDevice, &viewInfo, nullptr,
                                             &m_outputImageView) != VK_SUCCESS)
        {
            LOG(VB_GENERAL, LOG_ERR,
                LOC + "Failed to create output VkImageView");
            return false;
        }

        VkDescriptorImageInfo imgInfo {};
        imgInfo.sampler     = m_blitSampler;
        imgInfo.imageView   = m_outputImageView;
        imgInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        VkWriteDescriptorSet write {};
        write.sType           = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet          = m_textureDesc;
        write.dstBinding      = 0;
        write.descriptorType  = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        write.descriptorCount = 1;
        write.pImageInfo      = &imgInfo;
        m_vulkanFuncs->vkUpdateDescriptorSets(m_vulkanDevice, 1, &write, 0,
                                              nullptr);
    }

    // Construct the source pl_frame from our uploaded YUV plane textures.
    const VideoFrameType frameFormat =
        (m_inputType == FMT_VAAPI || m_inputType == FMT_DRMPRIME ||
         m_inputType == FMT_NVDEC)
        ? m_outputType
        : (Frame ? Frame->m_type : m_inputType);
    const bool isSemiPlanar = MythVideoFrame::FormatIsNV12(frameFormat) ||
                              frameFormat == FMT_P010 ||
                              frameFormat == FMT_P016;

    struct pl_frame image = {};
    image.num_planes      = static_cast<int>(m_planeCount);
    for (uint i = 0; i < m_planeCount; ++i)
    {
        pl_plane& plane = *(image.planes + i);
        plane.texture   = (m_inputType == FMT_VAAPI) ? m_activePlanes.at(i)
                          : m_plPlanes.at(i);
        if (i == 0U)
        {
            plane.components               = 1;
            *(plane.component_mapping + 0) = PL_CHANNEL_Y;
        }
        else if (isSemiPlanar)
        {
            plane.components               = 2;
            *(plane.component_mapping + 0) = PL_CHANNEL_CB;
            *(plane.component_mapping + 1) = PL_CHANNEL_CR;
        }
        else
        {
            plane.components = 1;
            *(plane.component_mapping + 0) =
                (i == 1U) ? PL_CHANNEL_CB : PL_CHANNEL_CR;
        }
    }

    const int chromaLoc = Frame ? Frame->m_chromalocation : m_lastChromaLoc;
    pl_frame_set_chroma_location(&image,
                                 (chromaLoc == AVCHROMA_LOC_CENTER)
                                 ? PL_CHROMA_CENTER
                                 : ((chromaLoc == AVCHROMA_LOC_TOPLEFT)
                                    ? PL_CHROMA_TOP_LEFT
                                    : PL_CHROMA_LEFT));

#if CONFIG_LIBPLACEBO
    PopulatePlSourceColor(Frame, frameFormat, image);
#endif

    image.crop.x0 = static_cast<float>(m_videoRect.left());
    image.crop.y0 = static_cast<float>(m_videoRect.top());
    image.crop.x1 =
        static_cast<float>(m_videoRect.left() + m_videoRect.width());
    image.crop.y1 =
        static_cast<float>(m_videoRect.top() + m_videoRect.height());

    // Construct the destination pl_frame wrapping m_plOutputTex.
    struct pl_frame target            = {};
    target.num_planes                 = 1;
    pl_plane& dstPlane                = *(target.planes + 0);
    dstPlane.texture                  = m_plOutputTex;
    dstPlane.components               = 4;
    *(dstPlane.component_mapping + 0) = PL_CHANNEL_R;
    *(dstPlane.component_mapping + 1) = PL_CHANNEL_G;
    *(dstPlane.component_mapping + 2) = PL_CHANNEL_B;
    *(dstPlane.component_mapping + 3) = PL_CHANNEL_A;

    target.repr.sys    = PL_COLOR_SYSTEM_RGB;
    target.repr.levels = PL_COLOR_LEVELS_FULL;
    target.repr.alpha  = PL_ALPHA_INDEPENDENT;

    MythDisplay* display =
        HasMythMainWindow() ? GetMythMainWindow()->GetDisplay() : nullptr;
    MythHDRPtr hdrState       = display ? display->GetHDRState() : nullptr;
    const bool hdrPassthrough = hdrState &&
                                (hdrState->m_currentType != MythHDR::SDR) &&
                                (image.color.transfer == PL_COLOR_TRC_PQ ||
                                 image.color.transfer == PL_COLOR_TRC_HLG);

    if (hdrPassthrough)
    {
        target.color.primaries = PL_COLOR_PRIM_BT_2020;
        target.color.transfer  = image.color.transfer;
        target.color.hdr       = image.color.hdr;
    }
    else
    {
        target.color.primaries    = PL_COLOR_PRIM_BT_709;
        target.color.transfer     = PL_COLOR_TRC_GAMMA22;
        target.color.hdr.max_luma = 130.0F;
        target.color.hdr.min_luma = 130.0F / 2500.0F;
    }

    target.crop.x0 = 0.0F;
    target.crop.y0 = 0.0F;
    target.crop.x1 = static_cast<float>(targetSize.width());
    target.crop.y1 = static_cast<float>(targetSize.height());

    // Use fast/default params for standard bilinear playback (crucial
    // for HBR 4Kp60) and only enable EWA Lanczos when High Quality
    // (Bicubic) upscaling is selected.
    const bool isActualUpscale = (targetSize.width() > m_videoDim.width()) ||
                                 (targetSize.height() > m_videoDim.height());
    struct pl_render_params renderParams = (m_bicubicUpsize && isActualUpscale)
                                           ? pl_render_high_quality_params
                                           : pl_render_default_params;
    struct pl_color_map_params colorParams = pl_color_map_high_quality_params;
    struct pl_color_adjustment colorAdjust = pl_color_adjustment_neutral;

    colorParams.tone_mapping_function = &pl_tone_map_spline;
    colorParams.gamut_mapping         = &pl_gamut_map_perceptual;
    colorParams.metadata              = PL_HDR_METADATA_ANY;
    colorParams.contrast_recovery     = 0.0F;

    const int bright =
        m_videoColourSpace->GetPictureAttribute(kPictureAttribute_Brightness);
    const int contr =
        m_videoColourSpace->GetPictureAttribute(kPictureAttribute_Contrast);
    const int sat =
        m_videoColourSpace->GetPictureAttribute(kPictureAttribute_Colour);
    const int hue =
        m_videoColourSpace->GetPictureAttribute(kPictureAttribute_Hue);

    if (bright >= 0)
        colorAdjust.brightness = (static_cast<float>(bright) - 50.0F) / 50.0F;
    if (contr >= 0)
        colorAdjust.contrast = static_cast<float>(contr) / 50.0F;
    if (sat >= 0)
        colorAdjust.saturation = static_cast<float>(sat) / 50.0F;
    if (hue >= 0)
        colorAdjust.hue =
            static_cast<float>(hue) * (-3.6F * 3.14159265F / 180.0F);

    renderParams.color_adjustment   = &colorAdjust;
    renderParams.color_map_params   = &colorParams;
    renderParams.peak_detect_params = nullptr;

    if (hdrPassthrough != m_lastHdrPassthrough ||
        !qFuzzyCompare(image.color.hdr.max_luma, m_loggedMaxLuma) ||
        !qFuzzyCompare(image.color.hdr.max_cll, m_loggedMaxCll) ||
        !qFuzzyCompare(image.color.hdr.max_fall, m_loggedMaxFall))
    {
        m_lastHdrPassthrough = hdrPassthrough;
        m_loggedMaxLuma      = image.color.hdr.max_luma;
        m_loggedMaxCll       = image.color.hdr.max_cll;
        m_loggedMaxFall      = image.color.hdr.max_fall;
        m_loggedColorInfo    = false;
    }

    if (!m_loggedColorInfo)
    {
        m_loggedColorInfo = true;

        const char* outFmtName = (m_plOutputTex && m_plOutputTex->params.format)
                                 ? m_plOutputTex->params.format->name
                                 : "unknown";

        const double hwMaxLuma =
            (hdrPassthrough && hdrState) ? hdrState->GetMaxLuminance() : 0.0;
        const double dispMaxLuma =
            (hwMaxLuma > 0.0) ? hwMaxLuma
            : static_cast<double>(target.color.hdr.max_luma);

        m_osdColorDepth = QString("%1-bit").arg(image.repr.bits.color_depth);
        m_osdColorMatrix =
            QString("%1 (%2)").arg(PlSysName(image.repr.sys),
                                   PlLevelsName(image.repr.levels));
        m_osdPrimaries = PlPrimariesName(image.color.primaries);
        m_osdTransfer  = PlTransferName(image.color.transfer);
        m_osdDisplayFmt =
            QString("%1 (%2)").arg(outFmtName,
                                   PlPrimariesName(target.color.primaries));
        m_osdDisplayLuma =
            (hdrPassthrough && hwMaxLuma <= 0.0)
            ? QString("Unspecified (%1)")
            .arg(PlTransferName(target.color.transfer))
            : QString("%1 nits (%2)")
            .arg(dispMaxLuma, 0, 'f', 0)
            .arg(PlTransferName(target.color.transfer));

        LOG(VB_PLAYBACK, LOG_INFO,
            LOC +
            QString("Video Input  : %1x%2 (%3 -> %4), %5 (sample: %6-bit), "
                    "Matrix: %7, Primaries: %8, Transfer: %9")
            .arg(m_videoDim.width())
            .arg(m_videoDim.height())
            .arg(MythVideoFrame::FormatDescription(m_inputType),
                 MythVideoFrame::FormatDescription(frameFormat),
                 m_osdColorDepth)
            .arg(image.repr.bits.sample_depth)
            .arg(m_osdColorMatrix, m_osdPrimaries, m_osdTransfer));

        if (image.color.transfer == PL_COLOR_TRC_PQ ||
            image.color.transfer == PL_COLOR_TRC_HLG ||
            image.color.hdr.max_luma > 0.0F || image.color.hdr.max_cll > 0.0F)
        {
            const char* tmName = colorParams.tone_mapping_function
                                 ? colorParams.tone_mapping_function->name
                                 : "none";
            const char* gmName = colorParams.gamut_mapping
                                 ? colorParams.gamut_mapping->name
                                 : "none";

            const int minLumaDecimals = (image.color.hdr.min_luma > 0.0F &&
                                         image.color.hdr.min_luma < 0.001F)
                                        ? 4
                                        : 3;
            m_osdHdrLuma =
                QString("%1 - %2 nits")
                .arg(static_cast<double>(image.color.hdr.min_luma), 0, 'f',
                     minLumaDecimals)
                .arg(static_cast<double>(image.color.hdr.max_luma), 0, 'f',
                     0);
            m_osdHdrCll =
                (m_savedMaxCll > 0.0F || m_savedMaxFall > 0.0F)
                ? QString("%1 / %2 nits")
                .arg(static_cast<double>(m_savedMaxCll), 0, 'f', 0)
                .arg(static_cast<double>(m_savedMaxFall), 0, 'f', 0)
                : tr("N/A");
            m_osdToneMap = hdrPassthrough
                           ? tr("Passthrough")
                           : QString("%1 / %2").arg(tmName, gmName);

            LOG(VB_PLAYBACK, LOG_INFO,
                LOC + QString("Video HDR    : Mastering Luma: %1, "
                              "MaxCLL/FALL: %2, Tone/Gamut-map: %3")
                .arg(m_osdHdrLuma, m_osdHdrCll, m_osdToneMap));
        }
        else
        {
            m_osdHdrLuma = tr("SDR");
            m_osdHdrCll  = tr("N/A");
            m_osdToneMap = tr("None");
        }

        const QString dispBrightStr =
            (hdrPassthrough && hwMaxLuma <= 0.0)
            ? QStringLiteral("Unspecified (EDID omits peak nits; 1:1 passthrough)")
            : QString("%1 - %2 cd/m2")
            .arg(static_cast<double>(target.color.hdr.min_luma), 0,
                 'f', 4)
            .arg(dispMaxLuma, 0, 'f', 1);

        LOG(VB_PLAYBACK, LOG_INFO,
            LOC + QString("Display Out  : %1x%2 (tex fmt: %3), "
                          "Matrix: %4 (%5), Primaries: %6, Transfer: %7, "
                          "Display Brightness: %8")
            .arg(targetSize.width())
            .arg(targetSize.height())
            .arg(outFmtName, PlSysName(target.repr.sys),
                 PlLevelsName(target.repr.levels),
                 PlPrimariesName(target.color.primaries),
                 PlTransferName(target.color.transfer),
                 dispBrightStr));
    }

    // Hand off m_plOutputTex between libplacebo and QVulkanWindow's
    // blit pass using pl_vulkan_release_ex / pl_vulkan_hold_ex so
    // libplacebo transitions the image into SHADER_READ_ONLY_OPTIMAL
    // and tracks layout state without stalling the CPU via
    // pl_gpu_finish().
    if (m_texHeld)
    {
        struct pl_vulkan_release_params relParams = {};
        relParams.tex                             = m_plOutputTex;
        relParams.layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        pl_vulkan_release_ex(m_plVulkan->gpu, &relParams);
        m_texHeld = false;
    }

    const bool ok =
        pl_render_image(m_plRenderer, &image, &target, &renderParams);

    if (!m_holdSem.sem)
    {
        VkSemaphoreTypeCreateInfo timelineInfo {};
        timelineInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO;
        timelineInfo.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
        timelineInfo.initialValue  = 0;

        VkSemaphoreCreateInfo semInfo {};
        semInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        semInfo.pNext = &timelineInfo;
        m_vulkanFuncs->vkCreateSemaphore(m_vulkanDevice, &semInfo, nullptr,
                                         &m_holdSem.sem);
        m_holdSem.value = 0;
    }

    if (ok && m_holdSem.sem)
    {
        m_holdSem.value++;
        struct pl_vulkan_hold_params holdParams = {};
        holdParams.tex                          = m_plOutputTex;
        holdParams.layout    = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        holdParams.qf        = VK_QUEUE_FAMILY_IGNORED;
        holdParams.semaphore = m_holdSem;
        m_texHeld            = pl_vulkan_hold_ex(m_plVulkan->gpu, &holdParams);
    }

    if (m_inputType == FMT_VAAPI || m_inputType == FMT_DRMPRIME)
    {
        // Guaranty libplacebo has finished reading m_activePlanes
        // into m_plOutputTex before the surface is returned to FFmpeg
        pl_gpu_finish(m_plVulkan->gpu);
    }
    else
    {
        // Flush (do NOT block CPU with pl_gpu_finish!) — libplacebo and
        // QVulkanWindow submit in-order on the same VkQueue.
        pl_gpu_flush(m_plVulkan->gpu);
    }

    return ok;
}

void MythVulkanPlaceboVideo::RenderFrame(MythVideoFrame* /*Frame*/,
                                         bool /*TopFieldFirst*/,
                                         FrameScanType /*Scan*/,
                                         StereoscopicMode /*StereoOverride*/,
                                         bool /*DrawBorder*/)
{
    if (!m_valid || !EnsureVulkanReady() || !m_outputImageView ||
        !m_vulkanRender->GetFrameStarted())
    {
        return;
    }

    // Update the orthographic projection uniform buffer if the swapchain size
    // changed.
    const QSize swapSize = m_vulkanWindow->swapChainImageSize();
    if (swapSize.isEmpty())
        return;

    if (m_lastSwapSize != swapSize)
    {
        m_lastSwapSize = swapSize;
        QMatrix4x4 proj;
        proj.setToIdentity();
        proj.ortho(QRect(QPoint { 0, 0 }, swapSize));
        proj = m_vulkanWindow->clipCorrectionMatrix() * proj;
        m_projectionUniform->Update(proj.data());
    }

    // Record the full-screen video quad draw into QVulkanWindow's active
    // command buffer.
    VkCommandBuffer cmd = m_vulkanWindow->currentCommandBuffer();
    if (!cmd)
        return;

    VkPipelineLayout layout = m_blitShader->GetPipelineLayout();

    VkViewport viewport {};
    viewport.x        = 0.0F;
    viewport.y        = 0.0F;
    viewport.width    = static_cast<float>(swapSize.width());
    viewport.height   = static_cast<float>(swapSize.height());
    viewport.minDepth = 0.0F;
    viewport.maxDepth = 1.0F;
    m_vulkanFuncs->vkCmdSetViewport(cmd, 0, 1, &viewport);

    VkRect2D scissor {};
    scissor.offset = { 0, 0 };
    scissor.extent = { static_cast<uint32_t>(swapSize.width()),
        static_cast<uint32_t>(swapSize.height()) };
    m_vulkanFuncs->vkCmdSetScissor(cmd, 0, 1, &scissor);

    m_vulkanFuncs->vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                     m_blitPipeline);
    m_vulkanFuncs->vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                           layout, 0, 1, &m_projectionDesc, 0,
                                           nullptr);
    m_vulkanFuncs->vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                           layout, 1, 1, &m_textureDesc, 0,
                                           nullptr);

    // Populate the 128-byte ComboBuffer push constant with an
    // identity transform, m_displayVideoRect destination coordinates,
    // unit UV coords, and full opacity.
    QMatrix4x4 identity;
    std::array<float, 32> pushData{};
    std::copy(identity.constData(), identity.constData() + 16,
              pushData.begin());
    pushData.at(16) = static_cast<float>(m_displayVideoRect.left());
    pushData.at(17) = static_cast<float>(m_displayVideoRect.top());
    pushData.at(18) = static_cast<float>(m_displayVideoRect.left() +
                                         m_displayVideoRect.width());
    pushData.at(19) = static_cast<float>(m_displayVideoRect.top() +
                                         m_displayVideoRect.height());
    pushData.at(20) = 0.0F;
    pushData.at(21) = 0.0F;
    pushData.at(22) = 1.0F;
    pushData.at(23) = 1.0F;
    pushData.at(24) = 1.0F;
    pushData.at(25) = 1.0F;
    pushData.at(26) = 1.0F;
    pushData.at(27) = 1.0F;

    m_vulkanFuncs->vkCmdPushConstants(cmd, layout,
                                      VK_SHADER_STAGE_VERTEX_BIT |
                                      VK_SHADER_STAGE_FRAGMENT_BIT,
                                      0, MYTH_PUSHBUFFER_SIZE, pushData.data());

    m_vulkanFuncs->vkCmdDraw(cmd, 4, 1, 0, 0);
}

void MythVulkanPlaceboVideo::EndFrame()
{
    if (m_valid && IsValidVulkan())
        m_vulkanRender->EndFrame();
}

void MythVulkanPlaceboVideo::ColourSpaceUpdate(bool /*PrimariesChanged*/)
{
    m_loggedColorInfo = false;
}

void MythVulkanPlaceboVideo::GetOSDDebugInfo(QHash<QString, QString>& Map) const
{
    Map["colordepth"]     = m_osdColorDepth;
    Map["colormatrix"]    = m_osdColorMatrix;
    Map["colorprimaries"] = m_osdPrimaries;
    Map["colortransfer"]  = m_osdTransfer;
    Map["hdrluma"]        = m_osdHdrLuma;
    Map["hdrcll"]         = m_osdHdrCll;
    Map["tonemap"]        = m_osdToneMap;
    Map["displayformat"]  = m_osdDisplayFmt;
    Map["displayluma"]    = m_osdDisplayLuma;
}

void MythVulkanPlaceboVideo::PopulatePlSourceColor(const MythVideoFrame* Frame,
                                                   VideoFrameType FrameFormat,
                                                   pl_frame&      Image) const
{
    // Query the active colourspace matrix, level range, and bit depth from
    // MythVideoColourSpace.
    const int csp   = m_videoColourSpace->GetColourSpace();
    const int range = m_videoColourSpace->GetRange();
    const int depth = m_videoColourSpace->GetColourSpaceDepth();

    switch (static_cast<AVColorSpace>(csp))
    {
        case AVCOL_SPC_BT2020_NCL:
          Image.repr.sys = PL_COLOR_SYSTEM_BT_2020_NC;
          break;
        case AVCOL_SPC_BT2020_CL:
          Image.repr.sys = PL_COLOR_SYSTEM_BT_2020_C;
          break;
        case AVCOL_SPC_BT709:
          Image.repr.sys = PL_COLOR_SYSTEM_BT_709;
          break;
        case AVCOL_SPC_SMPTE240M:
          Image.repr.sys = PL_COLOR_SYSTEM_SMPTE_240M;
          break;
        case AVCOL_SPC_YCOCG:
          Image.repr.sys = PL_COLOR_SYSTEM_YCGCO;
          break;
        case AVCOL_SPC_RGB:
          Image.repr.sys = PL_COLOR_SYSTEM_RGB;
          break;
        default:
          Image.repr.sys = PL_COLOR_SYSTEM_BT_601;
          break;
    }

    Image.repr.levels = (range == AVCOL_RANGE_JPEG) ? PL_COLOR_LEVELS_FULL
                        : PL_COLOR_LEVELS_LIMITED;
    Image.repr.alpha  = PL_ALPHA_NONE;

    // Configure component bit depths for 10/12/16-bit formats (such as
    // YUV420P10 and P010) versus standard 8-bit formats.
    if (depth > 8 || MythVideoFrame::ColorDepth(FrameFormat) > 8 ||
        FrameFormat == FMT_P010 || FrameFormat == FMT_P016)
    {
        const int  effectiveDepth = (depth > 8) ? depth : 10;
        const bool colorShifted   = (Frame && Frame->m_type != FMT_VAAPI)
                                    ? Frame->m_colorshifted
                                    : m_lastColorShifted;
        const bool isShifted      = colorShifted || (FrameFormat == FMT_P010);
        if (isShifted)
        {
            Image.repr.bits.sample_depth = effectiveDepth;
            Image.repr.bits.color_depth  = effectiveDepth;
            Image.repr.bits.bit_shift    = 0;
        }
        else
        {
            Image.repr.bits.sample_depth = 16;
            Image.repr.bits.color_depth  = effectiveDepth;
            Image.repr.bits.bit_shift    = 0;
        }
    }
    else
    {
        Image.repr.bits.sample_depth = 8;
        Image.repr.bits.color_depth  = 8;
        Image.repr.bits.bit_shift    = 0;
    }

    // Map the FFmpeg colour primaries and transfer characteristics to
    // libplacebo's colour space representation.
    const int primaries = Frame ? Frame->m_colorprimaries : m_lastPrimaries;
    const int transfer  = Frame ? Frame->m_colortransfer : m_lastTransfer;
    const MythHDRVideoPtr hdrMeta =
        Frame ? Frame->m_hdrMetadata : m_lastHdrMetadata;

    switch (static_cast<AVColorPrimaries>(primaries))
    {
        case AVCOL_PRI_BT2020:
          Image.color.primaries = PL_COLOR_PRIM_BT_2020;
          break;
        case AVCOL_PRI_SMPTE431:
          Image.color.primaries = PL_COLOR_PRIM_DCI_P3;
          break;
        case AVCOL_PRI_SMPTE432:
          Image.color.primaries = PL_COLOR_PRIM_DISPLAY_P3;
          break;
        case AVCOL_PRI_BT470BG:
          Image.color.primaries = PL_COLOR_PRIM_BT_601_625;
          break;
        case AVCOL_PRI_SMPTE170M:
        case AVCOL_PRI_SMPTE240M:
          Image.color.primaries = PL_COLOR_PRIM_BT_601_525;
          break;
        default:
          Image.color.primaries = PL_COLOR_PRIM_BT_709;
          break;
    }

    switch (static_cast<AVColorTransferCharacteristic>(transfer))
    {
        case AVCOL_TRC_SMPTE2084:
          Image.color.transfer = PL_COLOR_TRC_PQ;
          break;
        case AVCOL_TRC_ARIB_STD_B67:
          Image.color.transfer = PL_COLOR_TRC_HLG;
          break;
        case AVCOL_TRC_GAMMA22:
          Image.color.transfer = PL_COLOR_TRC_GAMMA22;
          break;
        case AVCOL_TRC_GAMMA28:
          Image.color.transfer = PL_COLOR_TRC_GAMMA28;
          break;
        case AVCOL_TRC_IEC61966_2_1:
          Image.color.transfer = PL_COLOR_TRC_SRGB;
          break;
        default:
          Image.color.transfer = PL_COLOR_TRC_BT_1886;
          break;
    }

    // Populate HDR10 static mastering display and content light level metadata
    // when available, or provide sensible PQ defaults for tone-mapping.
    if (hdrMeta.get())
    {
        const auto* hdr = hdrMeta.get();
        if (hdr->m_maxMasteringLuminance >= 100 &&
            hdr->m_maxMasteringLuminance <= 10000)
        {
            m_savedMaxLuma = static_cast<float>(hdr->m_maxMasteringLuminance);
            m_savedMinLuma =
                static_cast<float>(hdr->m_minMasteringLuminance) * 0.0001F;
        }
        if (hdr->m_maxContentLightLevel > 0 &&
            hdr->m_maxContentLightLevel <= 10000)
        {
            m_savedMaxCll = static_cast<float>(hdr->m_maxContentLightLevel);
        }
        if (hdr->m_maxFrameAverageLightLevel > 0 &&
            hdr->m_maxFrameAverageLightLevel <= 10000)
        {
            m_savedMaxFall =
                static_cast<float>(hdr->m_maxFrameAverageLightLevel);
        }
    }

    // Apply latched stream metadata first
    if (m_savedMaxLuma > 0.0F)
    {
        Image.color.hdr.max_luma = m_savedMaxLuma;
        Image.color.hdr.min_luma = m_savedMinLuma;
    }
    if (m_savedMaxCll > 0.0F)
        Image.color.hdr.max_cll = m_savedMaxCll;
    if (m_savedMaxFall > 0.0F)
        Image.color.hdr.max_fall = m_savedMaxFall;

    // Provide sensible PQ defaults only if no SEI metadata has arrived yet
    if (Image.color.transfer == PL_COLOR_TRC_PQ &&
        Image.color.hdr.max_luma <= 0.0F)
    {
        Image.color.hdr.max_luma = 1000.0F;
        Image.color.hdr.min_luma = 0.005F;
        if (Image.color.hdr.max_fall <= 0.0F)
            Image.color.hdr.max_fall = 400.0F;
    }

    if (!m_loggedColorInfo && VERBOSE_LEVEL_CHECK(VB_PLAYBACK, LOG_DEBUG))
    {
        LOG(VB_PLAYBACK, LOG_DEBUG,
            LOC + QString("SourceColor: sys=%1 levels=%2 depth=%3/%4 shift=%5 "
                          "prim=%6 trc=%7 max_luma=%8 min_luma=%9 cll=%10 "
                          "fall=%11")
            .arg(Image.repr.sys)
            .arg(Image.repr.levels)
            .arg(Image.repr.bits.color_depth)
            .arg(Image.repr.bits.sample_depth)
            .arg(Image.repr.bits.bit_shift)
            .arg(Image.color.primaries)
            .arg(Image.color.transfer)
            .arg(static_cast<double>(Image.color.hdr.max_luma))
            .arg(static_cast<double>(Image.color.hdr.min_luma))
            .arg(static_cast<double>(Image.color.hdr.max_cll))
            .arg(static_cast<double>(Image.color.hdr.max_fall)));
    }
}

#include "moc_mythvulkanplacebovideo.cpp"
