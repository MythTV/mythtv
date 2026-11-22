// C++
#include <algorithm>
#include <cmath>
#include <cstring>

// Qt
#include <QGuiApplication>
#include <QBrush>
#include <QPen>

// MythTV
#include "libmythbase/mythlogging.h"
#include "mythmainwindow.h"
#include "mythdisplay.h"
#include "mythimage.h"
#include "vulkan/mythshadersvulkan.h"
#include "vulkan/mythshadervulkan.h"
#include "vulkan/mythtexturevulkan.h"
#include "vulkan/mythuniformbuffervulkan.h"
#include "vulkan/mythcombobuffervulkan.h"
#include "vulkan/mythdebugvulkan.h"
#include "vulkan/mythpaintervulkan.h"

#define LOC QString("VulkanPainter: ")

MythPainterVulkan::MythPainterVulkan(MythRenderVulkan* VulkanRender, MythMainWindow* Parent)
  : MythPainterGPU(Parent)
{
    m_transforms.push(QMatrix4x4());
    connect(VulkanRender, &MythRenderVulkan::DoFreeResources, this, &MythPainterVulkan::DoFreeResources);
}

MythPainterVulkan::~MythPainterVulkan()
{
    if (m_vulkan && m_vulkan->IsValidVulkan())
        m_vulkan->Funcs()->vkQueueWaitIdle(m_vulkan->Window()->graphicsQueue());

    Teardown();
    MythPainterVulkan::FreeResources();
    DoFreeResources();
}

void MythPainterVulkan::FreeResources()
{
    ClearCache();
    DeleteTextures();
    MythPainterGPU::FreeResources();
}

/// \brief Free resources before the render device is released.
void MythPainterVulkan::DoFreeResources()
{
    // Wait for the graphics queue to finish all in-flight command buffers
    // before destroying textures, pipelines, shaders, or descriptor pools.
    if (m_vulkan && m_vulkan->IsValidVulkan())
        m_vulkan->Funcs()->vkQueueWaitIdle(
            m_vulkan->Window()->graphicsQueue());

    LOG(VB_GENERAL, LOG_INFO, LOC + "Releasing Vulkan resources");

    // Evict and destroy all cached hardware textures while the logical
    // VkDevice is still valid, preventing use-after-free during destructor
    // teardown.
    ClearCache();
    DeleteTextures();

    // Delete shader wrapper objects and the projection uniform buffer.
    delete m_projectionUniform;
    delete m_textureShader;
    delete m_rectShader;
    delete m_edgeShader;

    // Destroy raw Vulkan pipeline, descriptor pool, sampler, and command buffer
    // handles owned by this painter.
    if (m_vulkan && m_vulkan->IsValidVulkan())
    {
        if (m_texturePipeline)
        {
            m_vulkan->Funcs()->vkDestroyPipeline(
                m_vulkan->Device(), m_texturePipeline, nullptr);
        }
        if (m_rectPipeline)
        {
            m_vulkan->Funcs()->vkDestroyPipeline(
                m_vulkan->Device(), m_rectPipeline, nullptr);
        }
        if (m_edgePipeline)
        {
            m_vulkan->Funcs()->vkDestroyPipeline(
                m_vulkan->Device(), m_edgePipeline, nullptr);
        }
        m_vulkan->Funcs()->vkDestroyDescriptorPool(
            m_vulkan->Device(), m_textureDescriptorPool, nullptr);
        m_vulkan->Funcs()->vkDestroyDescriptorPool(
            m_vulkan->Device(), m_projectionDescriptorPool, nullptr);
        m_vulkan->Funcs()->vkDestroySampler(
            m_vulkan->Device(), m_textureSampler, nullptr);
        if (m_textureUploadCmd)
        {
            m_vulkan->Funcs()->vkFreeCommandBuffers(
                m_vulkan->Device(), m_vulkan->Window()->graphicsCommandPool(),
                1, &m_textureUploadCmd);
        }
    }

    // Reset all member handles and state flags to their initial values.
    m_ready = false;
    delete m_vulkan;
    m_vulkan = nullptr;
    m_projectionDescriptorPool = MYTH_NULL_DISPATCH;
    m_projectionDescriptor = MYTH_NULL_DISPATCH;
    m_projectionUniform = nullptr;
    m_textureShader = nullptr;
    m_rectShader = nullptr;
    m_edgeShader = nullptr;
    m_textureUploadCmd = nullptr;
    m_textureSampler = MYTH_NULL_DISPATCH;
    m_texturePipeline = MYTH_NULL_DISPATCH;
    m_rectPipeline = MYTH_NULL_DISPATCH;
    m_edgePipeline = MYTH_NULL_DISPATCH;
    m_textureDescriptorPool = MYTH_NULL_DISPATCH;
    m_textureDescriptorsCreated = false;
    m_availableTextureDescriptors.clear();
    m_stagedTextures.clear();
    m_queuedTextures.clear();
    m_frameStarted = false;
    m_lastSize = {0, 0};

    LOG(VB_GENERAL, LOG_INFO, LOC + "Finished releasing resources");
}

