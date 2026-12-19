// MythTV
#include "libmythbase/mythcorecontext.h"
#include "libmythbase/mythlogging.h"
#include "mythvideocolourspace.h"
#include "opengl/mythnvdecinterop.h"

// Std
#include <chrono>
#include <thread>

extern "C" {
#include "libavutil/log.h"
#define FFNV_LOG_FUNC(logctx, msg, ...) av_log(logctx, AV_LOG_ERROR, msg,  __VA_ARGS__)
#define FFNV_DEBUG_LOG_FUNC(logctx, msg, ...) av_log(logctx, AV_LOG_DEBUG, msg,  __VA_ARGS__)
#include <ffnvcodec/dynlink_loader.h>
}

#define LOC QString("NVDECInterop: ")

// NOLINTNEXTLINE(cppcoreguidelines-macro-usage)
#define CUDA_CHECK(CUDA_FUNCS, CUDA_CALL) \
{ \
    CUresult res = (CUDA_FUNCS)->CUDA_CALL;          \
    if (res != CUDA_SUCCESS) { \
        const char * desc; \
        (CUDA_FUNCS)->cuGetErrorString(res, &desc);                      \
        LOG(VB_GENERAL, LOG_ERR, LOC + QString("CUDA error %1 (%2)").arg(res).arg(desc));       \
    } \
}

MythNVDECInterop::MythNVDECInterop(MythPlayerUI* Player,
                                   MythRenderOpenGL* Context)
  : MythOpenGLInterop(Context, GL_NVDEC, Player)
{
    InitialiseCuda();
}

MythNVDECInterop::~MythNVDECInterop()
{
    m_referenceFrames.clear();
    MythNVDECInterop::DeleteTextures();
    CleanupContext(m_openglContext, m_cudaFuncs, m_cudaContext);
}

void MythNVDECInterop::DeleteTextures()
{
    if (!(m_cudaContext && m_cudaFuncs))
        return;

    OpenGLLocker locker(m_openglContext);
    CUDA_CHECK(m_cudaFuncs, cuCtxPushCurrent(m_cudaContext))

    if (!m_openglTextures.isEmpty())
    {
        LOG(VB_PLAYBACK, LOG_INFO, LOC + "Deleting CUDA resources");
        for (auto it = m_openglTextures.constBegin();
             it != m_openglTextures.constEnd(); ++it)
        {
            std::vector<MythVideoTextureOpenGL*> textures = it.value();
            for (auto & texture : textures)
            {
                auto *data = reinterpret_cast<QPair<CUarray,CUgraphicsResource>*>(texture->m_data);
                if (data && data->second)
                    CUDA_CHECK(m_cudaFuncs,
                               cuGraphicsUnregisterResource(data->second))
                delete data;
                texture->m_data = nullptr;
            }
        }
    }

    CUcontext dummy = nullptr;
    CUDA_CHECK(m_cudaFuncs, cuCtxPopCurrent(&dummy))

    MythOpenGLInterop::DeleteTextures();
}

bool MythNVDECInterop::IsValid()
{
    return m_cudaFuncs && m_cudaContext;
}

CUcontext MythNVDECInterop::GetCUDAContext()
{
    return m_cudaContext;
}

MythNVDECInterop* MythNVDECInterop::CreateNVDEC(MythPlayerUI* Player,
                                                MythRenderOpenGL* Context)
{
    if (!(Context && Player))
        return nullptr;

    MythInteropGPU::InteropMap types;
    GetNVDECTypes(Context, types);
    if (auto nvdec = types.find(FMT_NVDEC); nvdec != types.end())
    {
        auto matchType = [](auto type){ return (type == GL_NVDEC); };
        if (std::any_of(nvdec->second.cbegin(),
                        nvdec->second.cend(),
                        matchType))
        {
            return new MythNVDECInterop(Player, Context);
        }
    }
    return nullptr;
}

