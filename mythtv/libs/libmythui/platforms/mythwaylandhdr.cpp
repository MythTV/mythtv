#include "platforms/mythwaylandhdr.h"
#include "libmythbase/mythconfig.h"

// C++
#include <algorithm>
#include <cmath>
#include <cstring>
#include <unistd.h>

// Qt
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QScreen>
#include <QHash>
#include <QSet>
#include <QWindow>
#include <qpa/qplatformnativeinterface.h>
#include <QRegularExpression>

// MythTV
#include "libmythbase/mythlogging.h"
#include "mythdisplay.h"
#include "mythmainwindow.h"

#if CONFIG_VULKAN
#include "vulkan/mythrendervulkan.h"
#include "vulkan/mythwindowvulkan.h"
#endif

#define HAVE_WP_COLOR_MANAGEMENT 1
#include "waylandprotocols/color-management-v1-client-protocol.h"
#include <wayland-client.h>

static QSet<QString>        s_failedHDROutputs;
static QHash<QString, bool> s_initialDisplayHDR;

#define LOC QString("WaylandHDR: ")

static QByteArray StripAnsiCodes(const QByteArray& Input)
{
    QString                         txt = QString::fromUtf8(Input);
    static const QRegularExpression kAnsiRe(QStringLiteral("\x1B\\[[0-9;]*[a-zA-Z]"));
    txt.remove(kAnsiRe);
    return txt.toUtf8();
}

// Newer versions of GNOME's gdctl format properties with a Unicode arrow
// ("color-mode ⇒ bt2100") instead of a colon ("color-mode: bt2100").
static bool IsGnomeActiveBt2100(const QString& Line)
{
    static const QRegularExpression kActiveBtRe(
        QStringLiteral("color-mode\\s*(?::|⇒)\\s*bt2100"),
        QRegularExpression::CaseInsensitiveOption);
    return kActiveBtRe.match(Line).hasMatch();
}

static QProcessEnvironment GetSwayProcessEnv()
{
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    if (!env.contains(QStringLiteral("SWAYSOCK")))
    {
        QString runtimeDir = env.value(QStringLiteral("XDG_RUNTIME_DIR"));
        if (runtimeDir.isEmpty())
            runtimeDir = QStringLiteral("/run/user/%1").arg(::getuid());
        QDir dir(runtimeDir);
        const QStringList socks =
            dir.entryList({ QStringLiteral("sway-ipc.*.sock") }, QDir::System);
        if (!socks.isEmpty())
            env.insert(QStringLiteral("SWAYSOCK"), dir.filePath(socks.first()));
    }
    return env;
}

#if HAVE_WP_COLOR_MANAGEMENT
static const wl_registry_listener s_registryListener = {
    [](void* data, wl_registry* registry, uint32_t name, const char* interface,
       uint32_t version)
    {
        static_cast<MythWaylandHDR*>(data)->HandleGlobal(registry, name,
                                                         interface, version);
    },
    [](void* /*data*/, wl_registry* /*registry*/, uint32_t /*name*/) {},
};

static const wp_color_manager_v1_listener s_colorManagerListener = {
    // supported_intent
    [](void* /*data*/, wp_color_manager_v1* /*mgr*/, uint32_t /*intent*/) {},
    // supported_feature
    [](void* data, wp_color_manager_v1* /*mgr*/, uint32_t feature)
    { static_cast<MythWaylandHDR*>(data)->HandleFeature(feature); },
    // supported_tf_named
    [](void* /*data*/, wp_color_manager_v1* /*mgr*/, uint32_t /*tf*/) {},
    // supported_primaries_named
    [](void* /*data*/, wp_color_manager_v1* /*mgr*/, uint32_t /*primaries*/) {},
    // done
    [](void* /*data*/, wp_color_manager_v1* /*mgr*/) {},
};

struct ImageDescState
{
    bool ready  = false;
    bool failed = false;
};

static const wp_image_description_v1_listener s_descListener = {
    // failed
    [](void* data, wp_image_description_v1* /*desc*/, uint32_t cause,
       const char* msg)
    {
        auto* state   = static_cast<ImageDescState*>(data);
        state->failed = true;
        LOG(VB_GENERAL, LOG_ERR,
            LOC + QString("wp_image_description_v1 failed (cause %1): %2")
            .arg(cause)
            .arg(msg));
    },
    // ready (v1)
    [](void* data, wp_image_description_v1* /*desc*/, uint32_t /*identity*/)
    {
        auto* state  = static_cast<ImageDescState*>(data);
        state->ready = true;
    },
    // ready2 (v2)
    [](void* data, wp_image_description_v1* /*desc*/, uint32_t /*identity_hi*/,
       uint32_t /*identity_lo*/)
    {
        auto* state  = static_cast<ImageDescState*>(data);
        state->ready = true;
    },
};

struct ImageInfoState
{
    MythWaylandHDR* self = nullptr;
    bool            done = false;
};