QString MythPainterVulkan::GetName()
{
    return "Vulkan";
}

bool MythPainterVulkan::SupportsAlpha()
{
    return true;
}

bool MythPainterVulkan::SupportsAnimation()
{
    return true;
}

bool MythPainterVulkan::SupportsClipping()
{
    return false;
}

void MythPainterVulkan::SetClipRect(const QRect ClipRect)
{
    m_clipRect = ClipRect;
}

void MythPainterVulkan::PushTransformation(const UIEffects &Fx, QPointF Center)
{
    QMatrix4x4 newtop = std::as_const(m_transforms).top();
    if (Fx.m_hzoom != 1.0F || Fx.m_vzoom != 1.0F || Fx.m_angle != 0.0F)
    {
        newtop.translate(static_cast<float>(Center.x()), static_cast<float>(Center.y()));
        newtop.scale(Fx.m_hzoom, Fx.m_vzoom);
        newtop.rotate(Fx.m_angle, 0, 0, 1);
        newtop.translate(static_cast<float>(-Center.x()), static_cast<float>(-Center.y()));
    }
    m_transforms.push(newtop);
}

void MythPainterVulkan::PopTransformation()
{
    m_transforms.pop();
}

bool MythPainterVulkan::Ready()
{
    // Return immediately if all Vulkan pipelines and descriptors are already
    // initialized.
    if (m_ready)
        return true;

    // Acquire the active QVulkanWindow and create our MythVulkanObject wrapper
    // once the underlying logical VkDevice has been initialized by Qt.
    if (!m_vulkan)
    {
        auto* render = MythRenderVulkan::GetVulkanRender();
        auto* window = render ? render->GetVulkanWindow() : nullptr;
        if (!window || !window->device() || !window->defaultRenderPass() ||
            window->swapChainImageSize().isEmpty())
        {
            return false;
        }

        m_vulkan = MythVulkanObject::Create(render);
        if (!m_vulkan)
            return false;
    }

    // Create the default textured quad shader (DefaultVertex450 +
    // DefaultFragment450).
    if (!m_textureShader)
    {
        std::vector<int> stages = {DefaultVertex450, DefaultFragment450};
        m_textureShader = MythShaderVulkan::Create(m_vulkan, stages);
        if (!m_textureShader)
            return false;
    }

    // Create the graphics pipeline for textured quads with dynamic viewport
    // and scissor state enabled.
    if (!m_texturePipeline)
    {
        QRect viewport(QPoint{0, 0}, m_vulkan->Window()->size());
        std::vector<VkDynamicState> dynamic = {VK_DYNAMIC_STATE_VIEWPORT,
                                               VK_DYNAMIC_STATE_SCISSOR};
        m_texturePipeline = m_vulkan->Render()->CreatePipeline(
            m_textureShader, viewport, dynamic);
        if (!m_texturePipeline)
            return false;
    }

    // Create the shader and graphics pipeline for hardware-accelerated filled
    // rounded rectangles (DefaultVertex450 + RoundedRectFragment450).
    if (!m_rectShader)
    {
        std::vector<int> stages = {DefaultVertex450, RoundedRectFragment450};
        m_rectShader = MythShaderVulkan::Create(m_vulkan, stages);
        if (!m_rectShader)
            return false;
    }

    if (!m_rectPipeline)
    {
        QRect viewport(QPoint{0, 0}, m_vulkan->Window()->size());
        std::vector<VkDynamicState> dynamic = {VK_DYNAMIC_STATE_VIEWPORT,
                                               VK_DYNAMIC_STATE_SCISSOR};
        m_rectPipeline = m_vulkan->Render()->CreatePipeline(
            m_rectShader, viewport, dynamic);
        if (!m_rectPipeline)
            return false;
    }

    // Create the shader and graphics pipeline for hardware-accelerated rounded
    // rectangle borders/edges (DefaultVertex450 + RoundedEdgeFragment450).
    if (!m_edgeShader)
    {
        std::vector<int> stages = {DefaultVertex450, RoundedEdgeFragment450};
        m_edgeShader = MythShaderVulkan::Create(m_vulkan, stages);
        if (!m_edgeShader)
            return false;
    }

    if (!m_edgePipeline)
    {
        QRect viewport(QPoint{0, 0}, m_vulkan->Window()->size());
        std::vector<VkDynamicState> dynamic = {VK_DYNAMIC_STATE_VIEWPORT,
                                               VK_DYNAMIC_STATE_SCISSOR};
        m_edgePipeline = m_vulkan->Render()->CreatePipeline(
            m_edgeShader, viewport, dynamic);
        if (!m_edgePipeline)
            return false;
    }

    if (!m_projectionDescriptorPool)
    {
        const auto & sizes = m_textureShader->GetPoolSizes(0);
        VkDescriptorPoolCreateInfo pool { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, nullptr,
                                          0, 1, static_cast<uint32_t>(sizes.size()), sizes.data(), };
        if (m_vulkan->Funcs()->vkCreateDescriptorPool(m_vulkan->Device(), &pool, nullptr, &m_projectionDescriptorPool) != VK_SUCCESS)
        {
            LOG(VB_GENERAL, LOG_ERR, LOC + "Failed to create descriptor pool for projection");
            return false;
        }
    }

    if (!m_projectionUniform)
    {
        m_projectionUniform = MythUniformBufferVulkan::Create(m_vulkan, sizeof(float) * 16);
        if (!m_projectionUniform)
            return false;

        m_projection.setToIdentity();
        QRect viewport(QPoint{0, 0}, m_vulkan->Window()->size());
        m_projection.ortho(viewport);
        m_projection = m_vulkan->Window()->clipCorrectionMatrix() * m_projection;
        m_projectionUniform->Update(m_projection.data());
    }

    if (!m_projectionDescriptor)
    {
        // projection is set 0
        VkDescriptorSetLayout layout = m_textureShader->GetDescSetLayout(0);
        VkDescriptorSetAllocateInfo alloc { };
        alloc.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        alloc.descriptorPool = m_projectionDescriptorPool;
        alloc.descriptorSetCount = 1;
        alloc.pSetLayouts = &layout;

        if (m_vulkan->Funcs()->vkAllocateDescriptorSets(m_vulkan->Device(), &alloc, &m_projectionDescriptor) != VK_SUCCESS)
        {
            LOG(VB_GENERAL, LOG_INFO, LOC + "Failed to allocate projection descriptor set");
            return false;
        }

        VkDescriptorBufferInfo buffdesc = m_projectionUniform->GetBufferInfo();

        VkWriteDescriptorSet write { };
        write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        write.dstSet = m_projectionDescriptor;
        write.dstBinding = 0;
        write.dstArrayElement = 0;
        write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        write.descriptorCount = 1;
        write.pBufferInfo = &buffdesc;

        m_vulkan->Funcs()->vkUpdateDescriptorSets(m_vulkan->Device(), 1, &write, 0, nullptr);
    }

    if (!m_textureDescriptorPool)
    {
        const auto & sizes = m_textureShader->GetPoolSizes(1);
        // match total number of individual descriptors with pool size
        std::vector<VkDescriptorPoolSize> adjsizes;
        std::ranges::transform(sizes, std::back_inserter(adjsizes),
                       [](VkDescriptorPoolSize Size){ return VkDescriptorPoolSize { Size.type, MAX_TEXTURE_COUNT }; });
        VkDescriptorPoolCreateInfo pool { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, nullptr,
                                          0, MAX_TEXTURE_COUNT, static_cast<uint32_t>(adjsizes.size()), adjsizes.data(), };
        if (m_vulkan->Funcs()->vkCreateDescriptorPool(m_vulkan->Device(), &pool, nullptr, &m_textureDescriptorPool) != VK_SUCCESS)
        {
            LOG(VB_GENERAL, LOG_ERR, LOC + "Failed to create descriptor pool");
            return false;
        }
    }

    if (!m_textureDescriptorsCreated)
    {
        // transform and sampler are set 1 (projection is set 0)
        VkDescriptorSetLayout layout = m_textureShader->GetDescSetLayout(1);
        m_availableTextureDescriptors.clear();
        for (int i = 0; i < MAX_TEXTURE_COUNT; ++i)
        {
            VkDescriptorSet descset = MYTH_NULL_DISPATCH;
            VkDescriptorSetAllocateInfo alloc { };
            alloc.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
            alloc.descriptorPool = m_textureDescriptorPool;
            alloc.descriptorSetCount = 1;
            alloc.pSetLayouts = &layout;
            VkResult res = m_vulkan->Funcs()->vkAllocateDescriptorSets(m_vulkan->Device(), &alloc, &descset);
            if (res != VK_SUCCESS)
                LOG(VB_GENERAL, LOG_ERR, LOC + "Failed to allocate descriptor set");
            m_availableTextureDescriptors.push_back(descset);
        }

        m_textureDescriptorsCreated = true;
    }

    if (!m_textureSampler)
    {
        m_textureSampler = m_vulkan->Render()->CreateSampler(VK_FILTER_LINEAR, VK_FILTER_LINEAR);
        if (!m_textureSampler)
            return false;
    }

    m_ready = true;
    return true;
}

