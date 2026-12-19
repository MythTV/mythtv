// std
#include <algorithm>
#include <array>
#include <utility>
#include <cstring>

// Qt
#include <QPen>

// MythTV
#include "libmythbase/mythconfig.h"
#include "libmythbase/mythcorecontext.h"
#include "libmythbase/mythlogging.h"
#include "libmythui/mythdisplay.h"
#include "libmythui/mythmainwindow.h"
#include "libmythui/opengl/mythrenderopengl.h"
#include "libmythui/mythhdr.h"
#include "mythhdrtracker.h"
#include "mythavutil.h"
#include "opengl/mythopenglplacebovideo.h"
#include "tv.h"

#define LOC QString("GLPlaceboVid: ")

namespace
{
const char* PlSysName(pl_color_system sys)
{
    switch (sys)
    {
        case PL_COLOR_SYSTEM_BT_601:     return "BT.601";
        case PL_COLOR_SYSTEM_BT_709:     return "BT.709";
        case PL_COLOR_SYSTEM_SMPTE_240M: return "SMPTE-240M";
        case PL_COLOR_SYSTEM_BT_2020_NC: return "BT.2020-ncl";
        case PL_COLOR_SYSTEM_BT_2020_C:  return "BT.2020-cl";
        case PL_COLOR_SYSTEM_RGB:        return "RGB";
        case PL_COLOR_SYSTEM_YCGCO:      return "YCgCo";
        default:                         return "Unknown";
    }
}

const char* PlLevelsName(pl_color_levels levels)
{
    switch (levels)
    {
        case PL_COLOR_LEVELS_LIMITED: return "limited";
        case PL_COLOR_LEVELS_FULL:    return "full";
        default:                      return "unknown";
    }
}

const char* PlPrimariesName(pl_color_primaries prim)
{
    switch (prim)
    {
        case PL_COLOR_PRIM_BT_601_525: return "BT.601 (525)";
        case PL_COLOR_PRIM_BT_601_625: return "BT.601 (625)";
        case PL_COLOR_PRIM_BT_709:     return "BT.709";
        case PL_COLOR_PRIM_BT_2020:    return "BT.2020";
        case PL_COLOR_PRIM_DCI_P3:     return "DCI-P3";
        case PL_COLOR_PRIM_DISPLAY_P3: return "Display-P3";
        default:                       return "Unknown";
    }
}

const char* PlTransferName(pl_color_transfer trc)
{
    switch (trc)
    {
        case PL_COLOR_TRC_BT_1886: return "BT.1886";
        case PL_COLOR_TRC_SRGB:    return "sRGB";
        case PL_COLOR_TRC_LINEAR:  return "Linear";
        case PL_COLOR_TRC_GAMMA22: return "Gamma 2.2";
        case PL_COLOR_TRC_GAMMA28: return "Gamma 2.8";
        case PL_COLOR_TRC_PQ:      return "PQ (HDR10)";
        case PL_COLOR_TRC_HLG:     return "HLG";
        default:                   return "Unknown";
    }
}
} // anonymous namespace

thread_local static MythRenderOpenGL* s_current_thread_renderer = nullptr;

static pl_voidfunc_t get_proc_address(void* /*priv*/, const char* name)
{
    if (!s_current_thread_renderer)
        return nullptr;
    return reinterpret_cast<pl_voidfunc_t>(s_current_thread_renderer->GetProcAddress(name));
}