void MythNVDECInterop::GetNVDECTypes(MythRenderOpenGL* Render, MythInteropGPU::InteropMap& Types)
{
    if (Render)
        Types[FMT_NVDEC] = { GL_NVDEC };
}

/*! \brief Map CUDA video memory to OpenGL textures.
 *
 * \note This is not zero copy - although the copy will be extremely
 * fast.  It may be marginally quicker to implement a custom FFmpeg
 * buffer pool that allocates textures and maps the texture storage to
 * a CUdeviceptr (if that is possible). Alternatively EGL
 * interopability may also be useful.
*/
std::vector<MythVideoTextureOpenGL*>
MythNVDECInterop::Acquire(MythRenderOpenGL* Context,
                          MythVideoColourSpace* ColourSpace,
                          MythVideoFrame* Frame,
                          FrameScanType Scan)
{
    // Initial Context and Framework Sanitization
    // Ensure all target data elements, framework pointers, and CUDA
    // entry points are active.  If any component is null, abort
    // immediately to protect the execution queue.
    std::vector<MythVideoTextureOpenGL*> result;
    if (!Frame || !m_cudaContext || !m_cudaFuncs)
        return result;

    // Active Graphic Pipeline Context Validation
    // Verify that the active rendering context matches the stored
    // context instance.  Mismatched contexts indicate thread boundary
    // crossings that can cause resource leakage or pipeline stalls.
    if (Context && (Context != m_openglContext))
        LOG(VB_GENERAL, LOG_WARNING, LOC + "Mismatched OpenGL contexts");

    // Geometric Resizing Tracking
    // Monitor incoming frame dimensions. If a change is detected
    // (e.g., dynamic resolution switching), purge out-of-date texture
    // groups immediately before updating size records.
    QSize surfacesize(Frame->m_width, Frame->m_height);
    if (m_textureSize != surfacesize)
    {
        if (!m_textureSize.isEmpty())
        {
            LOG(VB_GENERAL, LOG_WARNING, LOC + QString("Video texture size changed! %1x%2->%3x%4")
                .arg(m_textureSize.width()).arg(m_textureSize.height())
                .arg(Frame->m_width).arg(Frame->m_height));
        }
        DeleteTextures();
        m_textureSize = surfacesize;
    }

    // Graphics API Thread Locking
    // Attach an execution lock to the underlying graphics interface
    // to block concurrent modifications to active texture banks from
    // separate application threads.
    OpenGLLocker locker(m_openglContext);

    // Color Space Metadata Extraction

    // Initialize color space properties on the first valid playback
    // pass. This ensures all broad-gamut rendering controls remain
    // active for HDR / BT.2020 formats.
    if (ColourSpace)
    {
        if (m_openglTextures.isEmpty())
            ColourSpace->SetSupportedAttributes(ALL_PICTURE_ATTRIBUTES);

        ColourSpace->UpdateColourSpace(Frame);
    }

    // Hardware Pipeline Verification
    // Verify that the underlying allocation buffers conform exactly
    // to CUDA memory structures.  If a fallback or unexpected type
    // mismatch is detected, exit immediately to prevent driver
    // errors.
    if ((Frame->m_pixFmt != AV_PIX_FMT_CUDA) || (Frame->m_type != FMT_NVDEC) ||
        !Frame->m_buffer || !Frame->m_priv[0] || !Frame->m_priv[1])
    {
        return result;
    }

    // Base Device Address Resolution
    // Resolve the raw hardware memory address pointing to the base
    // address of the NVIDIA video surface.
    auto cudabuffer = reinterpret_cast<CUdeviceptr>(Frame->m_buffer);
    if (!cudabuffer)
        return result;

    // CUDA Driver Context Activation
    // Push the internal CUDA driver context onto the current thread
    // execution stack.  This allows the thread to safely execute
    // asynchronous cross-API memory copies.
    CUcontext dummy = nullptr;
    CUDA_CHECK(m_cudaFuncs, cuCtxPushCurrent(m_cudaContext))

    // Pixel Layout Format Parsing
    // Identify the specific software pixel format layout requested by
    // the decoding pipeline.  This distinguishes standard 8-bit NV12
    // planes from 10/16-bit P010 semi-planar arrangements.
    VideoFrameType type = (Frame->m_swPixFmt == AV_PIX_FMT_NONE) ? FMT_NV12 :
                MythAVUtil::PixelFormatToFrameType(static_cast<AVPixelFormat>(Frame->m_swPixFmt));
    bool p010 = MythVideoFrame::ColorDepth(type) > 8;

    // Structural Texture Buffer Group Generation
    // If the active CUDA memory pointer is missing from the texture
    // cache map, initialize a matching multi-planar texture
    // allocation group.
    if (!m_openglTextures.contains(cudabuffer))
    {
        std::vector<QSize> sizes;
        sizes.emplace_back(Frame->m_width, Frame->m_height);
        sizes.emplace_back(Frame->m_width, Frame->m_height >> 1);
        std::vector<MythVideoTextureOpenGL*> textures =
            MythVideoTextureOpenGL::CreateTextures(m_openglContext, FMT_NVDEC, type, sizes);
        if (textures.empty())
        {
            CUDA_CHECK(m_cudaFuncs, cuCtxPopCurrent(&dummy))
            return result;
        }

        // Texture Plane Mapping Loop
        // Iterate through each plane, allocating backend data
        // parameters and binding inter-API graphics resource
        // references.
        bool success = true;
        for (uint plane = 0; plane < textures.size(); ++plane)
        {
            MythVideoTextureOpenGL *tex = textures[plane];
            tex->m_allowGLSLDeint = true;
            m_openglContext->glBindTexture(tex->m_target, tex->m_textureId);

            // Check the underlying context profile variables.  If
            // running on a modern OpenGL ES 3.x engine, high
            // bit-depth surfaces MUST map to explicit integer formats
            // (`R16UI`/`RG16UI`) to match the integer samplers
            // (`isampler2D`) in the shader and prevent context
            // crashes.
            QOpenGLTexture::PixelFormat format     = QOpenGLTexture::Red;
            QOpenGLTexture::PixelType   pixtype    = p010
                                                     ? QOpenGLTexture::UInt16
                                                     : QOpenGLTexture::UInt8;
            QOpenGLTexture::TextureFormat internal = p010
                                                     ? QOpenGLTexture::R16_UNorm
                                                     : QOpenGLTexture::R8_UNorm;

            if (m_openglContext->isOpenGLES() &&
                m_openglContext->format().majorVersion() >= 3 && p010)
            {
                internal = QOpenGLTexture::R16U;
                format   = QOpenGLTexture::Red_Integer;
            }

            int width = tex->m_size.width();

            // Chroma Plane Dimension Scaling
            // Scale plane format configurations for the interleaved
            // chroma (UV) plane.
            if (plane)
            {
                if (m_openglContext->isOpenGLES() &&
                    m_openglContext->format().majorVersion() >= 3 && p010)
                {
                    internal = QOpenGLTexture::RG16U;
                    format   = QOpenGLTexture::RG_Integer;
                }
                else
                {
                    internal = p010
                               ? QOpenGLTexture::RG16_UNorm
                               : QOpenGLTexture::RG8_UNorm;
                    format   = QOpenGLTexture::RG;
                }
                width /= 2;
            }

            // Hardware Texture Allocation Allocation
            // Allocate the physical back-storage memory space layout
            // on the active graphics hardware device.
            m_openglContext->glTexImage2D(tex->m_target, 0, internal,
                                          width, tex->m_size.height(),
                                          0, format, pixtype, nullptr);

            // Cross-API Resource Inter-Registration
            // Register the allocated OpenGL texture reference handle
            // into the active CUDA resource pool, enabling high-speed
            // data transfers across graphics APIs.
            CUarray array = nullptr;
            CUgraphicsResource graphicsResource = nullptr;
            CUDA_CHECK(m_cudaFuncs,
                       cuGraphicsGLRegisterImage(&graphicsResource,
                                                 tex->m_textureId,
                                                 QOpenGLTexture::Target2D,
                                                 CU_GRAPHICS_REGISTER_FLAGS_WRITE_DISCARD))
            if (graphicsResource)
            {
                CUDA_CHECK(m_cudaFuncs,
                           cuGraphicsMapResources(1, &graphicsResource,
                                                  nullptr))
                CUDA_CHECK(m_cudaFuncs,
                           cuGraphicsSubResourceGetMappedArray(&array,
                                                               graphicsResource,
                                                               0, 0))
                CUDA_CHECK(m_cudaFuncs, cuGraphicsUnmapResources(1,
                                                                 &graphicsResource,
                                                                 nullptr))
                tex->m_data =
                    reinterpret_cast<unsigned char*>
                        (new QPair<CUarray,CUgraphicsResource>(array,
                                                             graphicsResource));
            }
            else
            {
                success = false;
                break;
            }
        }

        // Texture Block Cache Insertion

        // Store or clean up the newly created texture group based on
        // allocation status.
        if (success)
        {
            m_openglTextures.insert(cudabuffer, textures);
        }
        else
        {
            for (auto & texture : textures)
            {
                auto *data =
                    reinterpret_cast<QPair<CUarray,CUgraphicsResource>*>
                        (texture->m_data);
                if (data && data->second)
                    CUDA_CHECK(m_cudaFuncs,
                               cuGraphicsUnregisterResource(data->second))
                delete data;
                texture->m_data = nullptr;
                if (texture->m_textureId)
                    m_openglContext->glDeleteTextures(1, &texture->m_textureId);
                MythVideoTextureOpenGL::DeleteTexture(m_openglContext, texture);
            }
        }
    }

    // Safe Target Mapping Cache Check
    // Verify that the required buffer key is present in the cache
    // mapping table before continuing.
    if (!m_openglTextures.contains(cudabuffer))
    {
        CUDA_CHECK(m_cudaFuncs, cuCtxPopCurrent(&dummy))
        return result;
    }

    // In theory, asynchronous copies should not be required but we
    // use async followed by stream synchronisation to ensure CUDA and
    // OpenGL are in sync which avoids presenting old/stale frames
    // when the GPU is under load.

    // Cross-API Data Copy Ingestion Loop
    // Iterate through the available video planes, calculating pitch
    // boundaries and executing asynchronous 2D memory transactions to
    // transfer decoded hardware surfaces to our texturing structures.
    result = m_openglTextures[cudabuffer];
    for (uint i = 0; i < result.size(); ++i)
    {
        auto *data =
            reinterpret_cast<QPair<CUarray,CUgraphicsResource>*>(result[i]->m_data);
        CUDA_MEMCPY2D cpy;
        memset(&cpy, 0, sizeof(cpy));
        cpy.srcMemoryType = CU_MEMORYTYPE_DEVICE;
        cpy.srcDevice     = cudabuffer +
                            static_cast<CUdeviceptr>(Frame->m_offsets[i]);
        cpy.srcPitch      = static_cast<size_t>(Frame->m_pitches[i]);
        cpy.dstMemoryType = CU_MEMORYTYPE_ARRAY;
        cpy.dstArray      = data->first;

        // For interleaved high-depth chroma layouts (Plane 1 in
        // P010), each pixel consists of 2 components (U and V) at 2
        // bytes per component. This means the chroma plane width in
        // bytes matches the luma plane width.  Using
        // `result[i]->m_size.width()` ensures correct allocations for
        // both planes.
        size_t bpp = p010 ? 2 : 1;
        if (i == 0)
        {
            cpy.WidthInBytes = static_cast<size_t>(result[i]->m_size.width()) * bpp;
        }
        else
        {
            // For Plane 1 (UV), size.width() is already
            // halved. Interleaved layout means Width = (w/2) * 2
            // components * 2 bytes = width() * 2.
            cpy.WidthInBytes = static_cast<size_t>(result[i]->m_size.width()) * bpp * 2;
        }

        cpy.Height        = static_cast<size_t>(result[i]->m_size.height());
        CUDA_CHECK(m_cudaFuncs, cuMemcpy2DAsync(&cpy, nullptr))
    }

    // Hardware Queue Synchronization
    // Synchronize the execution streams to ensure all asynchronous
    // copies complete before popping the context, preventing old or
    // uninitialized frame fragments from being displayed under heavy
    // load.
    CUDA_CHECK(m_cudaFuncs, cuStreamSynchronize(nullptr))
    CUDA_CHECK(m_cudaFuncs, cuCtxPopCurrent(&dummy))

    // Advanced Multi-Frame Deinterlacing Ingestion
    // Evaluate active interlacing parameters. If high-quality
    // shader-driven deinterlacing is active, the system requires past
    // and future reference frames to calculate temporal movement.
    bool needreferences = false;
    if (is_interlaced(Scan) && !Frame->m_alreadyDeinterlaced)
    {
        MythDeintType shader = Frame->GetDoubleRateOption(DEINT_SHADER);
        if (shader)
            needreferences = shader == DEINT_HIGH;
        else
            needreferences = Frame->GetSingleRateOption(DEINT_SHADER) == DEINT_HIGH;
    }

    // Reference Track Multi-Buffer Group Alignment
    // Rotate the internal frame arrays, tracking continuous index IDs
    // to align historical reference planes and deliver the final
    // combined texturing sequence to the renderer.
    if (needreferences)
    {
        if (qAbs(Frame->m_frameCounter - m_discontinuityCounter) > 1)
            m_referenceFrames.clear();

        RotateReferenceFrames(cudabuffer);
        int size = m_referenceFrames.size();

        CUdeviceptr next    = m_referenceFrames.at(0);
        CUdeviceptr current = m_referenceFrames.at(size > 1 ? 1 : 0);
        CUdeviceptr last    = m_referenceFrames.at(size > 2 ? 2 : 0);

        if (!m_openglTextures.contains(next) ||
            !m_openglTextures.contains(current) ||
            !m_openglTextures.contains(last))
        {
            LOG(VB_GENERAL, LOG_ERR, LOC + "Reference frame error");
            return result;
        }

        result = m_openglTextures[last];
        std::ranges::copy(m_openglTextures.value(current), std::back_inserter(result));
        std::ranges::copy(m_openglTextures.value(next), std::back_inserter(result));
        return result;
    }
    m_referenceFrames.clear();
    m_discontinuityCounter = Frame->m_frameCounter;

    return result;
}

