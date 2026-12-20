// std
#include <algorithm>
#include <utility>

// Qt
#include <QPen>

// MythTV
#include "libmythbase/mythconfig.h"
#include "libmythbase/mythcorecontext.h"
#include "libmythbase/mythlogging.h"
#include "libmythui/opengl/mythrenderopengl.h"
#include "mythavutil.h"
#include "opengl/mythopengltonemap.h"
#include "opengl/mythopenglvideo.h"
#include "opengl/mythopenglvideoshaders.h"
#include "tv.h"

// FFmpeg
extern "C" {
#include "libavutil/stereo3d.h"
}

#define LOC QString("GLVid: ")
// static constexpr int8_t MAX_VIDEO_TEXTURES { 10 }; // YV12 Kernel deinterlacer + 1

/**
 * \class MythOpenGLVideo
 *
 * MythOpenGLVideo is responsible for displaying video frames on
 * screen using OpenGL.
 *
 * Frames may be sourced from main or graphics memory and
 * MythOpenGLVideo must handle colourspace conversion, deinterlacing
 * and scaling as required.
 *
 * \note MythOpenGLVideo has no knowledge of buffering, timing and
 * other presentation state. Its role is to render video frames on
 * screen.
*/
MythOpenGLVideo::MythOpenGLVideo(MythRenderOpenGL* Render,
                                 MythVideoColourSpace* ColourSpace,
                                 MythVideoBounds* Bounds,
                                 const MythVideoProfilePtr& VideoProfile,
                                 const QString& Profile)
  : MythVideoGPU(Render, ColourSpace, Bounds, VideoProfile, Profile)
  , m_openglRender(Render)
{
    if (!m_openglRender || !m_videoColourSpace)
    {
        LOG(VB_GENERAL, LOG_ERR, LOC + "Fatal error");
        return;
    }

    OpenGLLocker ctx_lock(m_openglRender);
    if (m_openglRender->isOpenGLES())
        m_gles = m_openglRender->format().majorVersion();

    // Set OpenGL feature support
    m_features      = m_openglRender->GetFeatures();
    m_extraFeatures = m_openglRender->GetExtraFeatures();
    m_valid = true;

    m_chromaUpsamplingFilter = gCoreContext->GetBoolSetting("ChromaUpsamplingFilter", true);
    LOG(VB_PLAYBACK, LOG_INFO, LOC + QString("Chroma upsampling filter %1")
        .arg(m_chromaUpsamplingFilter ? "enabled" : "disabled"));
}

MythOpenGLVideo::~MythOpenGLVideo()
{
    if (!m_openglRender)
        return;

    m_openglRender->makeCurrent();
    MythOpenGLVideo::ResetFrameFormat();
    delete m_toneMap;
    m_openglRender->doneCurrent();
}

void MythOpenGLVideo::ColourSpaceUpdate(bool PrimariesChanged)
{
    OpenGLLocker locker(m_openglRender);

    // Retrieve active color mapping layout macros
    QStringList defines = m_videoColourSpace->GetColourMappingDefines();
    bool hasMappingMacro = defines.contains("COLOURMAPPING");

    // Only recreate the shader if primaries changed AND we don't
    // actually have the 'COLOURMAPPING' macro compiled into our
    // active shader code yet.  This allows the engine to load
    // matrices dynamically without dropping texture handles.
    if (PrimariesChanged && (m_outputType != FMT_NONE) && !hasMappingMacro)
    {
        LOG(VB_GENERAL, LOG_INFO, LOC +
            "Primaries conversion changed - recreating shaders");
        SetupFrameFormat(m_inputType, m_outputType, m_videoDim, m_textureTarget);
    }

    float colourgamma  = m_videoColourSpace->GetColourGamma();
    float displaygamma = 1.0F / m_videoColourSpace->GetDisplayGamma();
    QMatrix4x4 primary = m_videoColourSpace->GetPrimaryMatrix();
    for (size_t i = Progressive; i < ShaderCount; ++i)
    {
        m_openglRender->SetShaderProgramParams(m_shaders[i],
                                               *m_videoColourSpace,
                                               "m_colourMatrix");
        m_openglRender->SetShaderProgramParams(m_shaders[i], primary,
                                               "m_primaryMatrix");
        if (m_shaders[i])
        {
            m_shaders[i]->setUniformValue("m_colourGamma", colourgamma);
            m_shaders[i]->setUniformValue("m_displayGamma", displaygamma);
        }
    }
}

void MythOpenGLVideo::UpdateShaderParameters()
{
    if (m_inputTextureSize.isEmpty())
        return;

    OpenGLLocker locker(m_openglRender);
    bool rect = m_textureTarget == QOpenGLTexture::TargetRectangle;
    GLfloat lineheight = rect ? 1.0F : 1.0F / m_inputTextureSize.height();
    GLfloat maxheight  = rect
                         ? m_videoDispDim.height()
                         : (m_videoDispDim.height() /
                            static_cast<GLfloat>(m_inputTextureSize.height()));
    GLfloat fieldsize  = rect ? 0.5F : m_inputTextureSize.height() / 2.0F;
    QVector4D parameters(lineheight,                                       /* lineheight */
                         static_cast<GLfloat>(m_inputTextureSize.width()), /* 'Y' select */
                         maxheight - lineheight,                           /* maxheight  */
                         fieldsize                                         /* fieldsize  */);

    for (size_t i = Progressive; i < ShaderCount; ++i)
    {
        if (m_shaders[i])
        {
            m_openglRender->EnableShaderProgram(m_shaders[i]);
            m_shaders[i]->setUniformValue("m_frameData", parameters);
            if (BicubicUpsize == i)
            {
                QVector2D size { (rect
                                  ? 1.0F
                                  : static_cast<GLfloat>(m_videoDim.width())),
                                 (rect
                                  ? 1.0F
                                  : static_cast<GLfloat>(m_videoDim.height())) };
                m_shaders[i]->setUniformValue("m_textureSize", size);
            }
        }
    }
}

QString MythOpenGLVideo::GetProfile() const
{
    if (MythVideoFrame::HardwareFormat(m_inputType))
        return TypeToProfile(m_inputType);
    return TypeToProfile(m_outputType);
}

void MythOpenGLVideo::CleanupDeinterlacers()
{
    // If switching off/from basic deinterlacing, then we need to delete and
    // recreate the input textures and sometimes the shaders as well - so start
    // from scratch
    if (m_deinterlacer == DEINT_BASIC && MythVideoFrame::YUVFormat(m_inputType))
    {
        // Note. Textures will be created with linear filtering -
        // which matches no resizing - which should be the case for
        // the basic deinterlacer - and the call to SetupFrameFormat
        // will reset resizing anyway
        LOG(VB_PLAYBACK, LOG_INFO, LOC + "Removing single field textures");
        // revert to YUY2 if preferred
        if ((m_inputType == FMT_YV12) && (m_profile == "opengl"))
            m_outputType = FMT_YUY2;
        SetupFrameFormat(m_inputType, m_outputType, m_videoDim,
                         m_textureTarget);
        emit OutputChanged(m_videoDim, m_videoDim, -1.0F);
    }
    m_fallbackDeinterlacer = DEINT_NONE;
    m_deinterlacer = DEINT_NONE;
    m_deinterlacer2x = false;
}

