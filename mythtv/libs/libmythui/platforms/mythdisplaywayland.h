#ifndef MYTHDISPLAYWAYLAND_H
#define MYTHDISPLAYWAYLAND_H

// Qt
#include <QMap>
#include <QString>

// MythTV
#include "libmythui/mythdisplay.h"

class MythDisplayWayland : public MythDisplay
{
    Q_OBJECT

  public:
    static MythDisplayWayland* Create();

    ~MythDisplayWayland() override = default;

    bool VideoModesAvailable() override
    {
        return m_backend != Backend::None;
    }
    bool UsingVideoModes() override;
    const MythDisplayModes& GetVideoModes() override;

  protected:
    MythDisplayWayland();
    void UpdateCurrentMode() override;
    bool SwitchToVideoMode(QSize Size, double DesiredRate) override;

  private:
    enum class Backend : uint8_t
    {
        None,
        KScreen, // KDE Plasma (kscreen-doctor)
        Sway,    // Sway / wlroots (swaymsg)
        Gdctl,   // GNOME 46+ (gdctl)
    };

    bool ProbeBackend();
    bool QueryKScreen(bool PopulateModes);
    bool QuerySway(bool PopulateModes);
    bool QueryGdctl(bool PopulateModes);

    Backend m_backend { Backend::None };
    QString m_outputName;

    // CalcKey(Size, Rate) -> compositor mode token
    QMap<uint64_t, QString> m_modeIdMap;
};

#endif // MYTHDISPLAYWAYLAND_H
