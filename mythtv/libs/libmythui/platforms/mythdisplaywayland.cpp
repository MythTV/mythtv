// MythTV
#include "platforms/mythdisplaywayland.h"
#include "libmythbase/mythconfig.h"
#include "libmythbase/mythcorecontext.h"
#include "libmythbase/mythlogging.h"
#if CONFIG_WAYLANDEXTRAS
#include "platforms/mythwaylandextras.h"
#endif

// Qt
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>

// Std
#include <cmath>

#define LOC QString("DispWayland: ")

namespace
{
QByteArray RunCmd(const QString& Prog, const QStringList& Args,
                  int TimeoutMs = 2000)
{
    QProcess proc;
    proc.start(Prog, Args);
    if (!proc.waitForFinished(TimeoutMs) ||
        proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0)
    {
        return {};
    }
    QString txt = QString::fromUtf8(proc.readAllStandardOutput());
    static const QRegularExpression kAnsiRe(QStringLiteral("\x1B\\[[0-9;]*[a-zA-Z]"));
    txt.remove(kAnsiRe);
    return txt.toUtf8();
}
} // namespace

MythDisplayWayland* MythDisplayWayland::Create()
{
    if (!QGuiApplication::platformName().contains(QLatin1String("wayland"),
                                                  Qt::CaseInsensitive))
        return nullptr;
#if CONFIG_WAYLANDEXTRAS
    if (!MythWaylandDevice::IsAvailable())
        return nullptr;
#endif
    auto* disp = new MythDisplayWayland();
    if (!disp->VideoModesAvailable())
    {
        delete disp;
        return nullptr;
    }
    return disp;
}

MythDisplayWayland::MythDisplayWayland()
{
    ProbeBackend();
    Initialise();
}

bool MythDisplayWayland::UsingVideoModes()
{
    return gCoreContext && VideoModesAvailable() &&
        gCoreContext->GetBoolSetting("UseVideoModes", false);
}

bool MythDisplayWayland::ProbeBackend()
{
    if (QScreen* screen = GetCurrentScreen())
        m_outputName = screen->name();

    if (QuerySway(false))
    {
        m_backend = Backend::Sway;
    }
    else if (QueryKScreen(false))
    {
        m_backend = Backend::KScreen;
    }
    else if (QueryGdctl(false))
    {
        m_backend = Backend::Gdctl;
    }
    else
    {
        return false;
    }

    LOG(VB_GENERAL, LOG_INFO,
        LOC + QString("Active for output '%1'").arg(m_outputName));
    return true;
}

void MythDisplayWayland::UpdateCurrentMode()
{
    MythDisplay::UpdateCurrentMode();
    if (QScreen* screen = GetCurrentScreen();
        screen && !screen->name().isEmpty())
    {
        m_outputName = screen->name();
    }

    bool ok = false;
    if (m_backend == Backend::Sway)
        ok = QuerySway(false);
    else if (m_backend == Backend::KScreen)
        ok = QueryKScreen(false);
    else if (m_backend == Backend::Gdctl)
        ok = QueryGdctl(false);

    if (ok)
    {
        GetVideoModes();
        m_modeComplete = true;
    }
}

const MythDisplayModes& MythDisplayWayland::GetVideoModes()
{
    if (!m_videoModes.empty())
        return m_videoModes;

    m_modeIdMap.clear();
    if (m_backend == Backend::Sway)
        QuerySway(true);
    else if (m_backend == Backend::KScreen)
        QueryKScreen(true);
    else if (m_backend == Backend::Gdctl)
        QueryGdctl(true);
    else
        return m_videoModes;

    DebugModes();
    return m_videoModes;
}