static void pl_mythtv_log_cb(void* /*priv*/, enum pl_log_level level,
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

MythOpenGLPlaceboVideo::MythOpenGLPlaceboVideo(MythRenderOpenGL* Render,
                                               MythVideoColourSpace* ColourSpace,
                                               MythVideoBounds* Bounds,
                                               const MythVideoProfilePtr& VideoProfile,
                                               const QString& Profile)
  : MythVideoGPU(Render, ColourSpace, Bounds, VideoProfile, Profile)
  , m_openglRender(Render)
{
    if (!m_openglRender || !m_videoColourSpace)
    {
        LOG(VB_GENERAL, LOG_ERR,
            LOC + "Fatal error: missing Render or ColourSpace");
        return;
    }

    OpenGLLocker ctx_lock(m_openglRender);
    m_extraFeatures = m_openglRender->GetExtraFeatures();

    if (!InitPlacebo())
    {
        LOG(VB_GENERAL, LOG_ERR, LOC + "Failed to initialize libplacebo");
        return;
    }

    m_videoColourSpace->SetSupportedAttributes(
        static_cast<PictureAttributeSupported>(kPictureAttributeSupported_Brightness |
                                               kPictureAttributeSupported_Contrast |
                                               kPictureAttributeSupported_Colour |
                                               kPictureAttributeSupported_Hue));
    m_valid = true;
}

MythOpenGLPlaceboVideo::~MythOpenGLPlaceboVideo()
{
    if (!m_openglRender)
        return;

    m_openglRender->makeCurrent();
    MythOpenGLPlaceboVideo::ResetFrameFormat();
    CleanupPlacebo();
    m_openglRender->doneCurrent();
}

bool MythOpenGLPlaceboVideo::InitPlacebo()
{
    if (m_plRenderer)
        return true;

    struct pl_log_params logParams = {};
    logParams.log_cb    = pl_mythtv_log_cb;
    logParams.log_level = VERBOSE_LEVEL_CHECK(VB_PLAYBACK, LOG_DEBUG)
                          ? PL_LOG_DEBUG : PL_LOG_INFO;

    m_plLog = pl_log_create(PL_API_VER, &logParams);
    if (!m_plLog)
        return false;

    s_current_thread_renderer = m_openglRender;
    struct pl_opengl_params glParams = {};
    glParams.get_proc_addr_ex = get_proc_address;
    glParams.priv             = m_openglRender;
#if PL_API_VER >= 350
#ifndef USE_COMPUTE
    // We can turn off compute, which is slow with OpenGL, because
    // PopulatePlSourceColor populates Image.color.hdr from the
    // stream's m_hdrMetadata (MaxCLL, MaxFALL, max_luma) - and
    // provides a 1000 nit / 400 nit MaxFALL fallback when SEI
    // metadata is absent pl_tone_map_spline still builds its full
    // high-precision spline tone-mapping curve once per
    // stream/metadata change and every frame thereafter renders in <
    // 0.5 ms in a pure fragment shader with zero CPU/GPU
    // synchronization stalls and zero brightness pumping.

    glParams.no_compute = true;
#else
    glParams.no_compute = false;
#endif
#endif

    // Drain errors.
    while (m_openglRender->glGetError() != GL_NO_ERROR)
    {}

    m_plOpenGL = pl_opengl_create(m_plLog, &glParams);
    if (!m_plOpenGL || !m_plOpenGL->gpu)
    {
        CleanupPlacebo();
        return false;
    }

    m_plRenderer = pl_renderer_create(m_plLog, m_plOpenGL->gpu);
    if (!m_plRenderer)
    {
        CleanupPlacebo();
        return false;
    }

    LOG(VB_GENERAL, LOG_INFO, LOC + "Initialized libplacebo OpenGL renderer");
    return true;
}

void MythOpenGLPlaceboVideo::CleanupPlacebo()
{
    if (m_plRenderer)
        pl_renderer_destroy(&m_plRenderer);
    if (m_plOpenGL)
        pl_opengl_destroy(&m_plOpenGL);
    if (m_plLog)
        pl_log_destroy(&m_plLog);
}

void MythOpenGLPlaceboVideo::ColourSpaceUpdate(bool /*PrimariesChanged*/)
{
    m_loggedColorInfo = false;
}

void MythOpenGLPlaceboVideo::GetOSDDebugInfo(QHash<QString,QString>& Map) const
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

QString MythOpenGLPlaceboVideo::GetProfile() const
{
    if (MythVideoFrame::HardwareFormat(m_inputType))
        return "opengl-pl-hw";
    return "opengl-pl";
}

bool MythOpenGLPlaceboVideo::SetupFrameFormat(VideoFrameType InputType,
                                              VideoFrameType OutputType,
                                              QSize Size, GLenum TextureTarget)
{
    LOG(VB_GENERAL, LOG_INFO, LOC +
        QString("New frame format: %1:%2 %3x%4 -> %5:%6 %7x%8")
        .arg(MythVideoFrame::FormatDescription(m_inputType),
             MythVideoFrame::FormatDescription(m_outputType),
             QString::number(m_videoDim.width()),
             QString::number(m_videoDim.height()),
             MythVideoFrame::FormatDescription(InputType),
             MythVideoFrame::FormatDescription(OutputType),
             QString::number(Size.width()),
             QString::number(Size.height())));

    ResetFrameFormat();

    m_inputType     = InputType;
    m_outputType    = OutputType;
    m_textureTarget = TextureTarget;
    m_videoDim      = Size;

    if (!MythVideoFrame::HardwareFormat(InputType))
    {
        std::vector<QSize> sizes;
        sizes.push_back(Size);
        m_inputTextures = MythVideoTextureOpenGL::CreateTextures(m_openglRender, m_inputType, m_outputType, sizes);
        if (m_inputTextures.empty())
        {
            LOG(VB_GENERAL, LOG_ERR, LOC +
                "Failed to create software input textures");
            return false;
        }
        m_inputTextureSize = m_inputTextures.at(0)->m_totalSize;
    }
    else
    {
        m_inputTextureSize = Size;
    }

    return true;
}

void MythOpenGLPlaceboVideo::ResetFrameFormat()
{
    MythVideoTextureOpenGL::DeleteTextures(m_openglRender, m_inputTextures);
    m_textureTarget = QOpenGLTexture::Target2D;
    if (m_plRenderer)
        pl_renderer_flush_cache(m_plRenderer);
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

void MythOpenGLPlaceboVideo::ResetTextures()
{
    for (auto* texture : m_inputTextures)
        texture->m_valid = false;
}

void MythOpenGLPlaceboVideo::PrepareFrame(MythVideoFrame* Frame,
                                          FrameScanType /*Scan*/)
{
    if (!Frame || Frame->m_type == FMT_NONE)
        return;

    if (MythVideoFrame::HardwareFormat(Frame->m_type))
    {
        if (!MythVideoFrame::HardwareFormat(m_inputType) &&
            (m_inputType != FMT_NONE))
            ResetFrameFormat();
        return;
    }

    if ((Frame->m_width < 1) || (Frame->m_height < 1) || !Frame->m_buffer)
        return;

    if (!MythVideoFrame::YUVFormat(Frame->m_type))
        return;

    OpenGLLocker ctx_lock(m_openglRender);

    if ((Frame->m_width  != m_videoDim.width()) ||
        (Frame->m_height != m_videoDim.height()) ||
        (Frame->m_type   != m_inputType))
    {
        QSize size(Frame->m_width, Frame->m_height);
        if (!SetupFrameFormat(Frame->m_type, Frame->m_type, size,
                              QOpenGLTexture::Target2D))
            return;
    }

    m_videoColourSpace->UpdateColourSpace(Frame);

    m_lastPrimaries    = Frame->m_colorprimaries;
    m_lastTransfer     = Frame->m_colortransfer;
    m_lastChromaLoc    = Frame->m_chromalocation;
    m_lastColorShifted = Frame->m_colorshifted;
    m_lastHdrMetadata  = Frame->m_hdrMetadata;

    m_discontinuityCounter = Frame->m_frameCounter;
    MythVideoTextureOpenGL::UpdateTextures(m_openglRender, Frame,
                                           m_inputTextures);
}

void MythOpenGLPlaceboVideo::RenderFrame(MythVideoFrame* Frame,
                                         bool /*TopFieldFirst*/,
                                         FrameScanType Scan,
                                         [[maybe_unused]] StereoscopicMode StereoOverride,
                                         bool DrawBorder)
{
    if (!m_openglRender || !m_plRenderer)
        return;

    OpenGLLocker locker(m_openglRender);

    std::vector<MythVideoTextureOpenGL*> inputtextures = m_inputTextures;
    if (inputtextures.empty())
    {
        if (Frame)
        {
            Frame->m_displayed = false;
            Frame->m_srcRect   = m_videoRect;
            Frame->m_dstRect   = m_displayVideoRect;
        }

        inputtextures = MythOpenGLInterop::Retrieve(m_openglRender,
                                                    m_videoColourSpace, Frame,
                                                    Scan);

        if (Frame && Frame->m_displayed)
            return;

        if (!inputtextures.empty())
        {
            MythVideoTextureOpenGL* firstTex = inputtextures.at(0);
            QSize newsize              = firstTex->m_size;
            VideoFrameType newsrctype  = firstTex->m_frameType;
            VideoFrameType newdsttype  = firstTex->m_frameFormat;
            GLenum newtarget           = firstTex->m_target;

            if ((m_outputType != newdsttype) ||
                (m_textureTarget != newtarget) ||
                (m_inputType != newsrctype) ||
                (newsize != m_inputTextureSize))
            {
                SetupFrameFormat(newsrctype, newdsttype, newsize, newtarget);
            }
        }
        else
        {
            m_openglRender->SetViewPort(QRect(QPoint(), m_masterViewportSize));
            return;
        }
    }

    m_openglRender->BindFramebuffer(nullptr);
    m_openglRender->SetViewPort(QRect(QPoint(), m_masterViewportSize));

    if (DrawBorder)
    {
        QRect piprect = m_displayVideoRect.adjusted(-10, -10, +10, +10);
        static const QPen kNoPen(Qt::NoPen);
        static const QBrush kRedBrush(QBrush(QColor(127, 0, 0, 255)));
        m_openglRender->DrawRect(nullptr, piprect, kRedBrush, kNoPen, 255);
    }

    if (Frame)
    {
        m_lastRotation     = Frame->m_rotation;
        m_lastPrimaries    = Frame->m_colorprimaries;
        m_lastTransfer     = Frame->m_colortransfer;
        m_lastChromaLoc    = Frame->m_chromalocation;
        m_lastColorShifted = Frame->m_colorshifted;
        m_lastHdrMetadata  = Frame->m_hdrMetadata;
    }

    RenderWithPlacebo(Frame, inputtextures);
}

bool MythOpenGLPlaceboVideo::RenderWithPlacebo(MythVideoFrame* Frame,
                                               const std::vector<MythVideoTextureOpenGL*>& Inputs)
{
    if (!m_openglRender || !m_plRenderer || !m_plOpenGL || Inputs.empty())
        return false;

    const auto planeCount = static_cast<uint>(Inputs.size());
    if (planeCount == 0U || planeCount > 3U)
        return false;

    VideoFrameType frameFormat = Inputs.at(0)->m_frameFormat;
    if (frameFormat == FMT_NONE && Frame)
        frameFormat = Frame->m_type;

    const bool isSemiPlanar = MythVideoFrame::FormatIsNV12(frameFormat) ||
                              frameFormat == FMT_P010 ||
                              frameFormat == FMT_P016;
    const int colorDepth = m_videoColourSpace->GetColourSpaceDepth();

    if (!m_loggedColorInfo && VERBOSE_LEVEL_CHECK(VB_PLAYBACK, LOG_DEBUG))
    {
        for (uint i = 0; i < planeCount; ++i)
        {
            const auto* t = Inputs.at(i);
            LOG(VB_PLAYBACK, LOG_DEBUG, LOC +
                QString("Plane %1/%2: texId=%3 qtexId=%4 target=0x%5 size=%6x%7 fmt=%8(%9) type=%10")
                .arg(i).arg(planeCount)
                .arg(t->m_textureId)
                .arg(t->m_texture ? t->m_texture->textureId() : 0U)
                .arg(t->m_target, 0, 16)
                .arg(t->m_size.width()).arg(t->m_size.height())
                .arg(MythVideoFrame::FormatDescription(t->m_frameFormat))
                .arg(t->m_frameFormat)
                .arg(MythVideoFrame::FormatDescription(t->m_frameType)));
        }
        LOG(VB_GENERAL, LOG_INFO, LOC +
            QString("Rects: videoRect=%1x%2+%3+%4 displayVideoRect=%5x%6+%7+%8 masterVP=%9x%10 depth=%11 shifted=%12")
            .arg(m_videoRect.width())
            .arg(m_videoRect.height())
            .arg(m_videoRect.left())
            .arg(m_videoRect.top())
            .arg(m_displayVideoRect.width())
            .arg(m_displayVideoRect.height())
            .arg(m_displayVideoRect.left())
            .arg(m_displayVideoRect.top())
            .arg(m_masterViewportSize.width())
            .arg(m_masterViewportSize.height())
            .arg(colorDepth)
            .arg(Frame ? Frame->m_colorshifted : -1));
    }

    // 1. Save OpenGL state before libplacebo modifies context bindings
    GLint currentFbo = 0;
    GLint currentProgram = 0;
    GLint activeTexture = 0;
    std::array<GLint, 4> oldViewport { 0, 0, 0, 0 };
    GLint packAlignment = 4;
    GLint unpackAlignment = 4;

    m_openglRender->glGetIntegerv(GL_FRAMEBUFFER_BINDING, &currentFbo);
    GLint currentVao = 0;
    GLint currentArrayBuf = 0;
    if (!m_openglRender->isOpenGLES())
        m_openglRender->glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &currentVao);
    m_openglRender->glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &currentArrayBuf);
    m_openglRender->glGetIntegerv(GL_CURRENT_PROGRAM, &currentProgram);
    m_openglRender->glGetIntegerv(GL_ACTIVE_TEXTURE, &activeTexture);
    m_openglRender->glGetIntegerv(GL_VIEWPORT, oldViewport.data());
    m_openglRender->glGetIntegerv(GL_PACK_ALIGNMENT, &packAlignment);
    m_openglRender->glGetIntegerv(GL_UNPACK_ALIGNMENT, &unpackAlignment);

    const GLboolean oldBlend       = m_openglRender->glIsEnabled(GL_BLEND);
    const GLboolean oldCullFace    = m_openglRender->glIsEnabled(GL_CULL_FACE);
    const GLboolean oldDepthTest   = m_openglRender->glIsEnabled(GL_DEPTH_TEST);
    const GLboolean oldScissorTest = m_openglRender->glIsEnabled(GL_SCISSOR_TEST);

    std::array<GLint, 4> savedBoundTextures { 0, 0, 0, 0 };
    for (uint i = 0; i < 4; ++i)
    {
        m_openglRender->glActiveTexture(GL_TEXTURE0 + i);
        m_openglRender->glGetIntegerv(GL_TEXTURE_BINDING_2D, &savedBoundTextures.at(i));
        m_openglRender->glBindTexture(GL_TEXTURE_2D, 0);
    }

    auto restoreGLState = [&]()
    {
        for (uint i = 0; i < 4; ++i)
        {
            m_openglRender->glActiveTexture(GL_TEXTURE0 + i);
            m_openglRender->glBindTexture(GL_TEXTURE_2D,
                                          static_cast<GLuint>(savedBoundTextures.at(i)));
        }
        m_openglRender->glActiveTexture(static_cast<GLenum>(activeTexture));
        m_openglRender->glBindFramebuffer(GL_FRAMEBUFFER,
                                          static_cast<GLuint>(currentFbo));
        if (!m_openglRender->isOpenGLES() && currentVao != 0)
            m_openglRender->extraFunctions()->glBindVertexArray(static_cast<GLuint>(currentVao));
        m_openglRender->glBindBuffer(GL_ARRAY_BUFFER,
                                     static_cast<GLuint>(currentArrayBuf));
        m_openglRender->glUseProgram(static_cast<GLuint>(currentProgram));
        m_openglRender->glViewport(oldViewport.at(0), oldViewport.at(1),
                                   oldViewport.at(2), oldViewport.at(3));
        m_openglRender->glPixelStorei(GL_PACK_ALIGNMENT, packAlignment);
        m_openglRender->glPixelStorei(GL_UNPACK_ALIGNMENT, unpackAlignment);

        if (oldBlend)
            m_openglRender->glEnable(GL_BLEND);
        else
            m_openglRender->glDisable(GL_BLEND);
        if (oldCullFace)
            m_openglRender->glEnable(GL_CULL_FACE);
        else
            m_openglRender->glDisable(GL_CULL_FACE);
        if (oldDepthTest)
            m_openglRender->glEnable(GL_DEPTH_TEST);
        else
            m_openglRender->glDisable(GL_DEPTH_TEST);
        if (oldScissorTest)
            m_openglRender->glEnable(GL_SCISSOR_TEST);
        else
            m_openglRender->glDisable(GL_SCISSOR_TEST);

        m_openglRender->EnableShaderProgram(nullptr);
        m_openglRender->SetBlend(oldBlend != GL_FALSE);
        m_openglRender->SetViewPort(QRect(oldViewport.at(0), oldViewport.at(1), oldViewport.at(2), oldViewport.at(3)));
    };

    // 2. Wrap input plane textures into pl_tex handles
    s_current_thread_renderer = m_openglRender;
    std::array<pl_tex, 4> plPlanes { nullptr, nullptr, nullptr, nullptr };

    // Drain any errors
    while (m_openglRender->glGetError() != GL_NO_ERROR)
    {}

    for (uint i = 0; i < planeCount; ++i)
    {
        MythVideoTextureOpenGL* inTex = Inputs.at(i);
        const GLuint texId = inTex->m_textureId
                             ? inTex->m_textureId
                             : (inTex->m_texture
                                ? inTex->m_texture->textureId()
                                : 0U);
        if (texId == 0U)
        {
            for (uint j = 0; j < i; ++j)
                pl_tex_destroy(m_plOpenGL->gpu, &plPlanes.at(j));
            restoreGLState();
            return false;
        }

        const bool isTwoChannelPlane = (i == 1U) && isSemiPlanar;
        const bool is16BitContainer  = (colorDepth > 8) ||
                                       (MythVideoFrame::ColorDepth(frameFormat) > 8) ||
                                       (frameFormat == FMT_P010) ||
                                       (frameFormat == FMT_P016);

        GLenum iformat = GL_R8;
        if (is16BitContainer)
        {
            const bool glesNoNorm16 =
                m_openglRender->isOpenGLES() &&
                (m_openglRender->format().majorVersion() >= 3) &&
                !m_openglRender->hasExtension(QByteArrayLiteral("GL_EXT_texture_norm16"));
            if (glesNoNorm16 && MythVideoFrame::HardwareFormat(m_inputType))
                iformat = isTwoChannelPlane ? GL_RG16UI : GL_R16UI;
            else
                iformat = isTwoChannelPlane ? GL_RG16   : GL_R16;
        }
        else
        {
            iformat = isTwoChannelPlane ? GL_RG8 : GL_R8;
        }

        struct pl_opengl_wrap_params wrapParams = {};
        wrapParams.texture = texId;
        wrapParams.target  = inTex->m_target;
        wrapParams.width   = inTex->m_size.width();
        wrapParams.height  = inTex->m_size.height();
        wrapParams.iformat = iformat;

        plPlanes.at(i) = pl_opengl_wrap(m_plOpenGL->gpu, &wrapParams);
        // Inside Section 2:
        if (!plPlanes.at(i))
        {
            LOG(VB_GENERAL, LOG_ERR, LOC +
                QString("pl_opengl_wrap FAILED on plane %1 (texId=%2 target=0x%3 iformat=0x%4)")
                .arg(i)
                .arg(texId)
                .arg(wrapParams.target, 0, 16)
                .arg(iformat, 0, 16));
            for (uint j = 0; j < i; ++j)
                pl_tex_destroy(m_plOpenGL->gpu, &plPlanes.at(j));
            restoreGLState();
            return false;
        }
    }

    // 3. Wrap target framebuffer into dstTex
    const int vpWidth  = (m_masterViewportSize.width() > 0)
                         ? m_masterViewportSize.width()
                         : oldViewport.at(2);
    const int vpHeight = (m_masterViewportSize.height() > 0)
                         ? m_masterViewportSize.height()
                         : oldViewport.at(3);

    struct pl_opengl_wrap_params targetParams = {};
    targetParams.framebuffer = static_cast<GLuint>(currentFbo);
    targetParams.width       = vpWidth;
    targetParams.height      = vpHeight;
    if (currentFbo == 0)
    {
        const int rBits = m_openglRender->format().redBufferSize();
        targetParams.iformat = (rBits >= 16) ? GL_RGBA16F
                             : (rBits == 10) ? GL_RGB10_A2
                                             : GL_RGBA8;
    }
    else
    {
        targetParams.iformat = (m_extraFeatures & kGL16BitFBO)
                                   ? GL_RGBA16F
                                   : GL_RGBA8;
    }

    pl_tex dstTex = pl_opengl_wrap(m_plOpenGL->gpu, &targetParams);
    if (!dstTex)
    {
        LOG(VB_GENERAL, LOG_ERR, LOC +
            QString("pl_opengl_wrap FAILED on target FBO %1 (%2x%3)")
            .arg(currentFbo).arg(vpWidth).arg(vpHeight));
        for (uint i = 0; i < planeCount; ++i)
            pl_tex_destroy(m_plOpenGL->gpu, &plPlanes.at(i));
        restoreGLState();
        return false;
    }

    // 4. Construct source pl_frame (image)
    struct pl_frame image = {};
    image.num_planes = static_cast<int>(planeCount);

    for (uint i = 0; i < planeCount; ++i)
    {
        pl_plane& plane = *(image.planes + i);
        plane.texture = plPlanes.at(i);
        if (i == 0U)
        {
            plane.components = 1;
            *(plane.component_mapping + 0) = PL_CHANNEL_Y;
        }
        else if (isSemiPlanar)
        {
            plane.components = 2;
            *(plane.component_mapping + 0) = PL_CHANNEL_CB;
            *(plane.component_mapping + 1) = PL_CHANNEL_CR;
        }
        else
        {
            plane.components = 1;
            *(plane.component_mapping + 0) = (i == 1U) ? PL_CHANNEL_CB : PL_CHANNEL_CR;
        }
    }

    const int chromaLoc = Frame ? Frame->m_chromalocation : m_lastChromaLoc;
    pl_frame_set_chroma_location(&image,
                                 (chromaLoc == AVCHROMA_LOC_CENTER)
                                 ? PL_CHROMA_CENTER
                                 : ((chromaLoc == AVCHROMA_LOC_TOPLEFT)
                                    ? PL_CHROMA_TOP_LEFT
                                    : PL_CHROMA_LEFT)
                                 );

    PopulatePlSourceColor(Frame, frameFormat, image);

    image.crop.x0 = static_cast<float>(m_videoRect.left());
    image.crop.y0 = static_cast<float>(m_videoRect.top());
    image.crop.x1 = static_cast<float>(m_videoRect.left() +
                                       m_videoRect.width());
    image.crop.y1 = static_cast<float>(m_videoRect.top()  +
                                       m_videoRect.height());

    // 5. Construct destination pl_frame (target)
    struct pl_frame target = {};
    target.num_planes = 1;
    pl_plane& dstPlane = *(target.planes + 0);
    dstPlane.texture = dstTex;
    dstPlane.components = 4;
    *(dstPlane.component_mapping + 0) = PL_CHANNEL_R;
    *(dstPlane.component_mapping + 1) = PL_CHANNEL_G;
    *(dstPlane.component_mapping + 2) = PL_CHANNEL_B;
    *(dstPlane.component_mapping + 3) = PL_CHANNEL_A;

    target.repr.sys    = PL_COLOR_SYSTEM_RGB;
    target.repr.levels = PL_COLOR_LEVELS_FULL;
    target.repr.alpha  = PL_ALPHA_INDEPENDENT;

    MythDisplay* display = HasMythMainWindow() ? GetMythMainWindow()->GetDisplay() : nullptr;
    MythHDRPtr hdrState  = display ? display->GetHDRState() : nullptr;
    const bool hdrPassthrough = hdrState && (hdrState->m_currentType != MythHDR::SDR) &&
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
        target.color.transfer     = (display && display->GetEDID().Valid() && display->GetEDID().IsSRGB())
                                    ? PL_COLOR_TRC_SRGB
                                    : PL_COLOR_TRC_BT_1886;
        target.color.hdr.max_luma = PL_COLOR_SDR_WHITE; // 203.0f ITU-R BT.2408 reference
        target.color.hdr.min_luma = 0.0F;               // Let BT.1886 / spline handle black point cleanly
    }

    // Flip target.crop vertically for OpenGL bottom-left origin
    target.crop.x0 = static_cast<float>(m_displayVideoRect.left());
    target.crop.y0 = static_cast<float>(vpHeight - m_displayVideoRect.top());
    target.crop.x1 = static_cast<float>(m_displayVideoRect.left() +
                                        m_displayVideoRect.width());
    target.crop.y1 = static_cast<float>(vpHeight - (m_displayVideoRect.top() +
                                                    m_displayVideoRect.height()));

    // 6. Configure render, chroma upscaling, dithering & tone-mapping parameters
    const bool isActualUpscale =
        (m_displayVideoRect.width() > m_videoDim.width()) ||
        (m_displayVideoRect.height() > m_videoDim.height());