bool MythOpenGLVideo::AddDeinterlacer(const MythVideoFrame* Frame,
                                      FrameScanType Scan,
                                      MythDeintType Filter  /* = DEINT_SHADER */,
                                      bool CreateReferences /* = true */)
{
    if (!Frame)
        return false;

    // do we want an opengl shader?  shaders trump CPU deinterlacers
    // if selected and driver deinterlacers will only be available
    // under restricted circumstances
    // N.B. there should in theory be no situation in which shader
    // deinterlacing is not available for software formats, hence
    // there should be no need to fallback to cpu

    if (!is_interlaced(Scan) || Frame->m_alreadyDeinterlaced)
    {
        CleanupDeinterlacers();
        return false;
    }

    m_deinterlacer2x = true;
    MythDeintType deinterlacer = Frame->GetDoubleRateOption(Filter);
    MythDeintType other        = Frame->GetDoubleRateOption(DEINT_DRIVER);
    if (other) // another double rate deinterlacer is enabled
    {
        CleanupDeinterlacers();
        return false;
    }

    if (!deinterlacer)
    {
        m_deinterlacer2x = false;
        deinterlacer = Frame->GetSingleRateOption(Filter);
        other        = Frame->GetSingleRateOption(DEINT_DRIVER);
        if (!deinterlacer || other) // no shader deinterlacer needed
        {
            CleanupDeinterlacers();
            return false;
        }
    }

    // if we get this far, we cannot use driver deinterlacers, shader
    // deints are preferred over cpu, we have a deinterlacer but don't
    // actually care whether it is single or double rate
    if (m_deinterlacer == deinterlacer ||
        (m_fallbackDeinterlacer && (m_fallbackDeinterlacer == deinterlacer)))
        return true;

    // Lock
    OpenGLLocker ctx_lock(m_openglRender);

    // delete old reference textures
    MythVideoTextureOpenGL::DeleteTextures(m_openglRender, m_prevTextures);
    MythVideoTextureOpenGL::DeleteTextures(m_openglRender, m_nextTextures);

    // For basic deinterlacing of software frames, we now create 2
    // sets of field based textures - which is the same approach taken
    // by the CPU based onefield/bob deinterlacer and the EGL basic
    // deinterlacer. The advantages of this approach are:-
    //  - no dependent texturing in the samplers (it is just a basic
    //    YUV to RGB conversion in the shader)
    //  - better quality (the onefield shader line doubles but does
    //    not have the implicit interpolation/smoothing of using
    //    separate textures directly, which leads to 'blockiness').
    //  - as we are not sampling other fields, there is no need to use
    //    an intermediate framebuffer to ensure accurate sampling - so
    //    we can skip the resize stage.
    //
    // YUYV formats are currently not supported as it does not work
    // correctly - force YV12 instead.

    if (deinterlacer == DEINT_BASIC && MythVideoFrame::YUVFormat(m_inputType))
    {
        if (m_outputType == FMT_YUY2)
        {
            LOG(VB_GENERAL, LOG_INFO, LOC +
                "Forcing OpenGL YV12 for basic deinterlacer");
            m_outputType = FMT_YV12;
        }
        MythVideoTextureOpenGL::DeleteTextures(m_openglRender, m_inputTextures);
        QSize size(m_videoDim.width(), m_videoDim.height() >> 1);
        std::vector<QSize> sizes;
        sizes.emplace_back(size);
        // N.B. If we are currently resizing, it will be turned off for this
        // deinterlacer, so the default linear texture filtering is OK.
        m_inputTextures = MythVideoTextureOpenGL::CreateTextures(m_openglRender, m_inputType, m_outputType, sizes);
        // nextTextures will hold the other field
        m_nextTextures = MythVideoTextureOpenGL::CreateTextures(m_openglRender, m_inputType, m_outputType, sizes);
        LOG(VB_PLAYBACK, LOG_INFO, LOC +
            QString("Created %1 single field textures")
            .arg(m_inputTextures.size() * 2));
        // Con MythVideoBounds into display the field only
        emit OutputChanged(m_videoDim, size, -1.0F);
    }

    // sanity check max texture units. Should only be an issue on old
    // hardware (e.g. Pi)
    int max = m_openglRender->GetMaxTextureUnits();
    uint refstocreate = ((deinterlacer == DEINT_HIGH) && CreateReferences)
                        ? 2 : 0;
    int totaltextures = static_cast<int>(MythVideoFrame::GetNumPlanes(m_outputType)) * static_cast<int>(refstocreate + 1);
    if (totaltextures > max)
    {
        m_fallbackDeinterlacer = deinterlacer;
        LOG(VB_GENERAL, LOG_WARNING, LOC +
            QString("Insufficent texture units for deinterlacer '%1' (%2 < %3)")
            .arg(MythVideoFrame::DeinterlacerName(deinterlacer | DEINT_SHADER, m_deinterlacer2x)).arg(max)
            .arg(totaltextures));
        deinterlacer = DEINT_BASIC;
        LOG(VB_GENERAL, LOG_WARNING, LOC + QString("Falling back to '%1'")
            .arg(MythVideoFrame::DeinterlacerName(deinterlacer | DEINT_SHADER, m_deinterlacer2x)));
    }

    // create new deinterlacers - the old ones will be deleted
    if (!(CreateVideoShader(InterlacedBot, deinterlacer) && CreateVideoShader(InterlacedTop, deinterlacer)))
        return false;

    // create the correct number of reference textures
    if (refstocreate)
    {
        std::vector<QSize> sizes;
        sizes.emplace_back(m_videoDim);
        m_prevTextures = MythVideoTextureOpenGL::CreateTextures(m_openglRender,
                                                                m_inputType,
                                                                m_outputType,
                                                                sizes);
        m_nextTextures = MythVideoTextureOpenGL::CreateTextures(m_openglRender,
                                                                m_inputType,
                                                                m_outputType,
                                                                sizes);
        // ensure we use GL_NEAREST if resizing is already active and needed
        if ((m_resizing & Sampling) == Sampling)
        {
            MythVideoTextureOpenGL::SetTextureFilters(m_openglRender,
                                                      m_prevTextures,
                                                      QOpenGLTexture::Nearest);
            MythVideoTextureOpenGL::SetTextureFilters(m_openglRender,
                                                      m_nextTextures,
                                                      QOpenGLTexture::Nearest);
        }
    }

    // ensure they work correctly
    UpdateColourSpace(false);
    UpdateShaderParameters();
    m_deinterlacer = deinterlacer;

    LOG(VB_PLAYBACK, LOG_INFO, LOC +
        QString("Created deinterlacer '%1' (%2->%3)")
        .arg(MythVideoFrame::DeinterlacerName(m_deinterlacer | DEINT_SHADER,
                                              m_deinterlacer2x),
             MythVideoFrame::FormatDescription(m_inputType),
             MythVideoFrame::FormatDescription(m_outputType)));
    return true;
}