bool MythDisplayWayland::QuerySway(bool PopulateModes)
{
    const QByteArray raw =
        RunCmd(QStringLiteral("swaymsg"),
               { QStringLiteral("-t"), QStringLiteral("get_outputs"),
                 QStringLiteral("-r"), });
    const QJsonDocument doc = QJsonDocument::fromJson(raw);
    if (!doc.isArray())
        return false;

    const auto &docArray = doc.array();
    for (const auto& val : docArray)
    {
        const QJsonObject out  = val.toObject();
        const QString     name = out.value(QLatin1String("name")).toString();
        if (!out.value(QLatin1String("active")).toBool() ||
            (!m_outputName.isEmpty() && name != m_outputName))
            continue;

        m_outputName = name;
        const QJsonObject cur =
            out.value(QLatin1String("current_mode")).toObject();
        const int cw = cur.value(QLatin1String("width")).toInt();
        const int ch = cur.value(QLatin1String("height")).toInt();
        const int cr = cur.value(QLatin1String("refresh")).toInt();
        if (cw > 0 && ch > 0)
            m_resolution = QSize(cw, ch);
        if (cr > 0)
            m_refreshRate = cr / 1000.0;

        if (PopulateModes)
        {
            DisplayModeMap map;
            const auto &modes = out.value(QLatin1String("modes")).toArray();
            for (const auto& mv : modes)
            {
                const QJsonObject mo = mv.toObject();
                const int         w  = mo.value(QLatin1String("width")).toInt();
                const int         h = mo.value(QLatin1String("height")).toInt();
                const int r = mo.value(QLatin1String("refresh")).toInt();
                if (w <= 0 || h <= 0 || r <= 0)
                    continue;

                const QSize    res(w, h);
                const double   rate = r / 1000.0;
                const uint64_t rKey = MythDisplayMode::CalcKey(res, 0.0);
                if (!map.contains(rKey))
                    map[rKey] =
                        MythDisplayMode(res, m_physicalSize, -1.0, rate);
                else
                    map[rKey].AddRefreshRate(rate);

                m_modeIdMap.insert(MythDisplayMode::CalcKey(res, rate),
                                   QStringLiteral("%1x%2@%3Hz")
                                   .arg(w)
                                   .arg(h)
                                   .arg(rate, 0, 'f', 3));
            }
            m_videoModes.clear();
            for (const auto& [k, mode] : map)
                m_videoModes.push_back(mode);
        }
        return true;
    }
    return false;
}

bool MythDisplayWayland::QueryKScreen(bool PopulateModes)
{
    const QJsonDocument doc =
        QJsonDocument::fromJson(RunCmd(QStringLiteral("kscreen-doctor"),
                                       { QStringLiteral("-j") }));
    if (!doc.isObject())
        return false;

    const auto &outputs = doc.object().value(QLatin1String("outputs")).toArray();
    for (const auto& val : outputs)
    {
        const QJsonObject out  = val.toObject();
        const QString     name = out.value(QLatin1String("name")).toString();
        if (!out.value(QLatin1String("connected")).toBool() ||
            !out.value(QLatin1String("enabled")).toBool() ||
            (!m_outputName.isEmpty() && name != m_outputName))
            continue;

        m_outputName = name;
        const QString curId =
            out.value(QLatin1String("currentModeId")).toString();
        DisplayModeMap map;
        const auto &modes = out.value(QLatin1String("modes")).toArray();
        for (const auto& mv : modes)
        {
            const QJsonObject mo = mv.toObject();
            const QJsonObject sz = mo.value(QLatin1String("size")).toObject();
            const int         w  = sz.value(QLatin1String("width")).toInt();
            const int         h  = sz.value(QLatin1String("height")).toInt();
            const double      rate =
                mo.value(QLatin1String("refreshRate")).toDouble();
            const QString id = mo.value(QLatin1String("id")).toString();
            if (w <= 0 || h <= 0 || rate <= 0.0)
                continue;
            if (id == curId)
            {
                m_resolution  = QSize(w, h);
                m_refreshRate = rate;
            }

            if (PopulateModes)
            {
                const QSize    res(w, h);
                const uint64_t rKey = MythDisplayMode::CalcKey(res, 0.0);
                if (!map.contains(rKey))
                    map[rKey] =
                        MythDisplayMode(res, m_physicalSize, -1.0, rate);
                else
                    map[rKey].AddRefreshRate(rate);
                m_modeIdMap.insert(MythDisplayMode::CalcKey(res, rate), id);
            }
        }
        if (PopulateModes)
        {
            m_videoModes.clear();
            for (const auto& [k, mode] : map)
                m_videoModes.push_back(mode);
        }
        return true;
    }
    return false;
}

bool MythDisplayWayland::QueryGdctl(bool PopulateModes)
{
    const QString text = QString::fromUtf8(RunCmd(QStringLiteral("gdctl"),
                                                  { QStringLiteral("show"), QStringLiteral("-m") }));
    if (m_outputName.isEmpty() || !text.contains(m_outputName))
        return false;

    // Avoid clobbering multi-monitor layouts with declarative 'gdctl set'
    if (QGuiApplication::screens().size() > 1)
        return false;

    static const QRegularExpression kRe(QStringLiteral("(\\d+)x(\\d+)[@+](\\d+(?:\\.\\d+)?)(\\S*)([^\\n]*)"));
    bool           inMon = false;
    DisplayModeMap map;
    const auto &lines = text.split(QLatin1Char('\n'));
    for (const QString& line : lines)
    {
        if (line.contains(QLatin1String("Monitor ")) &&
            !line.contains(QLatin1String("Monitors:")))
            inMon = line.contains(m_outputName);
        if (!inMon)
            continue;

        const QRegularExpressionMatch m = kRe.match(line);
        if (!m.hasMatch())
            continue;
        const int     w      = m.captured(1).toInt();
        const int     h      = m.captured(2).toInt();
        const double  rate   = m.captured(3).toDouble();
        const QString fullId = m.captured(1) + QLatin1Char('x') +
                               m.captured(2) + QLatin1Char('@') +
                               m.captured(3) + m.captured(4);
        if (line.contains(QLatin1Char('*')))
        {
            m_resolution  = QSize(w, h);
            m_refreshRate = rate;
        }

        if (PopulateModes)
        {
            const QSize    res(w, h);
            const uint64_t rKey = MythDisplayMode::CalcKey(res, 0.0);
            if (!map.contains(rKey))
                map[rKey] = MythDisplayMode(res, m_physicalSize, -1.0, rate);
            else
                map[rKey].AddRefreshRate(rate);
            m_modeIdMap.insert(MythDisplayMode::CalcKey(res, rate), fullId);
        }
    }
    if (PopulateModes)
    {
        m_videoModes.clear();
        for (const auto& [k, mode] : map)
            m_videoModes.push_back(mode);
    }
    return !PopulateModes || !m_videoModes.empty();
}