/*! \brief Begin painting
 *
 * \note MythRenderVulkan must render between calls to startNextFrame and
 * the call to QVulkanWindow::frameReady - this guarantees that the underlying
 * QVulkanWindowRenderer is ready. startNextFrame is triggered by a call to
 * MythWindowVulkan::requestUpdate.
*/
void MythPainterVulkan::Begin(QPaintDevice* /*Parent*/)
{
    // Ensure the Vulkan device, shaders, pipeline, and descriptors are
    // initialized and the swapchain is active before starting a new frame.
    if (!Ready() || m_vulkan->Window()->swapChainImageSize().isEmpty())
    {
        m_frameStarted = false;

        // Ensure MythMainWindow retries once the surface is ready
        if (m_parent)
            m_parent->update();
        return;
    }

    // Reset the active clip rectangle at the start of each frame so previous
    // frame scissor regions do not bleed into the new frame.
    m_clipRect = QRect();

    // Check if the swapchain dimensions changed since the last frame. When the
    // resolution changes, recalculate the CPU/GPU texture cache limits and
    // update the orthographic projection matrix to match the swapchain extent.
    const QSize currentSize = m_viewControl.testFlag(Framebuffer)
                              ? m_vulkan->Window()->size()
                              : m_vulkan->Window()->swapChainImageSize();
    if (!currentSize.isEmpty() && m_lastSize != currentSize)
    {
        static const int s_onehd = 1920 * 1080;
        static const int s_basesize = 64;
        m_lastSize = currentSize;
        float hdscreens =
            (static_cast<float>(m_lastSize.width() + 1) * m_lastSize.height()) /
            s_onehd;
        int cpu = std::max(static_cast<int>(hdscreens * s_basesize), s_basesize);
        int gpu = cpu * 3 / 2;
        SetMaximumCacheSizes(gpu, cpu);

        if (m_projectionUniform)
        {
            m_projection.setToIdentity();
            QRect viewport(QPoint{0, 0}, currentSize);
            m_projection.ortho(viewport);
            m_projection =
                m_vulkan->Window()->clipCorrectionMatrix() * m_projection;
            m_projectionUniform->Update(m_projection.data());
        }
    }

    // Wait for the graphics queue to finish before destroying textures that
    // were marked for deletion during screen transitions, preventing Vulkan
    // validation errors from freeing in-flight descriptors or images.
    if (!m_texturesToDelete.empty())
    {
        m_vulkan->Funcs()->vkQueueWaitIdle(
            m_vulkan->Window()->graphicsQueue());
        DeleteTextures();
    }

    m_frameStarted = true;
}