static const wp_image_description_info_v1_listener s_infoListener = {
    // 1. done (protocol auto-destroys the info proxy when this fires)
    [](void* data, wp_image_description_info_v1* /*info*/)
    { static_cast<ImageInfoState*>(data)->done = true; },
    // 2. icc_file
    [](void* /*data*/, wp_image_description_info_v1* /*info*/, int32_t icc,
       uint32_t /*icc_size*/)
    {
        if (icc >= 0)
            ::close(icc);
    },
    // 3. primaries
    [](void* /*data*/, wp_image_description_info_v1* /*info*/, int32_t /*r_x*/,
       int32_t /*r_y*/, int32_t /*g_x*/, int32_t /*g_y*/, int32_t /*b_x*/,
       int32_t /*b_y*/, int32_t /*w_x*/, int32_t /*w_y*/) {},
    // 4. primaries_named
    [](void* /*data*/, wp_image_description_info_v1* /*info*/,
       uint32_t /*primaries*/) {},
    // 5. tf_power
    [](void* /*data*/, wp_image_description_info_v1* /*info*/,
       uint32_t /*eexp*/) {},
    // 6. tf_named
    [](void* data, wp_image_description_info_v1* /*info*/,
       uint32_t tf)
    {
        static_cast<ImageInfoState*>(data)->self->HandleOutputTF(tf);
    },
    // 7. luminances (min_lum * 10000, max_lum, reference_lum)
    [](void* data, wp_image_description_info_v1* /*info*/, uint32_t min_lum,
       uint32_t max_lum, uint32_t reference_lum)
    {
        static_cast<ImageInfoState*>(data)->self->HandleOutputLuminances(min_lum, max_lum, reference_lum);
    },
    // 8. target_primaries
    [](void* /*data*/, wp_image_description_info_v1* /*info*/, int32_t /*r_x*/,
       int32_t /*r_y*/, int32_t /*g_x*/, int32_t /*g_y*/, int32_t /*b_x*/,
       int32_t /*b_y*/, int32_t /*w_x*/, int32_t /*w_y*/) {},
    // 9. target_luminance (min_lum * 10000, max_lum)
    [](void* data, wp_image_description_info_v1* /*info*/, uint32_t min_lum,
       uint32_t max_lum)
    {
        static_cast<ImageInfoState*>(data)->self->HandleTargetLuminance(min_lum, max_lum);
    },
    // 10. target_max_cll
    [](void* /*data*/, wp_image_description_info_v1* /*info*/,
       uint32_t /*max_cll*/) {},
    // 11. target_max_fall
    [](void* /*data*/, wp_image_description_info_v1* /*info*/,
       uint32_t /*max_fall*/) {},
};

struct OutputChangeState
{
    bool changed = false;
};

static const wp_color_management_output_v1_listener s_outputListener = {
    [](void* data, wp_color_management_output_v1* /*out*/)
    { static_cast<OutputChangeState*>(data)->changed = true; },
};
#endif

#if HAVE_WP_COLOR_MANAGEMENT
static MythHDR::MythHDRDesc ReadDRMConnectorHDR(const QString& OutputName)
{
    QDir        drmDir("/sys/class/drm");
    QStringList filters = { QString("card*-%1").arg(OutputName) };
    // Wayland compositors (e.g. Mutter) report HDMI outputs as "HDMI-1",
    // whereas Linux DRM sysfs exposes them as "card*-HDMI-A-1".
    if (OutputName.startsWith(QLatin1String("HDMI-")) &&
        !OutputName.startsWith(QLatin1String("HDMI-A-")))
    {
        filters << QString("card*-HDMI-A-%1").arg(OutputName.mid(5));
    }
    const QStringList entries =
        drmDir.entryList(filters, QDir::Dirs | QDir::NoDotAndDotDot);

    for (const QString& entry : entries)
    {
        QFile statusFile(drmDir.filePath(entry + "/status"));
        if (statusFile.open(QIODevice::ReadOnly) &&
            !statusFile.readAll().trimmed().startsWith("connected"))
        {
            continue;
        }
        QFile edidFile(drmDir.filePath(entry + "/edid"));
        if (edidFile.open(QIODevice::ReadOnly))
        {
            MythEDID edid(edidFile.readAll());
            if (edid.Valid())
                return edid.GetHDRSupport();
        }
    }
    return { MythHDR::SDR, 0.0, 0.0, 0.0 };
}
#endif

MythHDRPtr MythWaylandHDR::Create(MythDisplay*       MDisplay,
                                  const MythHDRDesc& Desc)
{
    const QString platform = QGuiApplication::platformName();
    if (!platform.contains("wayland", Qt::CaseInsensitive))
    {
        LOG(VB_GENERAL, LOG_INFO,
            LOC + QString("Skipping Wayland HDR (platform is '%1')")
            .arg(platform));
        return nullptr;
    }

    auto hdr =
        std::shared_ptr<MythWaylandHDR>(new MythWaylandHDR(MDisplay, Desc));

    if (hdr->IsControllable())
    {
        LOG(VB_GENERAL, LOG_INFO,
            LOC + "Created controllable Wayland HDR instance");
        return hdr;
    }

    return nullptr;
}

MythWaylandHDR::MythWaylandHDR(MythDisplay* MDisplay, const MythHDRDesc& Desc)
    : MythHDR(Desc)
{
#if HAVE_WP_COLOR_MANAGEMENT
    if (QPlatformNativeInterface* native =
        QGuiApplication::platformNativeInterface())
    {
        m_wlDisplay =
            static_cast<wl_display*>(native->nativeResourceForIntegration("wl_display"));
    }

    if (m_wlDisplay)
    {
        wl_event_queue* queue = wl_display_create_queue(m_wlDisplay);
        auto*           dpyWrap =
            static_cast<wl_display*>(wl_proxy_create_wrapper(m_wlDisplay));
        wl_proxy_set_queue(reinterpret_cast<wl_proxy*>(dpyWrap), queue);

        if (wl_registry* registry = wl_display_get_registry(dpyWrap))
        {
            wl_registry_add_listener(registry, &s_registryListener, this);
            wl_display_roundtrip_queue(m_wlDisplay, queue);
            if (m_wpColorManager)
                wl_display_roundtrip_queue(m_wlDisplay, queue);
            wl_registry_destroy(registry);
        }
        wl_proxy_wrapper_destroy(dpyWrap);

        if (m_wpColorManager)
        {
            wl_proxy_set_queue(reinterpret_cast<wl_proxy*>(m_wpColorManager),
                               nullptr);
        }
        wl_event_queue_destroy(queue);
    }

    if (!m_wpColorManager)
    {
        LOG(VB_GENERAL, LOG_INFO,
            LOC + "Wayland compositor does not advertise wp_color_manager_v1; "
            "using libplacebo tone-mapping");
        return;
    }

    m_hasEdidLuminance = (m_maxLuminance > 0.0);

    if (!ProbeKScreenCapability(MDisplay))
        return;

    if (m_maxLuminance <= 0.0 || m_supportedTypes == SDR)
    {
        auto [types, minL, avgL, maxL] = ReadDRMConnectorHDR(m_outputName);
        if (types != SDR && m_supportedTypes == SDR)
            m_supportedTypes = types;
        if (maxL > 0.0 && m_maxLuminance <= 0.0)
        {
            m_minLuminance     = minL;
            m_maxAvgLuminance  = avgL;
            m_maxLuminance     = maxL;
            m_hasEdidLuminance = true;
        }
    }

    // KScreen and GNOME (gdctl) explicitly advertise HDR/bt2100 capability
    // from the compositor; trust that even if EDID parsing yielded SDR.
    if (m_supportedTypes == SDR &&
        (m_backend == DisplayBackend::KScreen ||
         m_backend == DisplayBackend::Gdctl) &&
        m_hdrCapable)
    {
        m_supportedTypes = HDRTypes(HDR10) | HLG;
    }

    // If neither MythDisplay's EDID nor DRM sysfs EDID reports HDR support
    // (e.g. TV has 'HDMI UHD Color' disabled), the display is SDR-only!
    if (m_supportedTypes == SDR &&
        m_backend != DisplayBackend::KScreen &&
        m_backend != DisplayBackend::Gdctl)
    {
        LOG(VB_GENERAL, LOG_INFO, LOC +
            QString("EDID on '%1' reports no HDR support "
                    "(check TV HDMI UHD Color); "
                    "using libplacebo tone-mapping")
            .arg(m_outputName));
        m_hdrCapable = false;
        return;
    }

    m_controllable = true;
    if (m_wasAlreadyHDR)
        QueryWaylandOutputLuminance(MDisplay, false);
#else
    (void)MDisplay;
#endif
}