bool MythDisplayWayland::SwitchToVideoMode(QSize Size, double DesiredRate)
{
    if (m_backend == Backend::None || m_outputName.isEmpty() ||
        GetVideoModes().empty())
        return false;

    auto                  rate = static_cast<double>(NAN);
    const MythDisplayMode desired(Size, QSize(0, 0), -1.0, DesiredRate);
    if (MythDisplayMode::FindBestMatch(m_videoModes, desired, rate) < 0)
        return false;

    const QString token =
        m_modeIdMap.value(MythDisplayMode::CalcKey(Size, rate));
    if (token.isEmpty())
        return false;

    QString     prog;
    QStringList args;
    if (m_backend == Backend::Sway)
    {
        prog = QStringLiteral("swaymsg");
        args = { QStringLiteral("output"), m_outputName, QStringLiteral("mode"),
            token, };
    }
    else if (m_backend == Backend::KScreen)
    {
        prog = QStringLiteral("kscreen-doctor");
        args = { QStringLiteral("output.%1.mode.%2").arg(m_outputName, token) };
    }
    else if (m_backend == Backend::Gdctl)
    {
        const QString curState =
            QString::fromUtf8(RunCmd(QStringLiteral("gdctl"),
                                     { QStringLiteral("show") }));
        prog = QStringLiteral("gdctl");
        args = { QStringLiteral("set"),
            QStringLiteral("--logical-monitor"),
            QStringLiteral("--primary"),
            QStringLiteral("--monitor"),
            m_outputName,
            QStringLiteral("--mode"),
            token, };
        if (curState.contains(QLatin1String("bt2100")))
            args << QStringLiteral("--color-mode") << QStringLiteral("bt2100");
    }
    else
    {
        LOG(VB_GENERAL, LOG_ERR, LOC + "Unknown Wayland display backend");
        return false;
    }

    auto verifySwitched = [&]() -> bool
    {
        bool queried = false;
        if (m_backend == Backend::Sway)
            queried = QuerySway(false);
        else if (m_backend == Backend::KScreen)
            queried = QueryKScreen(false);
        else if (m_backend == Backend::Gdctl)
            queried = QueryGdctl(false);
        return queried && m_resolution == Size &&
               std::fabs(m_refreshRate - rate) < 0.05;
    };

    QProcess proc;
    proc.start(prog, args);
    if (!proc.waitForFinished(8000))
    {
        LOG(VB_GENERAL, LOG_ERR,
            LOC + QString("Mode switch '%1' timed out (%2)")
            .arg(token, proc.errorString()));
        proc.kill();
        proc.waitForFinished(500);
        if (verifySwitched())
        {
            LOG(VB_GENERAL, LOG_WARNING,
                LOC + QString("Output '%1' switched to %2 despite timeout")
                .arg(m_outputName, token));
            return true;
        }
        return false;
    }
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0)
    {
        const QString errOut = QString::fromUtf8(
            proc.readAllStandardError() +
            proc.readAllStandardOutput()).trimmed();
        LOG(VB_GENERAL, LOG_ERR,
            LOC + QString("Mode switch '%1' failed (exit %2): %3")
            .arg(token).arg(proc.exitCode()).arg(errOut));
        if (verifySwitched())
        {
            LOG(VB_GENERAL, LOG_WARNING,
                LOC + QString("Output '%1' switched to %2 despite exit %3")
                .arg(m_outputName, token).arg(proc.exitCode()));
            return true;
        }
        return false;
    }

    m_resolution  = Size;
    m_refreshRate = rate;
    LOG(VB_GENERAL, LOG_INFO,
        LOC + QString("Switched '%1' to %2").arg(m_outputName, token));
    return true;
}

#include "moc_mythdisplaywayland.cpp"