#ifdef USE_COMPUTE
    struct pl_render_params renderParams    = pl_render_high_quality_params;
    struct pl_peak_detect_params peakParams = pl_peak_detect_high_quality_params;
    peakParams.allow_delayed        = true;
    peakParams.percentile           = 99.8F;
    peakParams.smoothing_period     = 20.0F;
    peakParams.scene_threshold_low  = 1.0F;
    peakParams.scene_threshold_high = 3.0F;
    renderParams.peak_detect_params = hdrPassthrough ? nullptr : &peakParams;
#else
    // Use fast/default luma params for standard playback (crucial for
    // 4Kp60) and enable EWA Lanczos when High Quality (Bicubic)
    // upscaling is selected.
    struct pl_render_params renderParams = (m_bicubicUpsize && isActualUpscale)
                                           ? pl_render_high_quality_params
                                           : pl_render_default_params;
    renderParams.peak_detect_params = nullptr;
#endif

    // Always use Catmull-Rom (bicubic) for 4:2:0 -> 4:4:4 chroma
    // upscaling & phase shift
    if (!(m_bicubicUpsize && isActualUpscale) && !renderParams.plane_upscaler)
        renderParams.plane_upscaler = &pl_filter_catmull_rom;
    if (m_bicubicUpsize && isActualUpscale)
        renderParams.antiringing_strength = 0.8F;

    // Enable temporal blue-noise dithering on 8-bit and 10-bit
    // integer surfaces; skip dithering completely on 16-bit float
    // surfaces.
    struct pl_dither_params ditherParams = pl_dither_default_params;
    ditherParams.method   = PL_DITHER_BLUE_NOISE;
    ditherParams.temporal = true;
    renderParams.dither_params = (targetParams.iformat == GL_RGBA16F)
                                     ? nullptr
                                     : &ditherParams;

    struct pl_color_map_params colorParams = pl_color_map_high_quality_params;
    struct pl_color_adjustment colorAdjust = pl_color_adjustment_neutral;

    colorParams.tone_mapping_function = &pl_tone_map_spline;
    colorParams.gamut_mapping         = &pl_gamut_map_perceptual;
    colorParams.metadata              = PL_HDR_METADATA_ANY;