void MythPainterVulkan::End()
{
    // Abort if the painter is not initialized or Begin() was not
    // called.
    if (!(Ready() && m_frameStarted))
        return;

    // Submit and wait for any pending single-use texture upload
    // commands so all newly created textures are transitioned to
    // shader-read layout before rendering begins, then release their
    // temporary CPU staging buffers.
    if (m_textureUploadCmd)
    {
        m_vulkan->Render()->FinishSingleUseCommandBuffer(m_textureUploadCmd);
        m_textureUploadCmd = nullptr;

        for (auto* texture : m_stagedTextures)
            texture->StagingFinished();
        m_stagedTextures.clear();
    }

    // Nothing to render if no draw calls were queued during this
    // frame.
    if (m_queuedTextures.empty())
    {
        m_frameStarted = false;
        return;
    }

    // When managing the top-level framebuffer directly (no video
    // playback owning the frame), signal MythRenderVulkan to begin
    // the render pass synchronously via a Qt UpdateRequest event.
    if (m_viewControl.testFlag(Framebuffer) &&
        !m_vulkan->Render()->GetFrameStarted())
    {
        m_vulkan->Render()->SetFrameExpected();

        QEvent update(QEvent::UpdateRequest);
        QGuiApplication::sendEvent(m_vulkan->Window(), &update);
        if (!m_vulkan->Render()->GetFrameStarted())
            m_vulkan->Render()->SetFrameExpected(false);
    }

    // Function entry table guard: Ensure the wrapper and driver entry
    // points exist.
    if (!m_vulkan || !m_vulkan->IsValidVulkan() || !m_vulkan->Funcs())
    {
        LOG(VB_GENERAL, LOG_ERR, LOC +
            "Aborting frame composition: Vulkan function pointers are uninitialized.");
        m_queuedTextures.clear();
        m_frameStarted = false;
        return;
    }

    // Retrieve the active frame command buffer.
    VkCommandBuffer currentcmdbuf = m_vulkan->Window()->currentCommandBuffer();

    if (!currentcmdbuf)
    {
        if (VERBOSE_LEVEL_CHECK(VB_GPU, LOG_INFO))
        {
            LOG(VB_GENERAL, LOG_WARNING, LOC +
                "Bypassing draw pass: No active Vulkan command buffer available.");
        }
        m_queuedTextures.clear();
        m_frameStarted = false;

        // Schedule a full UI repaint on the main window / painter window
        // rather than an empty UpdateRequest on QVulkanWindow.
        if (m_parent && m_parent->GetPaintWindow())
            m_parent->GetPaintWindow()->update();
        else if (m_parent)
            m_parent->update();
        return;
    }

    if (VERBOSE_LEVEL_CHECK(VB_GPU, LOG_INFO))
    {
        m_vulkan->Render()->BeginDebugRegion(
            currentcmdbuf, "PAINTER_RENDER",
            MythDebugVulkan::kDebugGreen);
    }

    // Configure the dynamic viewport to cover the current swapchain
    // dimensions so window resizes take effect without recreating the
    // graphics pipelines.
    const QSize swapSize = m_vulkan->Window()->swapChainImageSize();
    const qreal dpr = m_viewControl.testFlag(Framebuffer)
                      ? m_vulkan->Window()->devicePixelRatio()
                      : 1.0;
    const QRect fullScreenRect(QPoint{0, 0}, swapSize);
    VkViewport viewport{};
    viewport.x = 0.0F;
    viewport.y = 0.0F;
    viewport.width = static_cast<float>(swapSize.width());
    viewport.height = static_cast<float>(swapSize.height());
    viewport.minDepth = 0.0F;
    viewport.maxDepth = 1.0F;
    m_vulkan->Funcs()->vkCmdSetViewport(currentcmdbuf, 0, 1, &viewport);

    // Track the last bound pipeline and scissor rectangle to avoid redundant
    // Vulkan state changes between consecutive draw calls.
    VkPipeline lastPipeline = MYTH_NULL_DISPATCH;
    QRect lastScissor;

    // Scale OSD for HDR
    std::array<float, 2> hdrParams{0.0F, 0.0F};
    if (m_parent && m_parent->GetDisplay())
    {
        if (auto hdr = m_parent->GetDisplay()->GetHDRState())
        {
            if (hdr->m_currentType == MythHDR::HDR10)
            {
                const double sdrNits = std::clamp(hdr->GetSDRLuminance(),
                                                  50.0, 1000.0);
                hdrParams = {1.0F, static_cast<float>(sdrNits / 10000.0)};
            }
            else if (hdr->m_currentType == MythHDR::HLG)
            {
                hdrParams = {2.0F, 0.2627F};
            }
        }
    }

    // Iterate through all queued textures and procedural shapes in strict FIFO
    // submission order to preserve the 2D painter's algorithm.
    for (const auto& item : m_queuedTextures)
    {
        // Intersect the requested UI clip rectangle with the swapchain bounds
        // to guarantee non-negative offsets and valid extents for Vulkan.
        QRect scaledClip;
        if (!item.clipRect.isEmpty())
        {
            scaledClip = QRect(qRound(item.clipRect.left() * dpr),
                               qRound(item.clipRect.top() * dpr),
                               qRound(item.clipRect.width() * dpr),
                               qRound(item.clipRect.height() * dpr));
        }
        QRect targetScissor = scaledClip.isEmpty()
                                  ? fullScreenRect
                                  : scaledClip.intersected(fullScreenRect);

        // Skip drawing if the element is completely clipped off-screen.
        if (targetScissor.isEmpty())
            continue;

        // Update the dynamic scissor state if the clip region changed.
        if (targetScissor != lastScissor)
        {
            VkRect2D scissor{};
            scissor.offset.x = targetScissor.left();
            scissor.offset.y = targetScissor.top();
            scissor.extent.width = static_cast<uint32_t>(targetScissor.width());
            scissor.extent.height =
                static_cast<uint32_t>(targetScissor.height());
            m_vulkan->Funcs()->vkCmdSetScissor(currentcmdbuf, 0, 1, &scissor);
            lastScissor = targetScissor;
        }

        // Bind the item's graphics pipeline and global orthographic projection
        // matrix (descriptor set 0) whenever the active pipeline changes.
        if (item.pipeline != lastPipeline)
        {
            m_vulkan->Funcs()->vkCmdBindPipeline(
                currentcmdbuf, VK_PIPELINE_BIND_POINT_GRAPHICS, item.pipeline);
            m_vulkan->Funcs()->vkCmdBindDescriptorSets(
                currentcmdbuf, VK_PIPELINE_BIND_POINT_GRAPHICS, item.layout, 0,
                1, &m_projectionDescriptor, 0, nullptr);
            lastPipeline = item.pipeline;
        }

        // If this draw is a textured quad, bind its combined image
        // sampler (descriptor set 1). Procedural SDF shapes do not
        // use set 1.
        if (item.texture)
        {
            m_vulkan->Funcs()->vkCmdBindDescriptorSets(
                currentcmdbuf, VK_PIPELINE_BIND_POINT_GRAPHICS, item.layout, 1,
                1, &item.texture->m_descriptor, 0, nullptr);
        }

        // Push the 128-byte payload (transform/SDF params, vertex
        // bounds, UV or local coords, and color) to both vertex and
        // fragment stages.
        if (hdrParams[0] > 0.5F)
        {
            std::array<uint8_t, MYTH_PUSHBUFFER_SIZE> pushPayload = item.data;
            std::memcpy(pushPayload.data() + (28 * sizeof(float)),
                        hdrParams.data(), sizeof(hdrParams));
            m_vulkan->Funcs()->vkCmdPushConstants(currentcmdbuf, item.layout,
                     VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                     0, MYTH_PUSHBUFFER_SIZE, pushPayload.data());
        }
        else
        {
            m_vulkan->Funcs()->vkCmdPushConstants(currentcmdbuf, item.layout,
                     VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                                  0, MYTH_PUSHBUFFER_SIZE,
                                                  item.data.data());
        }

        // Emit the 4-vertex triangle strip quad.
        m_vulkan->Funcs()->vkCmdDraw(currentcmdbuf, 4, 1, 0, 0);
    }

    // Close the GPU debug marker region and clear the frame's draw queue.
    if (VERBOSE_LEVEL_CHECK(VB_GPU, LOG_INFO))
        m_vulkan->Render()->EndDebugRegion(currentcmdbuf);

    m_queuedTextures.clear();

    // End the Vulkan render pass and mark the frame ready for presentation if
    // the painter owns the framebuffer lifecycle.
    if (m_viewControl.testFlag(Framebuffer))
        m_vulkan->Render()->EndFrame();

    m_frameStarted = false;
}

