#ifndef MYTHWAYLANDHDR_H
#define MYTHWAYLANDHDR_H

// Qt
#include <QString>

// MythTV
#include "mythhdr.h"

class MythDisplay;
struct wl_display;
struct wl_registry;
struct wl_surface;
struct wp_color_manager_v1;
struct wp_color_management_surface_v1;

class MUI_PUBLIC MythWaylandHDR : public MythHDR
{
  public:
    static MythHDRPtr Create(MythDisplay* MDisplay, const MythHDRDesc& Desc);
    ~MythWaylandHDR() override;

    void SetHDRMetadata(HDRType Type, const MythHDRMetaPtr& Metadata) override;
    void HandleGlobal(wl_registry* Registry, uint32_t Name,
                      const char* Interface, uint32_t Version);
    void HandleFeature(uint32_t Feature);
    void HandleOutputLuminances(uint32_t MinLum, uint32_t MaxLum,
                                uint32_t RefLum);
    void HandleTargetLuminance(uint32_t MinLum, uint32_t MaxLum);
    void HandleOutputTF(uint32_t TF);

  protected:
    MythWaylandHDR(MythDisplay* MDisplay, const MythHDRDesc& Desc);

  private:
    Q_DISABLE_COPY(MythWaylandHDR)

    enum class DisplayBackend : std::uint8_t
    {
        None,
        KScreen,
        Sway,
        Gdctl,
    };

    enum class ToggleResult : std::uint8_t
        {
            Failed,
            Timeout,
            Success,
        };

    void LatchInitialHDR(bool CurrentHDR);
    bool ProbeKScreenCapability(MythDisplay* MDisplay);
    bool ProbeSwayCapability();
    bool ProbeGnomeCapability();
    ToggleResult ToggleDisplayHDR(bool Enable);
    bool EnsureWaylandSurface();
    void QueryWaylandOutputLuminance(MythDisplay* MDisplay,
                                     bool         WaitForHDR = false);
    bool ApplyWaylandSurfaceHDR(HDRType Type, const MythHDRMetaPtr& Metadata);
    bool VerifyDisplayHDRActive();

    DisplayBackend m_backend { DisplayBackend::None };
    QString        m_outputName;
    bool           m_hdrCapable { false };
    bool           m_wasAlreadyHDR { false };
    bool           m_weEnabledHDR { false };
    bool           m_hasMasteringSupport { false };
    bool           m_hasEdidLuminance { false };
    bool           m_hasTargetLuminance { false };
    bool           m_outputIsHDR        { false };

    wl_display*                     m_wlDisplay { nullptr };
    wl_surface*                     m_wlSurface { nullptr };
    wp_color_manager_v1*            m_wpColorManager { nullptr };
    wp_color_management_surface_v1* m_wpSurface { nullptr };
};

#endif