#ifdef USE_COMPUTE
    colorParams.contrast_recovery     = hdrPassthrough ? 0.0F : 0.30F;
#else
    colorParams.contrast_recovery     = 0.0F;
#endif

    const int bright = m_videoColourSpace->GetPictureAttribute(kPictureAttribute_Brightness);
    const int contr  = m_videoColourSpace->GetPictureAttribute(kPictureAttribute_Contrast);
    const int sat    = m_videoColourSpace->GetPictureAttribute(kPictureAttribute_Colour);
    const int hue    = m_videoColourSpace->GetPictureAttribute(kPictureAttribute_Hue);

    if (bright >= 0) colorAdjust.brightness = (static_cast<float>(bright) - 50.0F) / 50.0F;
    if (contr  >= 0) colorAdjust.contrast   = static_cast<float>(contr) / 50.0F;
    if (sat    >= 0) colorAdjust.saturation = static_cast<float>(sat)   / 50.0F;
    if (hue    >= 0) colorAdjust.hue        = static_cast<float>(hue)   * (-3.6F * 3.14159265F / 180.0F);

    renderParams.color_adjustment = &colorAdjust;
    renderParams.color_map_params = &colorParams;

    if (hdrPassthrough != m_lastHdrPassthrough ||
        !qFuzzyCompare(image.color.hdr.max_luma, m_loggedMaxLuma) ||
        !qFuzzyCompare(image.color.hdr.max_cll,  m_loggedMaxCll)  ||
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

        const char* fmtFromTex = (dstTex && dstTex->params.format)
                                 ? dstTex->params.format->name
                                 : nullptr;
        const char* outFmtName = (fmtFromTex && strcmp(fmtFromTex, "fbo") != 0)
                                 ? fmtFromTex
                                 : ((targetParams.iformat == GL_RGB10_A2)
                                    ? "rgb10a2"
                                    : ((targetParams.iformat == GL_RGBA16F)
                                       ? "rgba16f"
                                       : "rgba8"));

        const double dispMaxLuma =
            (hdrPassthrough && hdrState && hdrState->GetMaxLuminance() > 0.0)
                ? hdrState->GetMaxLuminance()
                : static_cast<double>(target.color.hdr.max_luma);

        m_osdColorDepth  = QString("%1-bit").arg(image.repr.bits.color_depth);
        m_osdColorMatrix = QString("%1 (%2)").arg(PlSysName(image.repr.sys),
                                                  PlLevelsName(image.repr.levels));
        m_osdPrimaries   = PlPrimariesName(image.color.primaries);
        m_osdTransfer    = PlTransferName(image.color.transfer);
        m_osdDisplayFmt  = QString("%1 (%2)").arg(outFmtName,
                                                  PlPrimariesName(target.color.primaries));
        m_osdDisplayLuma = QString("%1 nits (%2)")
                               .arg(dispMaxLuma, 0, 'f', 0)
                               .arg(PlTransferName(target.color.transfer));

        LOG(VB_PLAYBACK, LOG_INFO, LOC +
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
            image.color.hdr.max_luma > 0.0F ||
            image.color.hdr.max_cll > 0.0F)
        {
            const char* tmName = colorParams.tone_mapping_function
                                     ? colorParams.tone_mapping_function->name
                                     : "none";
            const char* gmName = colorParams.gamut_mapping
                                     ? colorParams.gamut_mapping->name
                                     : "none";

            const int minLumaDecimals =
                (image.color.hdr.min_luma > 0.0F &&
                 image.color.hdr.min_luma < 0.001F) ? 4 : 3;
            const float dispHdrMax = (image.color.hdr.max_luma > 0.0F)
                                     ? image.color.hdr.max_luma
                                     : 1000.0F;
            m_osdHdrLuma = (image.color.hdr.min_luma > 0.0F)
                           ? QString("%1 - %2 nits")
                           .arg(static_cast<double>(image.color.hdr.min_luma),
                                0, 'f', minLumaDecimals)
                           .arg(static_cast<double>(dispHdrMax), 0, 'f', 0)
                           : QString("%1 nits")
                           .arg(static_cast<double>(dispHdrMax), 0, 'f', 0);

            m_osdHdrCll  = (m_savedMaxCll > 0.0F || m_savedMaxFall > 0.0F)
                           ? QString("%1 / %2 nits")
                           .arg(static_cast<double>(m_savedMaxCll), 0, 'f', 0)
                           .arg(static_cast<double>(m_savedMaxFall), 0, 'f', 0)
                           : tr("N/A");
            m_osdToneMap = hdrPassthrough
                           ? tr("Passthrough")
                           : QString("%1 / %2").arg(tmName, gmName);

            LOG(VB_PLAYBACK, LOG_INFO, LOC +
                QString("Video HDR    : Mastering Luma: %1, "
                        "MaxCLL/FALL: %2, Tone/Gamut-map: %3")
                    .arg(m_osdHdrLuma, m_osdHdrCll, m_osdToneMap));
        }
        else
        {
            m_osdHdrLuma = tr("SDR");
            m_osdHdrCll  = tr("N/A");
            m_osdToneMap = tr("None");
        }

        LOG(VB_PLAYBACK, LOG_INFO, LOC +
            QString("Display Out  : %1x%2 (tex fmt: %3), "
                    "Matrix: %4 (%5), Primaries: %6, Transfer: %7, "
                    "Display Brightness: %8 - %9 cd/m2")
                .arg(m_displayVideoRect.width())
                .arg(m_displayVideoRect.height())
                .arg(outFmtName,
                     PlSysName(target.repr.sys),
                     PlLevelsName(target.repr.levels),
                     PlPrimariesName(target.color.primaries),
                     PlTransferName(target.color.transfer))
                .arg(static_cast<double>(target.color.hdr.min_luma), 0, 'f', 4)
                .arg(dispMaxLuma, 0, 'f', 1));
    }

    // 7. Execute single-pass libplacebo render
    const bool ok = pl_render_image(m_plRenderer, &image, &target, &renderParams);
    if (!ok)
    {
        const struct pl_render_errors errs = pl_renderer_get_errors(m_plRenderer);
        LOG(VB_GENERAL, LOG_ERR, LOC +
            QString("pl_render_image failed (error flags: 0x%1)")
            .arg(static_cast<uint>(errs.errors), 0, 16));
    }

    // 8. Destroy temporary pl_tex wrappers (does not delete
    // underlying GL textures/FBO)
    pl_tex_destroy(m_plOpenGL->gpu, &dstTex);
    for (uint i = 0; i < planeCount; ++i)
        pl_tex_destroy(m_plOpenGL->gpu, &plPlanes.at(i));

    restoreGLState();
    return ok;
}