MythWaylandHDR::~MythWaylandHDR()
{
    if (m_currentType != SDR)
        MythWaylandHDR::SetHDRMetadata(SDR, nullptr);

#if HAVE_WP_COLOR_MANAGEMENT
    if (m_wpSurface)
        wp_color_management_surface_v1_destroy(m_wpSurface);
    if (m_wpColorManager)
        wp_color_manager_v1_destroy(m_wpColorManager);
#endif
}

void MythWaylandHDR::HandleGlobal(wl_registry* Registry, uint32_t Name,
                                  const char* Interface, uint32_t Version)
{
#if HAVE_WP_COLOR_MANAGEMENT
    if (strcmp(Interface, wp_color_manager_v1_interface.name) == 0 &&
        !m_wpColorManager)
    {
        m_wpColorManager =
            static_cast<wp_color_manager_v1*>(wl_registry_bind(Registry,
                                                               Name,
                                                               &wp_color_manager_v1_interface,
                                                               std::min(Version, 1U)));
        if (m_wpColorManager)
        {
            wp_color_manager_v1_add_listener(m_wpColorManager,
                                             &s_colorManagerListener, this);
        }
    }
#else
    (void)Registry;
    (void)Name;
    (void)Interface;
    (void)Version;
#endif
}

void MythWaylandHDR::HandleFeature(uint32_t Feature)
{
#if HAVE_WP_COLOR_MANAGEMENT
    if (Feature == WP_COLOR_MANAGER_V1_FEATURE_SET_MASTERING_DISPLAY_PRIMARIES)
        m_hasMasteringSupport = true;
#else
    (void)Feature;
#endif
}

void MythWaylandHDR::LatchInitialHDR(bool CurrentHDR)
{
    auto it = s_initialDisplayHDR.constFind(m_outputName);
    if (it == s_initialDisplayHDR.constEnd())
    {
        s_initialDisplayHDR.insert(m_outputName, CurrentHDR);
        m_wasAlreadyHDR = CurrentHDR;
        LOG(VB_GENERAL, LOG_INFO,
            LOC + QString("Startup HDR state for '%1': %2")
            .arg(m_outputName,
                 CurrentHDR ? "ON (will preserve)" : "OFF (will restore SDR)"));
    }
    else
    {
        m_wasAlreadyHDR = it.value();
    }
}

bool MythWaylandHDR::ProbeKScreenCapability(MythDisplay* MDisplay)
{
    QScreen* screen = MDisplay ? MDisplay->GetCurrentScreen()
                      : QGuiApplication::primaryScreen();
    if (!screen)
        return false;

    m_outputName = screen->name();
    if (m_outputName.isEmpty())
        return false;

    if (s_failedHDROutputs.contains(m_outputName))
    {
        LOG(VB_GENERAL, LOG_INFO,
            LOC + QString("Output '%1' previously failed HDR activation; "
                          "keeping SDR tone-mapping")
            .arg(m_outputName));
        return false;
    }

    // 1. Use JSON output to reliably check KScreen HDR capability and state
    QProcess proc;
    proc.start("kscreen-doctor", { "-j" });
    if (!proc.waitForFinished(1500) || proc.exitCode() != 0)
    {
        if (ProbeSwayCapability() || ProbeGnomeCapability())
            return true;

        LOG(VB_GENERAL, LOG_INFO,
            LOC + "No Wayland HDR display switcher "
            "(kscreen-doctor/swaymsg/gdctl) available; "
            "using libplacebo tone-mapping");
        return false;
    }

    const QJsonDocument doc =
        QJsonDocument::fromJson(StripAnsiCodes(proc.readAllStandardOutput()));

    if (!doc.isObject())
        return false;

    bool             foundOutput = false;
    const QJsonArray outputs     = doc.object().value("outputs").toArray();
    for (const auto& val : outputs)
    {
        const QJsonObject out = val.toObject();
        if (out.value("name").toString() == m_outputName)
        {
            if (!out.contains("hdr"))
            {
                LOG(VB_GENERAL, LOG_INFO,
                    LOC + QString("Output '%1' is SDR-only; using libplacebo "
                                  "tone-mapping")
                    .arg(m_outputName));
                return false;
            }

            m_backend    = DisplayBackend::KScreen;
            m_hdrCapable = true;
            LatchInitialHDR(out.value("hdr").toBool());
            if (!m_hasEdidLuminance &&
                out.value("maxBrightness").toDouble() > 250.0)
                m_maxLuminance = out.value("maxBrightness").toDouble();
            if (out.value("sdrBrightness").toDouble() >= 50.0)
                m_sdrLuminance = out.value("sdrBrightness").toDouble();

            foundOutput = true;
            break;
        }
    }

    if (!foundOutput)
        return false;

    LOG(VB_GENERAL, LOG_INFO,
        LOC + QString("Display '%1' HDR luminance: %2 nits (passthrough mode)")
        .arg(m_outputName)
        .arg(m_maxLuminance));
    return true;
}