/*! \brief Create the appropriate shader for the operation Type
 *
 * \note Shader cost is calculated as 1 per texture read and 2 per
 * dependent read.
 * If there are alternative shader conditions, the worst case is used.
 * (A dependent read is defined as any texture read that does not use
 * the exact texture coordinates passed into the fragment shader)
*/
bool MythOpenGLVideo::CreateVideoShader(VideoShaderType Type,
                                        MythDeintType Deint)
{
    if (!m_openglRender)
        return false;

    OpenGLLocker ctx_lock(m_openglRender);

    // Delete any existing shader
    if (m_shaders.at(Type))
        m_openglRender->DeleteShaderProgram(m_shaders.at(Type));
    m_shaders.at(Type) = nullptr;

    QStringList defines;
    QString vertex = DefaultVertexShader;
    QString fragment;
    int cost = 1;

    if (m_textureTarget == GL_TEXTURE_EXTERNAL_OES)
        defines << "EXTOES";

    if ((Default == Type) || (BicubicUpsize == Type) ||
        (!MythVideoFrame::YUVFormat(m_outputType)))
    {
        QString glsldefines;
        for (const QString& define : std::as_const(defines))
            glsldefines += QString("#define MYTHTV_%1\n").arg(define);
        fragment = glsldefines + YUVFragmentExtensions +
                   ((BicubicUpsize == Type)
                    ? BicubicShader
                    : RGBFragmentShader);

#if CONFIG_MEDIACODEC
        if (FMT_MEDIACODEC == m_inputType)
            vertex = MediaCodecVertexShader;
#endif
    }
    // no interlaced shaders yet (i.e. interlaced chroma upsampling -
    // not deinterlacers)
    else
    {
        fragment = YUVFragmentShader;
        QString extensions = YUVFragmentExtensions;
        QString glsldefines;

        // Any software frames that are not 8bit need to use unsigned
        // integer samplers with GLES3.x - which need more modern
        // shaders.
        // Desktop OpenGL supports R16_UNorm normalized textures
        // natively with YUVFragmentShader.
        if ((m_gles > 2) && (MythVideoFrame::ColorDepth(m_inputType) > 8))
        {
            static const QString glsl300("#version 300 es\n");
            fragment   = GLSL300YUVFragmentShader;
            extensions = GLSL300YUVFragmentExtensions;
            vertex     = glsl300 + GLSL300VertexShader;
            glsldefines.append(glsl300);
        }

        bool kernel = false;
        bool topfield = InterlacedTop == Type;
        bool progressive = (Progressive == Type) || (Deint == DEINT_NONE);
        if (MythVideoFrame::FormatIs420(m_outputType) ||
            MythVideoFrame::FormatIs422(m_outputType) ||
            MythVideoFrame::FormatIs444(m_outputType))
        {
            defines << "YV12";
            cost = 3;
        }
        else if (MythVideoFrame::FormatIsNV12(m_outputType))
        {
            defines << "NV12";
            cost = 2;
        }
        else if (FMT_YUY2 == m_outputType)
        {
            defines << "YUY2";
        }

#if CONFIG_VIDEOTOOLBOX
        // N.B. Rectangular texture support is only currently used for
        // VideoToolBox video frames which are NV12. Do not use
        // rectangular textures for the 'default' shaders as it breaks
        // video resizing and would require changes to our
        // FramebufferObject code.
        if ((m_textureTarget == QOpenGLTexture::TargetRectangle) && (Default != Type))
            defines << "RECTS";
#endif
        if (!progressive)
        {
            bool basic = Deint == DEINT_BASIC &&
                         MythVideoFrame::YUVFormat(m_inputType);
            // Chroma upsampling filter
            if ((MythVideoFrame::FormatIs420(m_outputType) ||
                 MythVideoFrame::FormatIsNV12(m_outputType)) &&
                m_chromaUpsamplingFilter && !basic)
            {
                defines << "CUE";
            }

            // field
            if (topfield && !basic)
                defines << "TOPFIELD";

            switch (Deint)
            {
                case DEINT_BASIC:
                    if (!basic)
                    {
                        cost *= 2;
                        defines << "ONEFIELD";
                    }
                    break;
                case DEINT_MEDIUM:
                    cost *= 5;
                    defines << "LINEARBLEND";
                    break;
                case DEINT_HIGH:
                    cost *= 15;
                    defines << "KERNEL";
                    kernel = true;
                    break;
                default:
                    break;
            }
        }

        // Customise sampleYUV and kernel functions for the required
        // number of textures/planes. MUST replace s_texture2 ->
        // s_texture1 -> s_texture0 in descending order so
        // replacements never collide!
        int count = MythVideoFrame::GetNumPlanes(m_outputType);
        if (count > 1)
        {
            QStringList replacelist0;
            QStringList replacelist1;
            QStringList replacelist2;
            replacelist0.reserve(count);
            replacelist1.reserve(count);
            replacelist2.reserve(count);
            for (int i = 0; i < count; ++i)
            {
                replacelist0 << QString("s_texture%1").arg(i);
                replacelist1 << QString("s_texture%1").arg(i + count);
                replacelist2 << QString("s_texture%1").arg(i + (count * 2));
            }
            fragment.replace("s_texture2", replacelist2.join(", "));
            fragment.replace("s_texture1", replacelist1.join(", "));
            fragment.replace("s_texture0", replacelist0.join(", "));

            for (int i = 0; i < 2; ++i)
            {
                QString find1 = QString("sampler2D kernelTex%1").arg(i);
                QString find2 = QString("kernelTex%1").arg(i);
                replacelist1.clear();
                replacelist2.clear();
                for (int j = 0; j < count; ++j)
                {
                    replacelist1 << QString("sampler2D kernelTexture%1%2")
                        .arg(i).arg(j);
                    replacelist2 << QString("kernelTexture%1%2")
                        .arg(i).arg(j);
                }
                fragment.replace(find1, replacelist1.join(", "));
                fragment.replace(find2, replacelist2.join(", "));
            }
        }

        // Retrieve colour mappping defines
        defines << m_videoColourSpace->GetColourMappingDefines();

        // Add defines
        for (const QString& define : std::as_const(defines))
            glsldefines += QString("#define MYTHTV_%1\n").arg(define);

        // Add the required samplers
        int start = 0;
        int end   = count;
        if (kernel)
        {
            end *= 3;
            if (topfield)
                start += count;
            else
                end -= count;
        }
        QString glslsamplers;
        for (int i = start; i < end; ++i)
            glslsamplers += QString("uniform sampler2D s_texture%1;\n").arg(i);

        // construct the final shader string
        fragment = glsldefines + extensions + glslsamplers + fragment;
    }

    m_shaderCost.at(Type) = cost;
    QOpenGLShaderProgram *program = m_openglRender->CreateShaderProgram(vertex, fragment);
    if (!program)
        return false;

    m_shaders.at(Type) = program;
    return true;
}