void MythOpenGLPlaceboVideo::PopulatePlSourceColor(const MythVideoFrame* Frame,
                                                   VideoFrameType FrameFormat,
                                                   pl_frame& Image) const
{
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

    Image.repr.levels = (range == AVCOL_RANGE_JPEG)
                        ? PL_COLOR_LEVELS_FULL
                        : PL_COLOR_LEVELS_LIMITED;
    Image.repr.alpha  = PL_ALPHA_NONE;

    if (depth > 8 || MythVideoFrame::ColorDepth(FrameFormat) > 8 ||
        FrameFormat == FMT_P010 || FrameFormat == FMT_P016)
    {
        const int effectiveDepth = (depth > 8) ? depth : 10;
        const bool colorShifted  = Frame
                                   ? Frame->m_colorshifted
                                   : m_lastColorShifted;
        const bool isShifted     = colorShifted || (FrameFormat == FMT_P010);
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

    const int primaries = Frame ? Frame->m_colorprimaries : m_lastPrimaries;
    const int transfer  = Frame ? Frame->m_colortransfer  : m_lastTransfer;
    const MythHDRVideoPtr hdrMeta = Frame
                                    ? Frame->m_hdrMetadata
                                    : m_lastHdrMetadata;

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
            m_savedMinLuma = static_cast<float>(hdr->m_minMasteringLuminance) * 0.0001F;
        }
        if (hdr->m_maxContentLightLevel > 0 &&
            hdr->m_maxContentLightLevel <= 10000)
        {
            m_savedMaxCll = static_cast<float>(hdr->m_maxContentLightLevel);
        }
        if (hdr->m_maxFrameAverageLightLevel > 0 &&
            hdr->m_maxFrameAverageLightLevel <= 10000)
        {
            m_savedMaxFall = static_cast<float>(hdr->m_maxFrameAverageLightLevel);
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
        LOG(VB_PLAYBACK, LOG_DEBUG, LOC +
            QString("SourceColor: sys=%1 levels=%2 depth=%3/%4 shift=%5 prim=%6 trc=%7 max_luma=%8 min_luma=%9 cll=%10 fall=%11")
            .arg(Image.repr.sys).arg(Image.repr.levels)
            .arg(Image.repr.bits.color_depth).arg(Image.repr.bits.sample_depth).arg(Image.repr.bits.bit_shift)
            .arg(Image.color.primaries).arg(Image.color.transfer)
            .arg(static_cast<double>(Image.color.hdr.max_luma))
            .arg(static_cast<double>(Image.color.hdr.min_luma))
            .arg(static_cast<double>(Image.color.hdr.max_cll))
            .arg(static_cast<double>(Image.color.hdr.max_fall)));
    }
}