bool MythWaylandHDR::ProbeSwayCapability()
{
    QProcess proc;

    proc.setProcessEnvironment(GetSwayProcessEnv());
    proc.start("swaymsg", { "-t", "get_outputs", "-r" });
    if (!proc.waitForFinished(1500) || proc.exitCode() != 0)
        return false;

    const QJsonDocument doc =
        QJsonDocument::fromJson(proc.readAllStandardOutput());
    if (doc.isArray())
    {
        const QJsonArray outputs = doc.array();
        for (const auto& val : outputs)
        {
            const QJsonObject out = val.toObject();
            if (out.value("name").toString() == m_outputName)
            {
                if (!out.contains("hdr"))
                {
                    LOG(VB_GENERAL, LOG_INFO,
                        LOC + QString("Sway output '%1' does not report HDR "
                                      "support; using libplacebo tone-mapping")
                        .arg(m_outputName));
                    return false;
                }
                m_backend    = DisplayBackend::Sway;
                m_hdrCapable = true;
                LatchInitialHDR(out.value("hdr").toBool());

                LOG(VB_GENERAL, LOG_WARNING,
                    LOC + QString("Experimental Sway HDR mode switching "
                                  "detected on %1 (untested)")
                    .arg(m_outputName));
                return true;
            }
        }
    }

    return false;
}

bool MythWaylandHDR::ProbeGnomeCapability()
{
    QProcess proc;
    proc.start(QStringLiteral("gdctl"),
               { QStringLiteral("show"), QStringLiteral("-v") });
    if (!proc.waitForFinished(1500) || proc.exitCode() != 0)
        return false;

    const QString out =
        QString::fromUtf8(StripAnsiCodes(proc.readAllStandardOutput()));
    bool inMon      = false;
    bool supportsBt = false;
    bool activeBt   = false;

    const auto &lines = out.split(QLatin1Char('\n'));
    for (const QString& line : lines)
    {
        if (line.contains(QLatin1String("Monitor ")) &&
            !line.contains(QLatin1String("Monitors:")))
        {
            inMon = line.contains(m_outputName);
        }
        if (inMon)
        {
            if (line.contains(QLatin1String("bt2100"), Qt::CaseInsensitive))
                supportsBt = true;
            if (IsGnomeActiveBt2100(line))
                activeBt = true;
        }
    }

    if (supportsBt)
    {
        m_backend    = DisplayBackend::Gdctl;
        m_hdrCapable = true;
        LatchInitialHDR(activeBt);

        LOG(VB_GENERAL, LOG_WARNING,
            LOC + QString("Experimental GNOME (gdctl) HDR mode switching "
                          "detected on %1")
            .arg(m_outputName));
        return true;
    }

    LOG(VB_GENERAL, LOG_INFO,
        LOC + QString("GNOME output '%1' does not report bt2100 HDR support; "
                      "using libplacebo tone-mapping")
        .arg(m_outputName));
    return false;
}

bool MythWaylandHDR::EnsureWaylandSurface()
{
#if HAVE_WP_COLOR_MANAGEMENT
    if (!HasMythMainWindow())
        return false;

    QPlatformNativeInterface* native =
        QGuiApplication::platformNativeInterface();
    if (!native)
        return false;

    if (!m_wlDisplay)
    {
        m_wlDisplay =
            static_cast<wl_display*>(native->nativeResourceForIntegration("wl_display"));
        if (!m_wlDisplay)
            return false;

        wl_event_queue* queue = wl_display_create_queue(m_wlDisplay);
        auto*           dpyWrap =
            static_cast<wl_display*>(wl_proxy_create_wrapper(m_wlDisplay));
        wl_proxy_set_queue(reinterpret_cast<wl_proxy*>(dpyWrap), queue);

        wl_registry* registry = wl_display_get_registry(dpyWrap);
        if (registry)
        {
            wl_registry_add_listener(registry, &s_registryListener, this);
            wl_display_roundtrip_queue(m_wlDisplay, queue);
            if (m_wpColorManager)
                wl_display_roundtrip_queue(m_wlDisplay, queue);
            wl_registry_destroy(registry);
        }
        wl_proxy_wrapper_destroy(dpyWrap);

        if (m_wpColorManager)
        {
            wl_proxy_set_queue(reinterpret_cast<wl_proxy*>(m_wpColorManager),
                               nullptr);
        }
        wl_event_queue_destroy(queue);
    }

    if (!m_wpColorManager)
        return false;

    QWindow* win = nullptr;
#if CONFIG_VULKAN
    if (auto* vkRender = MythRenderVulkan::GetVulkanRender())
        win = vkRender->GetVulkanWindow();
#endif
    if (!win)
    {
        if (MythMainWindow* mainWin = GetMythMainWindow())
        {
            if (QWidget* paintWin = mainWin->GetPaintWindow())
                win = paintWin->windowHandle();
            if (!win)
                win = mainWin->windowHandle();
        }
    }
    if (!win)
        return false;

    auto* curSurface =
        static_cast<wl_surface*>(native->nativeResourceForWindow("surface",
                                                                 win));
    if (!curSurface)
        return false;

    if (m_wpSurface && m_wlSurface == curSurface)
        return true;

    if (m_wpSurface)
        wp_color_management_surface_v1_destroy(m_wpSurface);

    m_wlSurface = curSurface;
    m_wpSurface =
        wp_color_manager_v1_get_surface(m_wpColorManager, m_wlSurface);
    return (m_wpSurface != nullptr);
#else
    return false;
#endif
}

