#ifndef MYTHVULKANVIDEO_H
#define MYTHVULKANVIDEO_H

// C++
#include <array>
#include <vector>

// Qt
#include <QHash>

// MythTV
#include "libmythbase/mythconfig.h"
#include "libmythui/vulkan/mythrendervulkan.h"
#include "mythavutil.h"
#include "mythframe.h"
#include "mythhdrtracker.h"
#include "mythvideogpu.h"
#include "videoouttypes.h"

extern "C"
{
#include <libplacebo/log.h>
#include <libplacebo/renderer.h>
#include <libplacebo/vulkan.h>
}

class MythPainterVulkan;
class MythShaderVulkan;
class MythUniformBufferVulkan;

class MythVulkanPlaceboVideo : public MythVideoGPU, public MythVulkanObject
{
    Q_OBJECT

  public:
    MythVulkanPlaceboVideo(MythVulkanObject*          Vulkan,
                           MythVideoColourSpace*      ColourSpace,
                           MythVideoBounds*           Bounds,
                           const MythVideoProfilePtr& VideoProfile,
                           const QString&             Profile);
    ~MythVulkanPlaceboVideo() override;

    void StartFrame() override;
    void PrepareFrame(MythVideoFrame* Frame,
                      FrameScanType   Scan = kScan_Progressive) override;
    void RenderFrame(MythVideoFrame* Frame, bool TopFieldFirst,
                     FrameScanType Scan, StereoscopicMode StereoOverride,
                     bool DrawBorder = false) override;
    void EndFrame() override;
    void ResetFrameFormat() override;
    void ResetTextures() override;

    void GetOSDDebugInfo(QHash<QString, QString>& Map) const override;

  protected:
    void ColourSpaceUpdate(bool PrimariesChanged) override;

  protected slots:
    void DoFreeResources();

  private:
    bool InitPlacebo();
    void CleanupPlacebo();
    bool EnsureVulkanReady();
    bool InitBlitPipeline();
    void CleanupBlitPipeline();
    bool PrepareVAAPIFrame(MythVideoFrame* Frame);
    bool PrepareDRMPrimeFrame(MythVideoFrame* Frame);
    bool PrepareNVDECFrame(MythVideoFrame* Frame);
    void CleanupNVDECInterop(void);
    bool RenderWithPlacebo(MythVideoFrame* Frame);
    void PopulatePlSourceColor(const MythVideoFrame* Frame,
                               VideoFrameType        FrameFormat,
                               pl_frame&             Image) const;

    struct VaapiTexEntry
    {
        std::array<pl_tex, 4> planes { nullptr, nullptr, nullptr, nullptr };
        uint                  count { 0 };
    };

    pl_log                m_plLog { nullptr };
    pl_vulkan             m_plVulkan { nullptr };
    pl_renderer           m_plRenderer { nullptr };
    std::array<pl_tex, 4> m_plPlanes { nullptr, nullptr, nullptr, nullptr };
    QHash<uintptr_t, VaapiTexEntry> m_vaapiCache;
    const void*           m_vaapiFramesCtx { nullptr };
    std::array<pl_tex, 4> m_activePlanes { nullptr, nullptr, nullptr, nullptr };
    pl_vulkan_sem         m_holdSem { VK_NULL_HANDLE, 0 };
    bool                  m_texHeld { false };
    pl_tex                m_plOutputTex { nullptr };

    uint        m_planeCount { 0 };
    QSize       m_outputTexSize { 0, 0 };
    VkImage     m_outputImage { MYTH_NULL_DISPATCH };
    VkImageView m_outputImageView { MYTH_NULL_DISPATCH };

    MythShaderVulkan*        m_blitShader { nullptr };
    VkPipeline               m_blitPipeline { MYTH_NULL_DISPATCH };
    VkSampler                m_blitSampler { MYTH_NULL_DISPATCH };
    VkDescriptorPool         m_projectionPool { MYTH_NULL_DISPATCH };
    VkDescriptorSet          m_projectionDesc { MYTH_NULL_DISPATCH };
    MythUniformBufferVulkan* m_projectionUniform { nullptr };
    VkDescriptorPool         m_texturePool { MYTH_NULL_DISPATCH };
    VkDescriptorSet          m_textureDesc { MYTH_NULL_DISPATCH };
    QSize                    m_lastSwapSize { 0, 0 };

    int             m_lastPrimaries { AVCOL_PRI_BT709 };
    int             m_lastTransfer { AVCOL_TRC_BT709 };
    int             m_lastChromaLoc { AVCHROMA_LOC_LEFT };
    bool            m_lastColorShifted { false };
    MythHDRVideoPtr m_lastHdrMetadata { nullptr };
    bool            m_lastHdrPassthrough { false };
    float           m_loggedMaxLuma { -1.0F };
    float           m_loggedMaxCll { -1.0F };
    float           m_loggedMaxFall { -1.0F };
    mutable float   m_savedMaxLuma { 0.0F };
    mutable float   m_savedMinLuma { 0.0F };
    mutable float   m_savedMaxCll { 0.0F };
    mutable float   m_savedMaxFall { 0.0F };

    void*    m_cudaFuncs { nullptr };
    void*    m_cudaExtMem { nullptr }; // CUexternalMemory
    uint64_t m_cudaExtDevPtr { 0 };    // CUdeviceptr in VRAM
    void*    m_cudaExtCtx { nullptr }; // CUcontext that imported m_cudaExtMem
    void*    m_cudaDevRef { nullptr }; // AVBufferRef* keeping cuda_ctx alive
    pl_buf   m_nvdecStagingBuf { nullptr };

    bool    m_loggedColorInfo { false };
    QString m_osdColorDepth;
    QString m_osdColorMatrix;
    QString m_osdPrimaries;
    QString m_osdTransfer;
    QString m_osdHdrLuma;
    QString m_osdHdrCll;
    QString m_osdToneMap;
    QString m_osdDisplayFmt;
    QString m_osdDisplayLuma;
};

#endif
