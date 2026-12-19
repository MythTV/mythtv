#ifndef MYTH_OPENGL_PLACEBO_VIDEO_H_
#define MYTH_OPENGL_PLACEBO_VIDEO_H_

// Qt
#include <QRect>
#include <QObject>

// MythTV
#include "libmythbase/mythconfig.h"
#include "libmythui/opengl/mythrenderopengl.h"
#include "mythvideoout.h"
#include "mythvideogpu.h"
#include "videoouttypes.h"
#include "mythavutil.h"
#include "opengl/mythopenglinterop.h"
#include "opengl/mythvideotextureopengl.h"

// libplacebo
extern "C" {
#include <libplacebo/log.h>
#include <libplacebo/opengl.h>
#include <libplacebo/renderer.h>
}

// Std
#include <vector>

class MythOpenGLPlaceboVideo : public MythVideoGPU
{
    Q_OBJECT

  public:
    MythOpenGLPlaceboVideo(MythRenderOpenGL* Render,
                           MythVideoColourSpace* ColourSpace,
                           MythVideoBounds* Bounds,
                           const MythVideoProfilePtr& VideoProfile,
                           const QString& Profile);
    ~MythOpenGLPlaceboVideo(void) override;

    void    StartFrame       (void) override {}
    void    PrepareFrame     (MythVideoFrame* Frame,
                              FrameScanType Scan = kScan_Progressive) override;
    void    RenderFrame      (MythVideoFrame* Frame, bool TopFieldFirst,
                              FrameScanType Scan,
                              StereoscopicMode StereoOverride,
                              bool DrawBorder = false) override;
    void    EndFrame         (void) override {}
    QString GetProfile       (void) const override;
    void    ResetFrameFormat (void) override;
    void    ResetTextures    (void) override;

    void    GetOSDDebugInfo  (QHash<QString,QString>& Map) const override;

  protected:
    void    ColourSpaceUpdate(bool PrimariesChanged) override;

  private:
    bool    InitPlacebo      (void);
    void    CleanupPlacebo   (void);
    bool    SetupFrameFormat (VideoFrameType InputType,
                              VideoFrameType OutputType,
                              QSize Size, GLenum TextureTarget);
    bool    RenderWithPlacebo(MythVideoFrame* Frame,
                              const std::vector<MythVideoTextureOpenGL*>& Inputs);
    void    PopulatePlSourceColor(const MythVideoFrame* Frame,
                                  VideoFrameType FrameFormat,
                                  pl_frame& Image) const;

    MythRenderOpenGL*                    m_openglRender  { nullptr };
    pl_log                               m_plLog         { nullptr };
    pl_opengl                            m_plOpenGL      { nullptr };
    pl_renderer                          m_plRenderer    { nullptr };
    std::vector<MythVideoTextureOpenGL*> m_inputTextures;
    GLenum                               m_textureTarget { QOpenGLTexture::Target2D };
    int                                  m_extraFeatures { 0 };

    int             m_lastPrimaries      { AVCOL_PRI_BT709 };
    int             m_lastTransfer       { AVCOL_TRC_BT709 };
    int             m_lastChromaLoc      { AVCHROMA_LOC_LEFT };
    bool            m_lastColorShifted   { false };
    MythHDRVideoPtr m_lastHdrMetadata    { nullptr };
    bool            m_lastHdrPassthrough { false };
    float           m_loggedMaxLuma      { -1.0F };
    float           m_loggedMaxCll       { -1.0F };
    float           m_loggedMaxFall      { -1.0F };
    mutable float   m_savedMaxLuma       { 0.0F };
    mutable float   m_savedMinLuma       { 0.0F };
    mutable float   m_savedMaxCll        { 0.0F };
    mutable float   m_savedMaxFall       { 0.0F };

    bool             m_loggedColorInfo    { false };
    QString          m_osdColorDepth;
    QString          m_osdColorMatrix;
    QString          m_osdPrimaries;
    QString          m_osdTransfer;
    QString          m_osdHdrLuma;
    QString          m_osdHdrCll;
    QString          m_osdToneMap;
    QString          m_osdDisplayFmt;
    QString          m_osdDisplayLuma;
};

#endif // MYTH_OPENGL_PLACEBO_VIDEO_H_