/*! \brief Initialise a CUDA context
 * \note We do not use the FFmpeg internal context creation as the
 * created context is deleted before we have a chance to cleanup our
 * own CUDA resources.
*/
bool MythNVDECInterop::InitialiseCuda()
{
    return CreateCUDAContext(m_openglContext, m_cudaFuncs, m_cudaContext);
}

bool MythNVDECInterop::CreateCUDAPriv(MythRenderOpenGL* GLContext,
                                      CudaFunctions*& CudaFuncs,
                                      CUcontext& CudaContext, bool& Retry)
{
    Retry = false;

    // retrieve CUDA entry points
    if (cuda_load_functions(&CudaFuncs, nullptr) != 0)
    {
        LOG(VB_PLAYBACK, LOG_ERR, LOC + "Failed to load functions");
        return false;
    }

    // create a CUDA context for the current device
    CUdevice cudevice = 0;
    CUcontext dummy = nullptr;
    CUresult res = CudaFuncs->cuInit(0);
    if (res != CUDA_SUCCESS)
    {
        LOG(VB_GENERAL, LOG_ERR, LOC + "Failed to initialise CUDA API");
        return false;
    }

    // When probing NVDEC under the Vulkan renderer, GLContext is
    // nullptr (no OpenGL context exists), so fall back to enumerating
    // CUDA devices directly rather than querying GL-associated
    // devices via cuGLGetDevices.
    if (GLContext)
    {
        OpenGLLocker locker(GLContext);
        unsigned int devicecount = 0;
        res = CudaFuncs->cuGLGetDevices(&devicecount, &cudevice, 1,
                                        CU_GL_DEVICE_LIST_ALL);
        if (res != CUDA_SUCCESS)
        {
            LOG(VB_GENERAL, LOG_ERR, LOC + "Failed to get CUDA device");
            return false;
        }
        if (devicecount < 1)
        {
            LOG(VB_GENERAL, LOG_ERR, LOC + "No CUDA devices");
            return false;
        }
    }
    else
    {
        int devicecount = 0;
        res = CudaFuncs->cuDeviceGetCount(&devicecount);
        if (res != CUDA_SUCCESS || devicecount < 1)
        {
            LOG(VB_GENERAL, LOG_ERR, LOC + "No CUDA devices");
            return false;
        }
        res = CudaFuncs->cuDeviceGet(&cudevice, 0);
        if (res != CUDA_SUCCESS)
        {
            LOG(VB_GENERAL, LOG_ERR, LOC + "Failed to get CUDA device 0");
            return false;
        }
    }

    res = CudaFuncs->cuCtxCreate(&CudaContext, CU_CTX_SCHED_BLOCKING_SYNC,
                                 cudevice);
    if (res != CUDA_SUCCESS)
    {
        LOG(VB_GENERAL, LOG_ERR, LOC +
            QString("Failed to create CUDA context (Err: %1)")
            .arg(res));
        Retry = true;
        return false;
    }

    CudaFuncs->cuCtxPopCurrent(&dummy);
    LOG(VB_PLAYBACK, LOG_INFO, LOC + "Created CUDA context");
    return true;
}