bool MythOpenGLVideo::SetupFrameFormat(VideoFrameType InputType,
                                       VideoFrameType OutputType,
                                       QSize Size, GLenum TextureTarget)
{
    QString texnew { "2D" };
    if (TextureTarget == QOpenGLTexture::TargetRectangle)
        texnew = "Rect";
    else if (TextureTarget == GL_TEXTURE_EXTERNAL_OES)
        texnew = "OES";

    QString texold { "2D" };
    if (m_textureTarget == QOpenGLTexture::TargetRectangle)
        texold = "Rect";
    else if (m_textureTarget == GL_TEXTURE_EXTERNAL_OES)
        texold = "OES";

    LOG(VB_GENERAL, LOG_INFO, LOC +
        QString("New frame format: %1:%2 %3x%4 (Tex: %5) -> %6:%7 %8x%9 (Tex: %10)")
        .arg(MythVideoFrame::FormatDescription(m_inputType),
             MythVideoFrame::FormatDescription(m_outputType),
             QString::number(m_videoDim.width()),
             QString::number(m_videoDim.height()),
             texold,
             MythVideoFrame::FormatDescription(InputType),
             MythVideoFrame::FormatDescription(OutputType),
             QString::number(Size.width()),
             QString::number(Size.height()))
        .arg(texnew));

    ResetFrameFormat();

    m_inputType = InputType;
    m_outputType = OutputType;
    m_textureTarget = TextureTarget;
    m_videoDim = Size;

    // This is only currently needed for RGBA32 frames from composed
    // DRM_PRIME textures that may be half height for simple bob
    // deinterlacing
    if (m_inputType == FMT_DRMPRIME && m_outputType == FMT_RGBA32)
        emit OutputChanged(m_videoDim, m_videoDim, -1.0F);

    if (!MythVideoFrame::HardwareFormat(InputType))
    {
        std::vector<QSize> sizes;
        sizes.push_back(Size);
        m_inputTextures = MythVideoTextureOpenGL::CreateTextures(m_openglRender, m_inputType, m_outputType, sizes);
        if (m_inputTextures.empty())
        {
            LOG(VB_GENERAL, LOG_ERR, LOC + "Failed to create input textures");
            return false;
        }

        m_inputTextureSize = m_inputTextures[0]->m_totalSize;
        LOG(VB_PLAYBACK, LOG_INFO, LOC +
            QString("Created %1 input textures for '%2'")
            .arg(m_inputTextures.size()).arg(GetProfile()));
    }
    else
    {
        m_inputTextureSize = Size;
    }

    // Create shaders
    if (!CreateVideoShader(Default) || !CreateVideoShader(Progressive))
        return false;

    UpdateColourSpace(false);
    UpdateShaderParameters();
    return true;
}

void MythOpenGLVideo::ResetFrameFormat()
{
    for (auto & shader : m_shaders)
        if (shader)
            m_openglRender->DeleteShaderProgram(shader);
    m_shaders.fill(nullptr);
    m_shaderCost.fill(1);
    MythVideoTextureOpenGL::DeleteTextures(m_openglRender, m_inputTextures);
    MythVideoTextureOpenGL::DeleteTextures(m_openglRender, m_prevTextures);
    MythVideoTextureOpenGL::DeleteTextures(m_openglRender, m_nextTextures);
    m_textureTarget = QOpenGLTexture::Target2D;
    m_fallbackDeinterlacer = DEINT_NONE;
    m_openglRender->DeleteFramebuffer(m_frameBuffer);
    m_openglRender->DeleteTexture(m_frameBufferTexture);
    m_frameBuffer = nullptr;
    m_frameBufferTexture = nullptr;

    MythVideoGPU::ResetFrameFormat();
}

/// \brief Update the current input texture using the data from the
/// given video frame.
void MythOpenGLVideo::PrepareFrame(MythVideoFrame* Frame, FrameScanType Scan)
{
    if (Frame->m_type == FMT_NONE)
        return;

    // Hardware frames are retrieved/updated in PrepareFrame but we
    // need to reset software frames now if necessary
    if (MythVideoFrame::HardwareFormat(Frame->m_type))
    {
        if ((!MythVideoFrame::HardwareFormat(m_inputType)) && (m_inputType != FMT_NONE))
        {
            LOG(VB_PLAYBACK, LOG_INFO, LOC + "Resetting input format");
            ResetFrameFormat();
        }
        return;
    }

    // Sanitise frame
    if ((Frame->m_width < 1) || (Frame->m_height < 1) || !Frame->m_buffer)
    {
        LOG(VB_GENERAL, LOG_ERR, LOC + "Invalid software frame");
        return;
    }

    // Can we render this frame format
    if (!MythVideoFrame::YUVFormat(Frame->m_type))
    {
        LOG(VB_GENERAL, LOG_ERR, LOC + "Frame format is not supported");
        return;
    }

    // lock
    OpenGLLocker ctx_lock(m_openglRender);

    // check for input changes
    if ((Frame->m_width  != m_videoDim.width()) ||
        (Frame->m_height != m_videoDim.height()) ||
        (Frame->m_type  != m_inputType))
    {
        VideoFrameType frametype = Frame->m_type;
        if ((frametype == FMT_YV12) && (m_profile == "opengl"))
            frametype = FMT_YUY2;
        QSize size(Frame->m_width, Frame->m_height);
        if (!SetupFrameFormat(Frame->m_type, frametype, size,
                              QOpenGLTexture::Target2D))
            return;
    }

    // Setup deinterlacing if required
    AddDeinterlacer(Frame, Scan);

    if (VERBOSE_LEVEL_CHECK(VB_GPU, LOG_INFO))
        m_openglRender->logDebugMarker(LOC + "UPDATE_FRAME_START");

    m_videoColourSpace->UpdateColourSpace(Frame);

    // Rotate textures if necessary
    bool current = true;
    if ((m_deinterlacer == DEINT_MEDIUM || m_deinterlacer == DEINT_HIGH) &&
        !m_nextTextures.empty() && !m_prevTextures.empty())
    {
        if (qAbs(Frame->m_frameCounter - m_discontinuityCounter) > 1)
            ResetTextures();
        std::vector<MythVideoTextureOpenGL*> temp = m_prevTextures;
        m_prevTextures = m_inputTextures;
        m_inputTextures = m_nextTextures;
        m_nextTextures = std::move(temp);
        current = false;
    }

    m_discontinuityCounter = Frame->m_frameCounter;

    if (m_deinterlacer == DEINT_BASIC)
    {
        // first field. Fake the pitches
        FramePitches pitches = Frame->m_pitches;
        Frame->m_pitches[0] = Frame->m_pitches[0] << 1;
        Frame->m_pitches[1] = Frame->m_pitches[1] << 1;
        Frame->m_pitches[2] = Frame->m_pitches[2] << 1;
        MythVideoTextureOpenGL::UpdateTextures(m_openglRender,
                                               Frame, m_inputTextures);
        // second field. Fake the offsets as well.
        FrameOffsets offsets = Frame->m_offsets;
        Frame->m_offsets[0] = Frame->m_offsets[0] + pitches[0];
        Frame->m_offsets[1] = Frame->m_offsets[1] + pitches[1];
        Frame->m_offsets[2] = Frame->m_offsets[2] + pitches[2];
        MythVideoTextureOpenGL::UpdateTextures(m_openglRender,
                                               Frame, m_nextTextures);
        Frame->m_pitches = pitches;
        Frame->m_offsets = offsets;
    }
    else
    {
        MythVideoTextureOpenGL::UpdateTextures(m_openglRender,
                                               Frame, (current
                                                       ? m_inputTextures
                                                       : m_nextTextures));
    }

    if (VERBOSE_LEVEL_CHECK(VB_GPU, LOG_INFO))
        m_openglRender->logDebugMarker(LOC + "UPDATE_FRAME_END");
}