bool MythWaylandHDR::VerifyDisplayHDRActive()
{
    if (m_backend == DisplayBackend::Sway)
    {
        QProcess checkProc;
        checkProc.setProcessEnvironment(GetSwayProcessEnv());
        checkProc.start(QStringLiteral("swaymsg"),
                        { QStringLiteral("-t"), QStringLiteral("get_outputs"),
                          QStringLiteral("-r"), });
        if (!checkProc.waitForFinished(1500) || checkProc.exitCode() != 0)
            return false;

        const QJsonDocument doc =
            QJsonDocument::fromJson(checkProc.readAllStandardOutput());
        if (!doc.isArray())
            return false;

        const auto &docArray = doc.array();
        for (const auto& val : docArray)
        {
            const QJsonObject out = val.toObject();
            if (out.value(QStringLiteral("name")).toString() == m_outputName)
            {
                const bool active = out.value(QStringLiteral("hdr")).toBool();
                if (!active)
                {
                    LOG(VB_GENERAL, LOG_WARNING,
                        LOC + QString("Sway accepted command, but '%1' stayed "
                                      "in SDR (HDMI bandwidth or EDID limit)")
                        .arg(m_outputName));
                }
                return active;
            }
        }
        return false;
    }

    if (m_backend == DisplayBackend::KScreen)
    {
        QProcess checkProc;
        checkProc.start(QStringLiteral("kscreen-doctor"),
                        { QStringLiteral("-j") });
        if (!checkProc.waitForFinished(1500) || checkProc.exitCode() != 0)
            return false;

        const QJsonDocument doc =
            QJsonDocument::fromJson(StripAnsiCodes(checkProc.readAllStandardOutput()));

        const auto &outputs = doc.object().value(QStringLiteral("outputs")).toArray();
        for (const auto& val : outputs)
        {
            const QJsonObject out = val.toObject();
            if (out.value(QStringLiteral("name")).toString() == m_outputName)
                return out.value(QStringLiteral("hdr")).toBool();
        }
        return false;
    }

    if (m_backend == DisplayBackend::Gdctl)
    {
        // '-v' is required for gdctl to emit the Properties block
        // containing color-mode.
        QProcess checkProc;
        checkProc.start(QStringLiteral("gdctl"),
                        { QStringLiteral("show"), QStringLiteral("-v") });
        if (!checkProc.waitForFinished(1500) || checkProc.exitCode() != 0)
            return false;

        const QString out =
            QString::fromUtf8(StripAnsiCodes(checkProc.readAllStandardOutput()));
        bool inMon = false;
        const auto &lines = out.split(QLatin1Char('\n'));
        for (const QString& line : lines)
        {
            if (line.contains(QLatin1String("Monitor ")) &&
                !line.contains(QLatin1String("Monitors:")))
            {
                inMon = line.contains(m_outputName);
            }
            if (inMon && IsGnomeActiveBt2100(line))
                return true;
        }
        LOG(VB_GENERAL, LOG_WARNING, LOC +
            QString("gdctl command ran, but '%1' is not in bt2100 HDR mode")
            .arg(m_outputName));
        return false;
    }

    return false;
}