bool MythNVDECInterop::CreateCUDAContext(MythRenderOpenGL* GLContext,
                                         CudaFunctions*& CudaFuncs,
                                         CUcontext& CudaContext)
{
    if (!gCoreContext->IsUIThread())
    {
        LOG(VB_GENERAL, LOG_ERR, LOC +
            "Must create CUDA context from main thread");
        return false;
    }

    int retries = 0;
    bool retry = false;
    while (retries++ < 5)
    {
        if (CreateCUDAPriv(GLContext, CudaFuncs, CudaContext, retry))
            return true;
        CleanupContext(GLContext, CudaFuncs, CudaContext);
        if (!retry)
            break;
        LOG(VB_GENERAL, LOG_WARNING, LOC + "Will retry in 50ms");
        std::this_thread::sleep_for(50ms);
    }
    return false;
}

void MythNVDECInterop::CleanupContext(MythRenderOpenGL* GLContext,
                                      CudaFunctions*& CudaFuncs,
                                      CUcontext& CudaContext)
{
    if (GLContext)
        GLContext->makeCurrent();

    if (CudaFuncs)
    {
        if (CudaContext)
            CUDA_CHECK(CudaFuncs, cuCtxDestroy(CudaContext))
        cuda_free_functions(&CudaFuncs);
    }

    if (GLContext)
        GLContext->doneCurrent();
}

void MythNVDECInterop::RotateReferenceFrames(CUdeviceptr Buffer)
{
    if (!Buffer)
        return;

    // don't retain twice for double rate
    if (!m_referenceFrames.empty() && (m_referenceFrames.at(0) == Buffer))
        return;

    m_referenceFrames.push_front(Buffer);

    // release old frames
    while (m_referenceFrames.size() > 3)
        m_referenceFrames.pop_back();
}