void MythPainterVulkan::DrawImage(const QRect Dest, MythImage* Image,
                                  const QRect Source, int Alpha)
{
    // Ignore draw requests if Begin() has not successfully started a frame.
    if (!m_frameStarted)
        return;

    // Retrieve the hardware texture from the cache (or stage a new upload if
    // this MythImage has not been seen or was modified).
    MythTextureVulkan* texture = GetTextureFromCache(Image);
    if (texture)
    {
        // Compute the per-draw push constant payload using MythTextureVulkan,
        // then snapshot it into our FIFO draw queue with the texture pipeline.
        texture->PushData(std::as_const(m_transforms).top(), Source,
                          Dest, Alpha);

        QueuedTexture item{texture,
                           m_texturePipeline,
                           m_textureShader->GetPipelineLayout(),
                           {},
                           m_clipRect};
        if (const void* src = texture->Data())
        {
            std::memcpy(item.data.data(), src, MYTH_PUSHBUFFER_SIZE);
        }
        texture->PopData();

        m_queuedTextures.emplace_back(item);
    }
}

void MythPainterVulkan::DrawRect(const QRect Area, const QBrush& FillBrush,
                                 const QPen& LinePen, int Alpha)
{
    // Delegate standard rectangles to DrawRoundRect with a 1-pixel corner
    // radius, matching MythRenderOpenGL::DrawRect behavior.
    DrawRoundRect(Area, 1, FillBrush, LinePen, Alpha);
}