void MythOpenGLVideo::RenderFrame(MythVideoFrame* Frame, bool TopFieldFirst,
                                  FrameScanType Scan,
                                  StereoscopicMode StereoOverride,
                                  bool DrawBorder)
{
    // Context Verification
    // Ensure the underlying OpenGL abstract rendering context
    // interface is valid.  If the rendering driver has encountered an
    // explicit device-lost scenario or failed to attach, abort
    // immediately to protect the execution queue.
    if (!m_openglRender)
        return;

    OpenGLLocker locker(m_openglRender);

    // GPU Debug Marker Placement
    // Instrument the hardware execution timeline. Inserting trace
    // markers helps developers profile complex operations like
    // asynchronous decoding transfers and color-space conversions
    // across software and hardware pipelines.
    if (VERBOSE_LEVEL_CHECK(VB_GPU, LOG_INFO))
        m_openglRender->logDebugMarker(LOC + "RENDER_FRAME_START");

    // Target State Flags Initialization
    // Initialize state flags tracking whether the surface utilizes
    // hardware direct rendering textures, if a cached offscreen
    // framebuffer needs to be used as a fallback, or if the GPU
    // utilizes a tiled rasterization architecture (prevalent on
    // embedded SoCs like the Raspberry Pi).
    bool hwframes = false;
    bool useframebufferimage = false;
    bool tiled = m_extraFeatures & kGLTiled;

    // Offscreen Buffering Determination
    // Determine if the pipeline must reserve or fallback to an
    // offscreen Framebuffer Stage.  This is explicitly required for
    // specific hardware textures (such as VDPAU, NVDEC, or VAAPI
    // surface wrappers) to preserve the last successfully processed
    // frame handle when a user pauses or seeks, preventing the
    // display from clearing to black or dropping surface references.
    VideoResizing resize = None;
    if (Frame)
        resize = (MythVideoFrame::HardwareFramesFormat(Frame->m_type)
                  ? Framebuffer : None);
    else
        resize = (MythVideoFrame::HardwareFramesFormat(m_inputType)
                  ? Framebuffer : None);

    // Hardware Acceleration Subsystem Interrogation
    // If the standard software input texture vector is empty, the
    // incoming frame is a native GPU surface wrapper.  Invoke the
    // Interop engine to bind, validate, and retrieve the physical
    // hardware textures (e.g., P010 textures from VAAPI).
    std::vector<MythVideoTextureOpenGL*> inputtextures = m_inputTextures;
    if (inputtextures.empty())
    {
        if (Frame)
        {
            Frame->m_displayed = false;
            Frame->m_srcRect = m_videoRect;
            Frame->m_dstRect = m_displayVideoRect;
        }

        // Direct memory transaction: fetches hardware backing store
        // components into OpenGL textures.
        inputtextures = MythOpenGLInterop::Retrieve(m_openglRender,
                                                    m_videoColourSpace,
                                                    Frame, Scan);

        // This ensures any frame format revisions (e.g., 10-bit
        // software-decoded P010) force a matrix recalculation inside
        // our updated descriptor logic.
        if (Frame)
            m_videoColourSpace->UpdateColourSpace(Frame);

        // Immediate Return Pass: If the specific Interop engine has
        // already drawn or blitted the surface directly to an
        // underlying hardware layer (e.g., direct DRM-PRIME
        // projection), bypass the remaining pipeline steps.
        if (Frame && Frame->m_displayed)
            return;

        // Dynamic Format Reinitialization
        // Check if the hardware texture descriptors match the current
        // active format configurations.  If a format change is
        // detected (e.g., switching from 8-bit NV12 to 10-bit P010 or
        // vice-versa), trigger an immediate structural recreation of
        // the texture banks and shader definitions.
        if (!inputtextures.empty())
        {
            hwframes = true;
            QSize newsize = inputtextures[0]->m_size;
            VideoFrameType newsourcetype = inputtextures[0]->m_frameType;
            VideoFrameType newtargettype = inputtextures[0]->m_frameFormat;
            GLenum newtargettexture = inputtextures[0]->m_target;
            if ((m_outputType != newtargettype) ||
                (m_textureTarget != newtargettexture) ||
                (m_inputType != newsourcetype) ||
                (newsize != m_inputTextureSize))
            {
                SetupFrameFormat(newsourcetype, newtargettype,
                                 newsize, newtargettexture);
            }

#if CONFIG_MEDIACODEC
            // Android MediaCodec Pass-Through Matrix: Apply
            // hardware-supplied coordinate transform matrices
            // directly to the uniform variables of the active shader
            // program.
            if (FMT_MEDIACODEC == m_inputType)
            {
                if (inputtextures[0]->m_transform && m_shaders[Default])
                {
                    m_openglRender->EnableShaderProgram(m_shaders[Default]);
                    m_shaders[Default]->setUniformValue("u_transform",
                                               *inputtextures[0]->m_transform);
                }
            }
#endif
            // Shader Deinterlacing Injection: Fall back to
            // GLSL-driven deinterlacing if the active hardware
            // decoder wrapper lacks dedicated hardware video
            // post-processing (VPP) components.
            if (inputtextures[0]->m_allowGLSLDeint)
                AddDeinterlacer(Frame, Scan, DEINT_SHADER | DEINT_CPU, false);
        }
        else
        {
            // Offscreen Image Fallback Cache Evaluation
            // If both software and hardware query methods return zero
            // valid planes, evaluate the fallback cache. If a resize
            // framebuffer handle is live, fallback gracefully to
            // displaying the previous cached texture frame to prevent
            // video flickering.
            if ((resize == Framebuffer) && m_frameBuffer &&
                m_frameBufferTexture)
            {
                LOG(VB_PLAYBACK, LOG_DEBUG, "Using existing framebuffer");
                useframebufferimage = true;
            }
            else
            {
                LOG(VB_PLAYBACK, LOG_DEBUG, LOC + "Nothing to display");
                m_openglRender->SetViewPort(QRect(QPoint(),
                                                  m_masterViewportSize));
                return;
            }
        }
    }

    // Active Shader Mapping and Progressive/Interlaced Detection
    // Evaluate spatial scan layout parameters to choose the
    // appropriate shader entry index.  This dynamically assigns the
    // pipeline to Progressive, Interlaced Top-Field-First, or
    // Interlaced Bottom-Field-First channels.
    bool deinterlacing = false;
    bool basicdeinterlacing = false;
    bool yuvoutput = MythVideoFrame::YUVFormat(m_outputType);
    VideoShaderType program = yuvoutput ? Progressive : Default;
    if (m_deinterlacer != DEINT_NONE)
    {
        if (Scan == kScan_Interlaced)
        {
            program = TopFieldFirst ? InterlacedTop : InterlacedBot;
            deinterlacing = true;
        }
        else if (Scan == kScan_Intr2ndField)
        {
            program = TopFieldFirst ? InterlacedBot : InterlacedTop;
            deinterlacing = true;
        }

        // Basic Bob Deinterlacer Plane Override: If utilizing basic
        // single-field deinterlacing, swap the input pointers
        // directly to the second isolated plane buffer to streamline
        // operations.
        if (deinterlacing && m_deinterlacer == DEINT_BASIC &&
            MythVideoFrame::YUVFormat(m_inputType))
        {
            basicdeinterlacing = true;
            if (program == InterlacedBot)
                inputtextures = m_nextTextures;
        }
    }

    // Diagnostic On-Screen Display (OSD) Registration
    // Bind active deinterlacing metrics to the persistent video frame
    // metadata handles.  This provides accurate reporting variables
    // for diagnostic telemetry tools and performance profiling
    // overlays.
    if (deinterlacing && Frame)
    {
        Frame->m_deinterlaceInuse = m_deinterlacer | DEINT_SHADER;
        Frame->m_deinterlaceInuse2x = m_deinterlacer2x;
    }

    // HDR Tone-Mapping Interception

    // Check if high-dynamic range floating-point color mapping
    // corrections are requested.  If tone-mapping is active, force an
    // offscreen rendering pass to map wide-gamut highlights down into
    // standard color bounds.
    if (m_toneMap)
        resize |= ToneMap;

    // Sampling Geometry and Resizing Pass Profiling

    // Evaluate downscaling conditions. If the physical height
    // dimensions of the source exceed the resolution of the
    // destination viewport, force intermediate calculations through
    // an offscreen framebuffer pass to preserve fine detail and
    // prevent high bit-depth aliasing artifacts.
    if (yuvoutput && !resize)
    {
        if (deinterlacing && !basicdeinterlacing &&
            (m_videoDispDim.height() > m_displayVideoRect.height()))
            resize |= Deinterlacer;

        if (FMT_YUY2 == m_outputType)
            resize |= Sampling;

        // HIGH BIT-DEPTH PROTECTION BLOCK: On modern OpenGL ES 3.x
        // engines, high bit-depth pixel elements (>8-bit color
        // components) are mapped to integer texture targets and
        // handled via unsigned integer samplers (isampler2D).  In
        // these configurations, forcing linear magnification filters
        // triggers hardware generation faults.  We explicitly
        // calculate a `Sampling` modifier flag to ensure these
        // texturing surfaces follow driver requirements.
        if ((m_gles > 2) && (MythVideoFrame::ColorDepth(m_inputType) > 8))
        {
            resize |= Sampling;
        }

        // Performance Balancing and Cost Estimation Optimization
        // Estimate the resource impact of offscreen blitting
        // vs. on-screen execution.  If a direct rasterization pass
        // requires heavy pixel modifications, calculating
        // intermediate frames inside an offscreen buffer can
        // significantly lower overall GPU compute overhead.
        if (!resize && !tiled && !basicdeinterlacing)
        {
            int totexture    = m_videoDispDim.width() *
                               m_videoDispDim.height() * m_shaderCost[program];
            int blitcost     = m_displayVideoRect.width() *
                               m_displayVideoRect.height() *
                               m_shaderCost[Default];
            int noresizecost = m_displayVideoRect.width() *
                               m_displayVideoRect.height() *
                               m_shaderCost[program];
            if ((totexture + blitcost) < noresizecost)
                resize |= Performance;
        }
    }

    // High-Quality Upscaling Verification
    // Evaluate upscaling dimensions. If upscaling is requested and
    // bicubic filtering options are active, prepare the appropriate
    // high-quality resizing parameters.
    if (m_bicubicUpsize)
        SetupBicubic(resize);

    // Filtering State Transition Management
    // Evaluate structural scaling status modifications. If offscreen
    // scaling operations are no longer required, purge active
    // offscreen texture references and restore standard linear
    // filters.
    bool needresize = resize && (!MythVideoFrame::FormatIsRGB(m_outputType) ||
                                 (resize != Bicubic));

    if (!needresize && m_resizing)
    {
        if (m_frameBufferTexture)
        {
            m_openglRender->DeleteTexture(m_frameBufferTexture);
            m_frameBufferTexture = nullptr;
        }
        if (m_frameBuffer)
        {
            m_openglRender->DeleteFramebuffer(m_frameBuffer);
            m_frameBuffer = nullptr;
        }
        MythVideoTextureOpenGL::SetTextureFilters(m_openglRender,
                                                  m_inputTextures,
                                                  QOpenGLTexture::Linear);
        MythVideoTextureOpenGL::SetTextureFilters(m_openglRender,
                                                  m_prevTextures,
                                                  QOpenGLTexture::Linear);
        MythVideoTextureOpenGL::SetTextureFilters(m_openglRender,
                                                  m_nextTextures,
                                                  QOpenGLTexture::Linear);
        m_resizing = None;
        LOG(VB_PLAYBACK, LOG_INFO, LOC + "Disabled resizing");
    }
    else if (!m_resizing && needresize)
    {
        // If high bit-depth integer texturing channels are active, we
        // must use `QOpenGLTexture::Nearest` filtering to comply with
        // driver constraints.  Applying linear filters to raw integer
        // formats will result in silent driver failures or blank
        // frames.
        QOpenGLTexture::Filter filter = QOpenGLTexture::Linear;
        if ((resize & Sampling) == Sampling)
        {
            filter = QOpenGLTexture::Nearest;
        }

        MythVideoTextureOpenGL::SetTextureFilters(m_openglRender,
                                                  m_inputTextures, filter);
        MythVideoTextureOpenGL::SetTextureFilters(m_openglRender,
                                                  m_prevTextures, filter);
        MythVideoTextureOpenGL::SetTextureFilters(m_openglRender,
                                                  m_nextTextures, filter);
        m_resizing = resize;
        LOG(VB_PLAYBACK, LOG_INFO, LOC +
            QString("Resizing from %1x%2 to %3x%4 for %5")
            .arg(m_videoDispDim.width()).arg(m_videoDispDim.height())
            .arg(m_displayVideoRect.width()).arg(m_displayVideoRect.height())
            .arg(VideoResizeToString(resize)));
    }

    // Hardware Frame Filtering Synchronization
    // Ensure hardware surface filtering properties match the active
    // scaling states to maintain sharp texel distribution and
    // consistent image output across frames.
    if (hwframes)
    {
        QOpenGLTexture::Filter filter = resize.testFlag(Sampling) ? QOpenGLTexture::Nearest : QOpenGLTexture::Linear;
        if (inputtextures[0]->m_filter != filter)
            MythVideoTextureOpenGL::SetTextureFilters(m_openglRender,
                                                      inputtextures, filter);
    }

    // Geometry Coordinate Assignment: Establish bounding geometry
    // coordinates for the video plane pass.
    QRect trect(m_videoRect);

    // Offscreen Framebuffer Generation Pass
    // If dynamic resizing or tone-mapping is active, redirect the
    // rendering commands to an offscreen buffer.  This allows the
    // pipeline to decouple texture mapping operations from the
    // on-screen display viewport constraints.
    if (needresize)
    {
        MythVideoTextureOpenGL* nexttexture = nullptr;

        if (useframebufferimage)
        {
            if (m_toneMap)
            {
                nexttexture = m_toneMap->GetTexture();
                trect = QRect(QPoint(0, 0), m_displayVideoRect.size());
            }
            else
            {
                nexttexture = m_frameBufferTexture;
            }
        }
        else if (m_toneMap)
        {
            if (VERBOSE_LEVEL_CHECK(VB_GPU, LOG_INFO))
                m_openglRender->logDebugMarker(LOC + "RENDER_TO_TEXTURE");
            nexttexture = m_toneMap->Map(inputtextures,
                                         m_displayVideoRect.size());
            trect = QRect(QPoint(0, 0), m_displayVideoRect.size());
        }
        else
        {
            if (VERBOSE_LEVEL_CHECK(VB_GPU, LOG_INFO))
                m_openglRender->logDebugMarker(LOC + "RENDER_TO_TEXTURE");

            // Offscreen Buffer Instantiation and State Mapping
            // If the offscreen Framebuffer Object (FBO) is missing or
            // unallocated, generate a new handle.
            if (!m_frameBuffer)
            {
                if (auto [fbo, tex] = MythVideoTextureOpenGL::CreateVideoFrameBuffer(m_openglRender, m_outputType, m_videoDispDim);
                    (fbo != nullptr) && (tex != nullptr))
                {
                    delete m_frameBuffer;
                    delete m_frameBufferTexture;
                    m_frameBuffer = fbo;
                    m_frameBufferTexture = tex;

                    // Dynamically align the filter state of the
                    // intermediate FBO texture with the current
                    // scaling configuration. Forcing linear filtering
                    // on integer formats causes context validation
                    // failures; matching the filter state ensures
                    // reliable high bit-depth sampling.
                    QOpenGLTexture::Filter fboFilter = m_resizing.testFlag(Sampling) ? QOpenGLTexture::Nearest : QOpenGLTexture::Linear;
                    m_openglRender->SetTextureFilters(m_frameBufferTexture, fboFilter);
                }
            }

            if (!(m_frameBuffer && m_frameBufferTexture))
                return;

            // Geometry Coordinate Generation: Calculate scale
            // coordinates, splitting packed horizontal chroma widths
            // if processing older YUY2 interleaved formats.
            QRect vrect(QPoint(0, 0), m_videoDispDim);
            QRect trect2 = vrect;
            if (FMT_YUY2 == m_outputType)
                trect2.setWidth(m_videoDispDim.width() >> 1);

            // Offscreen Buffer Attachment: Route OpenGL draw commands
            // to our intermediate offscreen FBO target.
            m_openglRender->BindFramebuffer(m_frameBuffer);
            m_openglRender->SetViewPort(vrect);

            std::vector<MythGLTexture*> textures {};
            BindTextures(deinterlacing, inputtextures, textures);

            // Offscreen Draw Invocation: Process the YUV-to-RGB color
            // transformation matrices inside the offscreen target.
            m_openglRender->DrawBitmap(textures, m_frameBuffer, trect2, vrect,
                                       m_shaders[program], 0);
            nexttexture = m_frameBufferTexture;
        }

        // Texture Handle Rotation: Advance input arrays to use the
        // newly computed offscreen image for the final presentation
        // stage, resetting active shader pointers to a standard
        // direct blit.
        inputtextures.clear();
        inputtextures.push_back(nexttexture);
        program = Default;
        deinterlacing = false;
    }

    // High-Definition Scaling Integration
    // If specialized high-fidelity bicubic texture sharpening filters
    // are requested, re-route the pixel sampling program to use the
    // advanced bicubic scaling shaders.
    if (resize.testFlag(Bicubic))
        program = BicubicUpsize;

    // render to default framebuffer/screen
    if (VERBOSE_LEVEL_CHECK(VB_GPU, LOG_INFO))
        m_openglRender->logDebugMarker(LOC + "RENDER_TO_SCREEN");

    // discard stereoscopic fields
    StereoscopicMode stereo = StereoOverride;
    m_lastStereo = Frame ? Frame->m_stereo3D : m_lastStereo;
    // N.B. kStereoscopicModeSideBySideDiscard is a proxy here for
    // discard of all types
    if ((stereo == kStereoscopicModeAuto) &&
        (m_stereoMode == kStereoscopicModeSideBySideDiscard) &&
        (m_lastStereo != AV_STEREO3D_2D))
    {
        if (m_lastStereo == AV_STEREO3D_SIDEBYSIDE)
            stereo = kStereoscopicModeSideBySideDiscard;
        else if (m_lastStereo == AV_STEREO3D_TOPBOTTOM)
            stereo = kStereoscopicModeTopAndBottomDiscard;
    }

    if (kStereoscopicModeSideBySideDiscard == stereo)
        trect = QRect(trect.left() >> 1, trect.top(),
                      trect.width() >> 1, trect.height());
    else if (kStereoscopicModeTopAndBottomDiscard == stereo)
        trect = QRect(trect.left(), trect.top() >> 1,
                      trect.width(), trect.height() >> 1);

    // Primary Presentation Target Reattachment
    // Restore the default window framebuffer and reset viewports to
    // the primary screen dimensions, preparing the pipeline to
    // project the processed video stream to the display.
    m_openglRender->BindFramebuffer(nullptr);
    m_openglRender->SetViewPort(QRect(QPoint(), m_masterViewportSize));

    // Picture-in-Picture (PiP) Window Boundary Drawing
    // If rendering a minor secondary stream layout (such as a PiP
    // layout), draw a bounding border around the video region to
    // separate it visually from the background.
    if (DrawBorder)
    {
        QRect piprect = m_displayVideoRect.adjusted(-10, -10, +10, +10);
        static const QPen kNopen(Qt::NoPen);
        static const QBrush kRedBrush(QBrush(QColor(127, 0, 0, 255)));
        m_openglRender->DrawRect(nullptr, piprect, kRedBrush, kNopen, 255);
    }

    // Final Presentation Texture Binding
    // Map the active texture plane handles into sequential uniform
    // sampler positions before executing the final color space
    // drawing operations.
    std::vector<MythGLTexture*> textures;
    BindTextures(deinterlacing, inputtextures, textures);

    // Metadata Synchronization: Sync spatial alignment information, tracking
    // physical aspect rotation angles dynamically across frame boundaries.
    if (Frame)
        m_lastRotation = Frame->m_rotation;

    // Hardware Tiled Scissor Optimization
    // Apply hardware scissor testing configurations on mobile or
    // tiled GPU architectures (e.g., Apple Silicon or ARM Mali
    // cores).  Restricting draw updates tightly to the video
    // rectangle significantly minimizes unneeded pixel tile
    // processing.
    if (tiled)
    {
        m_openglRender->glEnable(GL_SCISSOR_TEST);
        m_openglRender->glScissor(m_displayVideoRect.left() - 1,
                                  m_displayVideoRect.top() - 1,
                                  m_displayVideoRect.width() + 2,
                                  m_displayVideoRect.height() + 2);
    }

    // Display Scanline Execution
    // Execute the final drawing pass, projecting the completely
    // transformed texture sequence onto the user's primary display
    // surface.
    m_openglRender->DrawBitmap(textures, nullptr, trect, m_displayVideoRect,
                               m_shaders[program], m_lastRotation);

    // Scissor Testing Cleanup
    // Deactivate scissor test operations to prevent regional
    // coordinate clipping leaks from corrupting independent
    // subsequent rendering passes (like the user interface OSD text
    // arrays).
    if (tiled)
        m_openglRender->glDisable(GL_SCISSOR_TEST);

    if (VERBOSE_LEVEL_CHECK(VB_GPU, LOG_INFO))
        m_openglRender->logDebugMarker(LOC + "RENDER_FRAME_END");
}