MythWaylandHDR::ToggleResult MythWaylandHDR::ToggleDisplayHDR(bool Enable)
{
    if (!m_hdrCapable || m_outputName.isEmpty() ||
        m_backend == DisplayBackend::None)
        return ToggleResult::Failed;

    if (m_wasAlreadyHDR)
        return ToggleResult::Success;

    if (Enable == m_weEnabledHDR)
        return ToggleResult::Success;

    QProcess proc;
    if (m_backend == DisplayBackend::KScreen)
    {
        const QString state = Enable ? "enable" : "disable";
        QStringList   args  = {
            QString("output.%1.hdr.%2").arg(m_outputName, state),
            QString("output.%1.wcg.%2").arg(m_outputName, state),
        };

        if (!Enable)
        {
            args << QString("output.%1.maxBrightnessOverride.disable")
                .arg(m_outputName);
        }

        LOG(VB_GENERAL, LOG_INFO,
            LOC +
            QString("Toggling KWin HDR %1 on %2").arg(state, m_outputName));
        proc.start("kscreen-doctor", args);
    }
    else if (m_backend == DisplayBackend::Sway)
    {
        const QString state    = Enable
                                 ? QStringLiteral("on")
                                 : QStringLiteral("off");
        const QString bitDepth = Enable
                                 ? QStringLiteral("10")
                                 : QStringLiteral("8");
        LOG(VB_GENERAL, LOG_WARNING,
            LOC + QString("Experimental: Toggling Sway HDR %1 (%2-bit) on %3")
            .arg(state, bitDepth, m_outputName));

        proc.setProcessEnvironment(GetSwayProcessEnv());
        proc.start(QStringLiteral("swaymsg"),
                   { QStringLiteral("output"), m_outputName,
                     QStringLiteral("render_bit_depth"), bitDepth,
                     QStringLiteral("hdr"), state, });
    }
    else if (m_backend == DisplayBackend::Gdctl)
    {
        // Preserve current refresh rate / resolution when toggling GNOME HDR
        QString  activeMode;
        QProcess showProc;
        showProc.start(QStringLiteral("gdctl"),
                       { QStringLiteral("show"), QStringLiteral("-m") });
        if (showProc.waitForFinished(2000) && showProc.exitCode() == 0)
        {
            const QString out =
                QString::fromUtf8(StripAnsiCodes(showProc.readAllStandardOutput()));
            static const QRegularExpression kCurModeRe(QStringLiteral("(\\d+x\\d+[@+]\\d+(?:\\.\\d+)?\\S*).*\\*"));
            bool inMon = false;
            const auto &lines = out.split(QLatin1Char('\n'));
            for (const QString& line : lines)
            {
                if (line.contains(QLatin1String("Monitor ")) &&
                    !line.contains(QLatin1String("Monitors:")))
                {
                    inMon = line.contains(m_outputName);
                }
                if (inMon)
                {
                    const QRegularExpressionMatch m = kCurModeRe.match(line);
                    if (m.hasMatch())
                    {
                        activeMode = m.captured(1);
                        break;
                    }
                }
            }
        }
        else
        {
            return ToggleResult::Failed;
        }

        const QString mode =
            Enable ? QStringLiteral("bt2100") : QStringLiteral("default");
        QStringList args = { QStringLiteral("set"),
            QStringLiteral("--logical-monitor"),
            QStringLiteral("--primary"),
            QStringLiteral("--monitor"), m_outputName, };
        if (!activeMode.isEmpty())
            args << QStringLiteral("--mode") << activeMode;
        args << QStringLiteral("--color-mode") << mode;

        proc.start(QStringLiteral("gdctl"), args);
    }

    if (!proc.waitForFinished(8000))
    {
        LOG(VB_GENERAL, LOG_ERR,
            LOC + QString("Display switcher timed out toggling HDR (%1)")
            .arg(proc.errorString()));
        proc.kill();
        proc.waitForFinished(500);

        if (Enable && VerifyDisplayHDRActive())
        {
            LOG(VB_GENERAL, LOG_WARNING, LOC +
                QString("Display '%1' entered HDR despite switcher timeout")
                .arg(m_outputName));
            m_weEnabledHDR = true;
            return ToggleResult::Success;
        }
        return ToggleResult::Timeout;
    }
    if (proc.exitCode() != 0)
    {
        const QString errOut = QString::fromUtf8(
            proc.readAllStandardError() +
            proc.readAllStandardOutput()).trimmed();

        LOG(VB_GENERAL, LOG_ERR,
            LOC + QString("Display switcher failed to toggle HDR (exit %1): %2")
            .arg(proc.exitCode()).arg(errOut));

        if (Enable && VerifyDisplayHDRActive())
        {
            LOG(VB_GENERAL, LOG_WARNING, LOC +
                QString("Display '%1' entered HDR despite switcher exit %2")
                .arg(m_outputName).arg(proc.exitCode()));
            m_weEnabledHDR = true;
            return ToggleResult::Success;
        }
        return ToggleResult::Failed;
    }

    if (Enable)
    {
        bool active = false;
        for (int attempt = 0; attempt < 5; ++attempt)
        {
            if (VerifyDisplayHDRActive())
            {
                active = true;
                break;
            }
            usleep(100000);
        }

        if (!active)
        {
            // Clean up any partial state (e.g., Sway render_bit_depth 10)
            if (m_backend == DisplayBackend::Sway)
            {
                QProcess revertProc;
                revertProc.setProcessEnvironment(GetSwayProcessEnv());
                revertProc.start(QStringLiteral("swaymsg"),
                                 { QStringLiteral("output"), m_outputName,
                                   QStringLiteral("render_bit_depth"),
                                   QStringLiteral("8"),
                                   QStringLiteral("hdr"),
                                   QStringLiteral("off"), });
                revertProc.waitForFinished(1500);
            }
            m_weEnabledHDR = false;
            return ToggleResult::Failed;
        }
    }

    m_weEnabledHDR = Enable;
    return ToggleResult::Success;
}

void MythWaylandHDR::SetHDRMetadata(HDRType Type,
                                    const MythHDRMetaPtr& Metadata)
{
    if (!m_controllable)
        return;

    if (Type == SDR)
    {
        if (m_currentType != SDR)
        {
            ApplyWaylandSurfaceHDR(SDR, nullptr);
            ToggleDisplayHDR(false);
            m_currentType = SDR;
        }
        return;
    }

    MythDisplay* disp =
        HasMythMainWindow() ? GetMythMainWindow()->GetDisplay() : nullptr;

    // Probe display switcher once when transitioning from SDR to HDR playback.
    // If no switcher is available or the display cannot switch to HDR,
    // keep m_currentType = SDR so libplacebo handles HDR -> SDR tone-mapping.
    if (m_currentType == SDR && !m_weEnabledHDR && !m_hdrCapable &&
        !ProbeKScreenCapability(disp))
    {
        m_controllable   = false;
        m_supportedTypes = SDR;
        m_currentType    = SDR;
        return;
    }

    const ToggleResult res = ToggleDisplayHDR(true);
    if (res != ToggleResult::Success)
    {
        if (res == ToggleResult::Failed)
        {
            LOG(VB_GENERAL, LOG_INFO,
                LOC + QString("Disabling HDR passthrough on '%1'; "
                              "falling back to libplacebo tone-mapping")
                .arg(m_outputName));
            s_failedHDROutputs.insert(m_outputName);
            m_hdrCapable     = false;
            m_controllable   = false;
            m_supportedTypes = SDR;
        }
        else
        {
            LOG(VB_GENERAL, LOG_WARNING,
                LOC + QString("HDR toggle timed out on '%1'; "
                              "using libplacebo tone-mapping for this playback")
                .arg(m_outputName));
        }
        m_currentType = SDR;
        return;
    }

    if (m_currentType == SDR)
    {
        // Query live output TF and target_luminance right after enabling HDR
        QueryWaylandOutputLuminance(disp, true);

        if (!m_outputIsHDR)
        {
            LOG(VB_GENERAL, LOG_WARNING,
                LOC + QString("Wayland output '%1' did not enter an HDR "
                              "transfer state; falling back to SDR "
                              "tone-mapping")
                .arg(m_outputName));
            ToggleDisplayHDR(false);
            s_failedHDROutputs.insert(m_outputName);
            m_hdrCapable     = false;
            m_controllable   = false;
            m_supportedTypes = SDR;
            m_currentType    = SDR;
            return;
        }

        if (m_backend == DisplayBackend::KScreen && !m_wasAlreadyHDR)
        {
            QProcess proc;
            proc.start("kscreen-doctor",
                       { QString("output.%1.maxBrightnessOverride.10000")
                         .arg(m_outputName), });
            proc.waitForFinished(1500);
        }
    }

    if (ApplyWaylandSurfaceHDR(Type, Metadata))
    {
        m_currentType = Type;
        LOG(VB_GENERAL, LOG_INFO, LOC + "Activated Wayland HDR passthrough");
    }
    else
    {
        ToggleDisplayHDR(false);
        s_failedHDROutputs.insert(m_outputName);
        m_hdrCapable     = false;
        m_controllable   = false;
        m_supportedTypes = SDR;
        m_currentType    = SDR;
    }
}