void MythPainterVulkan::DrawRoundRect(const QRect Area, int CornerRadius,
                                      const QBrush& FillBrush,
                                      const QPen& LinePen, int Alpha)
{
    // Ignore draw requests if Begin() has not started a frame or the area is
    // empty.
    if (!m_frameStarted || Area.isEmpty())
        return;

    // Fall back to the base MythPainter software rasterizer for gradient or
    // pixmap brushes since the hardware SDF shader only takes a single color.
    if (FillBrush.style() > Qt::SolidPattern)
    {
        MythPainter::DrawRoundRect(Area, CornerRadius, FillBrush, LinePen,
                                   Alpha);
        return;
    }

    const bool fill = (FillBrush.style() != Qt::NoBrush);
    const bool edge = (LinePen.style() != Qt::NoPen && LinePen.width() > 0);
    if (!(fill || edge))
        return;

    // Clamp the outer corner radius so it stays within [1.0, min(w/2, h/2)].
    const float halfWidth = Area.width() / 2.0F;
    const float halfHeight = Area.height() / 2.0F;
    float radius = static_cast<float>(CornerRadius);
    radius = std::max(radius, 1.0F);
    radius = std::min(radius, halfWidth);
    radius = std::min(radius, halfHeight);

    // Prepare the 32-float (128-byte) ComboBuffer push constant payload:
    // floats 0..15  : mat4 transform (with column 2 holding SDF parameters)
    // floats 16..19 : vec4 positions (left, top, right, bottom)
    // floats 20..23 : vec4 texcoords (-halfWidth, -halfHeight, +halfWidth, +halfHeight)
    // floats 24..27 : vec4 color (r, g, b, a)
    // floats 28..31 : vec4 hdr (mode, scale, 0, 0)
    auto queueShape = [&](VkPipeline Pipeline, VkPipelineLayout Layout,
                          const QColor& Color, float OutRad, float InRad,
                          float LineWidth)
    {
        std::array<float, 32> payload{};
        const float* mat = m_transforms.top().constData();
        std::copy(mat, mat + 16, payload.begin());

        // Store the SDF parameters in column 2 of the transform matrix (which
        // multiplies z = 0.0 in the vertex shader and is read by the fragment
        // shader).
        payload.at(8) = OutRad;
        payload.at(9) = InRad;
        payload.at(10) = LineWidth;

        // Populate bounding box positions and centered local coordinates.
        payload.at(16) = static_cast<float>(Area.left());
        payload.at(17) = static_cast<float>(Area.top());
        payload.at(18) = static_cast<float>(Area.left() + Area.width());
        payload.at(19) = static_cast<float>(Area.top() + Area.height());

        payload.at(20) = -halfWidth;
        payload.at(21) = -halfHeight;
        payload.at(22) = halfWidth;
        payload.at(23) = halfHeight;

        payload.at(24) = static_cast<float>(Color.redF());
        payload.at(25) = static_cast<float>(Color.greenF());
        payload.at(26) = static_cast<float>(Color.blueF());
        payload.at(27) =
            static_cast<float>(Color.alphaF()) * (Alpha / 255.0F);

        QueuedTexture item{nullptr, Pipeline, Layout, {}, m_clipRect};
        std::memcpy(item.data.data(), payload.data(), MYTH_PUSHBUFFER_SIZE);
        m_queuedTextures.emplace_back(item);
    };

    // Queue the filled rounded rectangle draw call if a fill brush is active.
    if (fill && m_rectPipeline && m_rectShader)
    {
        queueShape(m_rectPipeline, m_rectShader->GetPipelineLayout(),
                   FillBrush.color(), radius, 0.0F, 0.0F);
    }

    // Queue the rounded border/edge draw call if a line pen is active.
    if (edge && m_edgePipeline && m_edgeShader)
    {
        const float lineWidth = static_cast<float>(LinePen.width());
        const float innerRadius = std::max(radius - lineWidth, 1.0F);
        queueShape(m_edgePipeline, m_edgeShader->GetPipelineLayout(),
                   LinePen.color(), radius, innerRadius, lineWidth);
    }
}