/// \brief Clear reference frames after a seek as they will contain old images.
void MythOpenGLVideo::ResetTextures()
{
    for (auto & texture : m_inputTextures)
        texture->m_valid = false;
    for (auto & texture : m_prevTextures)
        texture->m_valid = false;
    for (auto & texture : m_nextTextures)
        texture->m_valid = false;
}

void MythOpenGLVideo::BindTextures(bool Deinterlacing,
                                   std::vector<MythVideoTextureOpenGL*>& Current,
                                   std::vector<MythGLTexture*>& Textures)
{
    if (Deinterlacing && !MythVideoFrame::HardwareFormat(m_inputType) &&
        (m_nextTextures.size() == Current.size()) && (m_prevTextures.size() == Current.size()))
    {
        // if we are using reference frames, we want the current frame in the middle
        // but next will be the first valid, followed by current...
        size_t count = Current.size();
        std::vector<MythVideoTextureOpenGL*>& current = Current[0]->m_valid ? Current : m_nextTextures;
        std::vector<MythVideoTextureOpenGL*>& prev    = m_prevTextures[0]->m_valid ? m_prevTextures : current;

        for (uint i = 0; i < count; ++i)
            Textures.push_back(reinterpret_cast<MythGLTexture*>(prev[i]));
        for (uint i = 0; i < count; ++i)
            Textures.push_back(reinterpret_cast<MythGLTexture*>(current[i]));
        for (uint i = 0; i < count; ++i)
            Textures.push_back(reinterpret_cast<MythGLTexture*>(m_nextTextures[i]));
        return;
    }

    std::ranges::transform(Current, std::back_inserter(Textures),
                   [](MythVideoTextureOpenGL* Tex) { return reinterpret_cast<MythGLTexture*>(Tex); });
}