void MythWaylandHDR::HandleOutputTF(uint32_t TF)
{
#if HAVE_WP_COLOR_MANAGEMENT
    LOG(VB_PLAYBACK, LOG_DEBUG,
        LOC + QString("Wayland output '%1' reported transfer function: %2")
        .arg(m_outputName).arg(TF));
    if (TF == WP_COLOR_MANAGER_V1_TRANSFER_FUNCTION_ST2084_PQ ||
        TF == WP_COLOR_MANAGER_V1_TRANSFER_FUNCTION_HLG)
    {
        m_outputIsHDR = true;
    }
#else
    (void)TF;
#endif
}

void MythWaylandHDR::HandleOutputLuminances(uint32_t MinLum, uint32_t MaxLum,
                                            uint32_t RefLum)
{
    (void)MinLum;
    if (RefLum >= 50 && RefLum <= 1000)
        m_sdrLuminance = static_cast<double>(RefLum);

    if (!m_hasEdidLuminance && !m_hasTargetLuminance && MaxLum > 250 &&
        MaxLum < 10000)
    {
        m_maxLuminance = static_cast<double>(MaxLum);
        LOG(VB_GENERAL, LOG_INFO,
            LOC + QString("Detected display HDR luminance via Wayland "
                          "primary luminances: %1 nits")
            .arg(m_maxLuminance));
    }
}

void MythWaylandHDR::HandleTargetLuminance(uint32_t MinLum, uint32_t MaxLum)
{
    LOG(VB_PLAYBACK, LOG_DEBUG, LOC +
        QString("Wayland TargetLuminance: min:%1 max:%2")
        .arg(MinLum).arg(MaxLum));

    if (MinLum > 0 && !m_hasEdidLuminance)
        m_minLuminance = static_cast<double>(MinLum) * 0.0001;

    // Ignore 10000-nit generic PQ container ceilings (and KWin 10000 override)
    if (MaxLum > 250 && MaxLum < 10000)
    {
        m_hasTargetLuminance = true;
        m_outputIsHDR        = true;
        m_maxLuminance       = static_cast<double>(MaxLum);
        LOG(VB_GENERAL, LOG_INFO,
            LOC + QString("Detected display HDR luminance via Wayland "
                          "protocol: %1 nits")
            .arg(m_maxLuminance));
    }
}

void MythWaylandHDR::QueryWaylandOutputLuminance(MythDisplay* MDisplay,
                                                 bool         WaitForHDR)
{
#if HAVE_WP_COLOR_MANAGEMENT
    if (!m_wlDisplay || !m_wpColorManager)
        return;

    QPlatformNativeInterface* native =
        QGuiApplication::platformNativeInterface();
    QScreen* screen = MDisplay ? MDisplay->GetCurrentScreen()
                      : QGuiApplication::primaryScreen();
    if (!native || !screen)
        return;

    auto* wlOutput =
        static_cast<wl_output*>(native->nativeResourceForScreen("output",
                                                                screen));
    if (!wlOutput)
        return;

    wl_event_queue* queue = wl_display_create_queue(m_wlDisplay);
    if (!queue)
        return;

    auto* mgrWrap = static_cast<wp_color_manager_v1*>(wl_proxy_create_wrapper(m_wpColorManager));
    wl_proxy_set_queue(reinterpret_cast<wl_proxy*>(mgrWrap), queue);

    wp_color_management_output_v1* cmOut =
        wp_color_manager_v1_get_output(mgrWrap, wlOutput);
    wl_proxy_wrapper_destroy(mgrWrap);

    if (cmOut)
    {
        OutputChangeState outState;
        wp_color_management_output_v1_add_listener(cmOut, &s_outputListener,
                                                   &outState);

        auto queryOnce = [&]
        {
            m_hasTargetLuminance = false;
            m_outputIsHDR        = false;
            if (wp_image_description_v1* desc =
                wp_color_management_output_v1_get_image_description(cmOut))
            {
                ImageDescState descState;
                wp_image_description_v1_add_listener(desc, &s_descListener,
                                                     &descState);
                wl_display_roundtrip_queue(m_wlDisplay, queue);

                if (descState.ready && !descState.failed)
                {
                    if (wp_image_description_info_v1* info =
                        wp_image_description_v1_get_information(desc))
                    {
                        ImageInfoState infoState { this, false };
                        wp_image_description_info_v1_add_listener(info,
                                                                &s_infoListener,
                                                                &infoState);
                        wl_display_roundtrip_queue(m_wlDisplay, queue);
                        // Per wp_image_description_info_v1, the
                        // 'done' event automatically destroys the
                        // info object; only destroy it manually if
                        // 'done' never fired.
                        if (!infoState.done)
                            wp_image_description_info_v1_destroy(info);
                    }
                }
                wp_image_description_v1_destroy(desc);
            }
        };

        wl_display_roundtrip_queue(m_wlDisplay, queue);
        queryOnce();

        // Wait up to 1500ms for the compositor's asynchronous KMS commit to
        // switch the output into an HDR transfer function or target luminance.
        if (WaitForHDR && !m_outputIsHDR && !m_hasTargetLuminance)
        {
            for (int i = 0;
                 i < 30 && !m_outputIsHDR && !m_hasTargetLuminance; ++i)
            {
                usleep(50000);
                wl_display_roundtrip_queue(m_wlDisplay, queue);
                outState.changed = false;
                queryOnce();
            }
        }
        wp_color_management_output_v1_destroy(cmOut);
    }

    wl_event_queue_destroy(queue);
#else
    (void)MDisplay;
    (void)WaitForHDR;
#endif
}