MythImage* MythPainterVulkan::GetFormatImagePriv()
{
    return new MythImage(this);
}

void MythPainterVulkan::DeleteFormatImagePriv(MythImage *Image)
{
    if (m_imageToTextureMap.contains(Image))
    {
        m_texturesToDelete.push_back(m_imageToTextureMap.value(Image));
        m_imageToTextureMap.remove(Image);
        m_imageExpire.remove(Image);
    }
}

void MythPainterVulkan::ClearCache()
{
    LOG(VB_GENERAL, LOG_INFO, "Clearing Vulkan painter cache.");

    for (auto it = m_imageToTextureMap.cbegin();
         it != m_imageToTextureMap.cend(); ++it)
    {
        m_texturesToDelete.push_back(m_imageToTextureMap.value(it.key()));
        m_imageExpire.remove(it.key());
    }
    m_imageToTextureMap.clear();
}

MythTextureVulkan* MythPainterVulkan::GetTextureFromCache(MythImage *Image)
{
    if (!(Ready() && Image))
        return nullptr;

    if (m_imageToTextureMap.contains(Image))
    {
        if (!Image->IsChanged())
        {
            m_imageExpire.remove(Image);
            m_imageExpire.push_back(Image);
            return m_imageToTextureMap.value(Image);
        }
        DeleteFormatImagePriv(Image);
    }

    Image->SetChanged(false);

    int count = 0; // guard against unexpected texture creation failure
    MythTextureVulkan* texture = nullptr;
    while (texture == nullptr)
    {
        if (!m_textureUploadCmd)
            m_textureUploadCmd = m_vulkan->Render()->CreateSingleUseCommandBuffer();
        texture = MythTextureVulkan::Create(m_vulkan, Image, m_textureSampler, m_textureUploadCmd);
        if (texture != nullptr)
            break;

        // This can happen if the cached textures are too big for GPU memory
        if ((count++ > 1000) || m_hardwareCacheSize < (8 * 1024 * 1024))
        {
            LOG(VB_GENERAL, LOG_ERR, "Failed to create Vulkan texture.");
            return nullptr;
        }

        // Shrink the cache size
        m_maxHardwareCacheSize = (3 * m_hardwareCacheSize) / 4;
        LOG(VB_GENERAL, LOG_NOTICE, LOC + QString("Shrinking HW cache size to %1KB")
            .arg(m_maxHardwareCacheSize / 1024));

        while (m_hardwareCacheSize > m_maxHardwareCacheSize)
        {
            MythImage *expired = m_imageExpire.front();
            m_imageExpire.pop_front();
            DeleteFormatImagePriv(expired);
            DeleteTextures();
        }
    }

    if (!m_textureDescriptorPool)
    {
        LOG(VB_GENERAL, LOG_ERR, LOC + "No descriptor pool?");
        delete texture;
        return nullptr;
    }

    // With a reasonable hardware cache size and many small thumbnails and
    // text images, we can easily hit the max texture count before the cache
    // size. So ensure we always have a descriptor available.

    if (m_availableTextureDescriptors.empty())
    {
        MythImage *expired = m_imageExpire.front();
        m_imageExpire.pop_front();
        DeleteFormatImagePriv(expired);
        DeleteTextures();

        if (m_availableTextureDescriptors.empty())
        {
            LOG(VB_GENERAL, LOG_WARNING, LOC + "No texture descriptor available??");
            delete texture;
            return nullptr;
        }
    }

    VkDescriptorSet descset = m_availableTextureDescriptors.back();
    m_availableTextureDescriptors.pop_back();

    auto imagedesc = texture->GetDescriptorImage();
    VkWriteDescriptorSet write { };
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = descset;
    write.dstBinding = 0;
    write.dstArrayElement = 0;
    write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.descriptorCount = 1;
    write.pImageInfo = &imagedesc;
    m_vulkan->Funcs()->vkUpdateDescriptorSets(m_vulkan->Device(), 1, &write, 0, nullptr);
    texture->AddDescriptor(descset);
    m_stagedTextures.emplace_back(texture);

    CheckFormatImage(Image);
    m_hardwareCacheSize += texture->m_dataSize;
    m_imageToTextureMap[Image] = texture;
    m_imageExpire.push_back(Image);

    while ((m_hardwareCacheSize > m_maxHardwareCacheSize) && !m_imageExpire.empty())
    {
        MythImage *expired = m_imageExpire.front();
        m_imageExpire.pop_front();
        DeleteFormatImagePriv(expired);
        DeleteTextures();
    }

    //LOG(VB_GENERAL, LOG_INFO, LOC + QString("Images: %1 Sets: %2 Recycled: %3")
    //    .arg(m_imageToTextureMap.size()).arg(m_allocatedTextureDescriptors).arg(m_availableTextureDescriptors.size()));
    //LOG(VB_GENERAL, LOG_INFO, LOC + QString("Hardware cache: %1 (Max: %2)")
    //    .arg(m_hardwareCacheSize / (1024 * 1024)).arg(m_maxHardwareCacheSize / (1024 * 1024)));

    return texture;
}

void MythPainterVulkan::DeleteTextures()
{
    // Do not call Ready() here so we never attempt to re-create Vulkan
    // resources while tearing down the painter.
    if (!m_vulkan || m_texturesToDelete.empty())
        return;

    while (!m_texturesToDelete.empty())
    {
        MythTextureVulkan *texture = m_texturesToDelete.constFirst();
        m_hardwareCacheSize -= texture->m_dataSize;
        VkDescriptorSet descriptor = texture->TakeDescriptor();
        if (descriptor)
            m_availableTextureDescriptors.emplace_back(descriptor);
        delete texture;
        m_texturesToDelete.pop_front();
    }
}

#include "moc_mythpaintervulkan.cpp"