QString MythOpenGLVideo::TypeToProfile(VideoFrameType Type)
{
    if (MythVideoFrame::HardwareFormat(Type))
        return "opengl-hw";

    switch (Type)
    {
        case FMT_YUY2:       return "opengl";
        case FMT_YV12:
        case FMT_YUV420P9:
        case FMT_YUV420P10:
        case FMT_YUV420P12:
        case FMT_YUV420P14:
        case FMT_YUV420P16:  return "opengl-yv12";
        case FMT_NV12:
        case FMT_P010:
        case FMT_P016:       return "opengl-nv12";
        default: break;
    }
    return "opengl";
}

void MythOpenGLVideo::SetupBicubic(VideoResizing& Resize)
{
    if (((m_videoDispDim.width() < m_displayVideoRect.width()) ||
         (m_videoDispDim.height() < m_displayVideoRect.height())))
    {
        if (!m_shaders[BicubicUpsize])
        {
            if (!CreateVideoShader(BicubicUpsize))
            {
                LOG(VB_GENERAL, LOG_ERR, LOC +
                    "Failed to create bicubic shader. Disabling");
                m_bicubicUpsize = false;
            }
            else
            {
                UpdateShaderParameters();
                LOG(VB_PLAYBACK, LOG_INFO, LOC + "Created bicubic sampler");
            }
        }

        if (m_shaders[BicubicUpsize])
            Resize |= Bicubic;
    }
    else
    {
        if (m_shaders[BicubicUpsize] != nullptr)
        {
            LOG(VB_PLAYBACK, LOG_INFO, LOC + "Disabling bicubic sampler");
            delete m_shaders[BicubicUpsize];
            m_shaders[BicubicUpsize] = nullptr;
        }
    }
}

#include "moc_mythopenglvideo.cpp"