bool MythWaylandHDR::ApplyWaylandSurfaceHDR(HDRType Type,
                                            const MythHDRMetaPtr& Metadata)
{
#if HAVE_WP_COLOR_MANAGEMENT
    if (!EnsureWaylandSurface())
        return false;

    if (Type == SDR)
    {
        if (m_wpSurface)
        {
            wp_color_management_surface_v1_unset_image_description(m_wpSurface);
            wp_color_management_surface_v1_destroy(m_wpSurface);
            m_wpSurface = nullptr;
            m_wlSurface = nullptr;
            wl_display_flush(m_wlDisplay);
        }
        return true;
    }

    wl_event_queue* queue = wl_display_create_queue(m_wlDisplay);
    if (!queue)
        return false;

    auto* mgrWrap = static_cast<wp_color_manager_v1*>(wl_proxy_create_wrapper(m_wpColorManager));
    wl_proxy_set_queue(reinterpret_cast<wl_proxy*>(mgrWrap), queue);

    wp_image_description_creator_params_v1* params =
        wp_color_manager_v1_create_parametric_creator(mgrWrap);
    wl_proxy_wrapper_destroy(mgrWrap);

    if (!params)
    {
        wl_event_queue_destroy(queue);
        return false;
    }

    wp_image_description_creator_params_v1_set_primaries_named(params,
                                                               WP_COLOR_MANAGER_V1_PRIMARIES_BT2020);

    uint32_t tf = (Type == HLG)
                  ? WP_COLOR_MANAGER_V1_TRANSFER_FUNCTION_HLG
                  : WP_COLOR_MANAGER_V1_TRANSFER_FUNCTION_ST2084_PQ;
    wp_image_description_creator_params_v1_set_tf_named(params, tf);

    // Populate static HDR10 metadata (Mastering Display & MaxCLL/MaxFALL)
    if (Type == HDR10 && Metadata && m_hasMasteringSupport)
    {
        // 1. Mastering Display Primaries & White Point
        // CTA-861-G uses 0.00002 increments (50,000 = 1.0).
        // Wayland uses 0.000001 increments (1,000,000 = 1.0) -> multiply by 20.
        const auto& p  = Metadata->m_displayPrimaries;
        const auto& wp = Metadata->m_whitePoint;
        if (p.at(0).at(0) > 0 && p.at(1).at(0) > 0 && p.at(2).at(0) > 0 &&
            wp.at(0) > 0)
        {
            int rIdx = 0;
            int gIdx = 0;
            int bIdx = 0;
            for (int i = 1; i < 3; ++i)
            {
                if (p.at(i).at(0) > p.at(rIdx).at(0))
                    rIdx = i;
                if (p.at(i).at(1) > p.at(gIdx).at(1))
                    gIdx = i;
            }
            for (int i = 0; i < 3; ++i)
            {
                if (i != rIdx && i != gIdx)
                    bIdx = i;
            }

            wp_image_description_creator_params_v1_set_mastering_display_primaries(params, static_cast<int32_t>(p.at(rIdx).at(0)) * 20, static_cast<int32_t>(p.at(rIdx).at(1)) * 20, static_cast<int32_t>(p.at(gIdx).at(0)) * 20, static_cast<int32_t>(p.at(gIdx).at(1)) * 20, static_cast<int32_t>(p.at(bIdx).at(0)) * 20, static_cast<int32_t>(p.at(bIdx).at(1)) * 20, static_cast<int32_t>(wp.at(0)) * 20, static_cast<int32_t>(wp.at(1)) * 20);
        }

        // 2. Mastering Luminance Range (min_lum in 0.0001 cd/m2, max_lum in 1
        // cd/m2)
        uint32_t minLum =
            Metadata->m_minMasteringLuminance; // already 0.0001 cd/m2 units
        uint32_t maxLum =
            Metadata->m_maxMasteringLuminance; // already 1 cd/m2 units
        if (maxLum < 100 || maxLum > 10000)
            maxLum = 1000;
        if (minLum >= maxLum * 10000U)
            minLum = 50; // 0.0050 cd/m2 fallback

        wp_image_description_creator_params_v1_set_mastering_luminance(params,
                                                                       minLum,
                                                                       maxLum);

        // 3. MaxCLL and MaxFALL
        // Protocol v1 requires: (minLum / 10000) < maxFALL <= maxCLL <= maxLum
        const uint32_t minLumNits = (minLum / 10000U) + 1U;
        uint32_t       maxCll     = Metadata->m_maxContentLightLevel;
        uint32_t       maxFall    = Metadata->m_maxFrameAverageLightLevel;

        if (maxCll >= minLumNits)
        {
            maxCll = std::min(maxCll, maxLum);
            wp_image_description_creator_params_v1_set_max_cll(params, maxCll);
        }
        if (maxFall >= minLumNits)
        {
            maxFall =
                std::min(maxFall, (maxCll >= minLumNits) ? maxCll : maxLum);
            wp_image_description_creator_params_v1_set_max_fall(params,
                                                                maxFall);
        }
    }

    wp_image_description_v1* desc =
        wp_image_description_creator_params_v1_create(params);
    if (!desc)
    {
        wl_event_queue_destroy(queue);
        return false;
    }

    ImageDescState state;
    wp_image_description_v1_add_listener(desc, &s_descListener, &state);
    wl_display_roundtrip_queue(m_wlDisplay, queue);

    bool ok = false;
    if (state.ready && !state.failed)
    {
        wp_color_management_surface_v1_set_image_description(m_wpSurface,
                                                             desc,
                                                             WP_COLOR_MANAGER_V1_RENDER_INTENT_PERCEPTUAL);
        wl_display_flush(m_wlDisplay);
        ok = true;
    }

    wp_image_description_v1_destroy(desc);
    wl_event_queue_destroy(queue);
    return ok;
#else
    (void)Type;
    (void)Metadata;
    return false;
#endif
}
