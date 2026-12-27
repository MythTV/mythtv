#include "AICommDetector.h"
#include "HwScaledFrameReader.h"

// C++ headers
#include <algorithm>
#include <iomanip>
#include <chrono>
#include <thread>

// Qt headers
#include <QStringList>
#include <QElapsedTimer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>

// MythTV headers
#include "libmythbase/mythversion.h"
#include "libmythbase/mythcorecontext.h"
#include "libmythbase/mythdate.h"
#include "libmythbase/mythlogging.h"
#include "libmythtv/programinfo.h"
#include "libmythtv/channelinfo.h"
#include "libmythtv/tv_play.h"
#include "Stage2Verifier.h"

#ifdef USING_OPENVINO
#include <openvino/openvino.hpp>
#include <utility>
#endif
#ifdef USING_ONNXRUNTIME
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wshadow"
#include <onnxruntime_cxx_api.h>
#pragma GCC diagnostic pop
#endif

#define LOC QString("AICommDetector: ")

namespace {
bool hasIntelRenderNode()
{
    QDir drmDir("/sys/class/drm");
    const QStringList nodes = drmDir.entryList({"renderD*"}, QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &node : nodes)
    {
        QFile vendorFile(drmDir.filePath(node + "/device/vendor"));
        if (vendorFile.open(QIODevice::ReadOnly | QIODevice::Text))
        {
            const QString vendor = QString::fromLatin1(vendorFile.readAll()).trimmed();
            if (vendor.compare("0x8086", Qt::CaseInsensitive) == 0)
                return true;
        }
    }
    return false;
}

QString resolveVaapiDevice(const QString &requested)
{
    QString req = requested.trimmed();
    if (req.startsWith('/'))
        return req;
    if (req.startsWith("renderD", Qt::CaseInsensitive))
        return "/dev/dri/" + req;

    const bool wantIgpu = (req.compare("IGPU", Qt::CaseInsensitive) == 0);
    const bool wantDgpu = (req.compare("DGPU", Qt::CaseInsensitive) == 0);

    QString igpuNode;
    QString dgpuNode;

    QDir drmDir("/sys/class/drm");
    QStringList nodes =
        drmDir.entryList({"renderD*"}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &node : std::as_const(nodes))
    {
        const QString devDir = drmDir.filePath(node + "/device");
        QFile vendorFile(devDir + "/vendor");
        QString vendor;
        if (vendorFile.open(QIODevice::ReadOnly | QIODevice::Text))
            vendor = QString::fromLatin1(vendorFile.readAll()).trimmed().toLower();

        // NVIDIA DRM nodes do not natively support FFmpeg VAAPI decode/scale
        if (vendor == "0x10de")
            continue;

        const QString canonical = QFileInfo(devDir).canonicalFilePath();
        const QString pciAddr = QFileInfo(canonical).fileName(); // e.g. "0000:00:02.0"

        // Intel iGPUs live at PCI slot 00:02.0; on bus 0000:00:*, absence of
        // dedicated VRAM sysfs (mem_info_vram_total) identifies other APUs.
        bool isIntegrated = pciAddr.endsWith(":00:02.0");
        if (!isIntegrated && pciAddr.startsWith("0000:00:"))
            isIntegrated = !QFileInfo::exists(devDir + "/mem_info_vram_total");

        const QString devPath = "/dev/dri/" + node;
        LOG(VB_COMMFLAG, LOG_INFO, LOC +
            QString("Detected VAAPI %1: %2 (PCI %3, vendor=%4)")
                .arg(isIntegrated ? "iGPU" : "dGPU", devPath, pciAddr, vendor));

        if (isIntegrated && igpuNode.isEmpty())
            igpuNode = devPath;
        else if (!isIntegrated && dgpuNode.isEmpty())
            dgpuNode = devPath;
    }

    if (wantIgpu)
    {
        if (!igpuNode.isEmpty())
            return igpuNode;
        LOG(VB_COMMFLAG, LOG_WARNING, LOC +
            "Requested IGPU VAAPI device, but no integrated render node found; falling back.");
    }
    else if (wantDgpu)
    {
        if (!dgpuNode.isEmpty())
            return dgpuNode;
        LOG(VB_COMMFLAG, LOG_WARNING, LOC +
            "Requested DGPU VAAPI device, but no discrete render node found; falling back.");
    }

    // AUTO (or fallback): prefer discrete if available, else integrated, else renderD128
    if (!dgpuNode.isEmpty())
        return dgpuNode;
    if (!igpuNode.isEmpty())
        return igpuNode;
    return QStringLiteral("/dev/dri/renderD128");
}

QString distroOpenVinoGpuHint()
{
    QFile osRel("/etc/os-release");
    if (osRel.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        const QString text = QString::fromUtf8(osRel.readAll()).toLower();
        if (text.contains("fedora") || text.contains("rhel") ||
            text.contains("centos") || text.contains("rocky") ||
            text.contains("almalinux") || text.contains("suse"))
        {
            return QStringLiteral(
                "sudo dnf install openvino-devel openvino-plugins "
                "intel-compute-runtime tbb-devel pugixml-devel");
        }
        if (text.contains("debian") || text.contains("ubuntu"))
        {
            return QStringLiteral(
                "add Intel's OpenVINO APT repo (apt.repos.intel.com/openvino), "
                "then run: sudo apt install openvino-libraries-dev "
                "intel-opencl-icd libtbb-dev libpugixml-dev");
        }
    }
    return QStringLiteral(
        "Install OpenVINO development headers, the OpenVINO Intel GPU plugin, "
        "Intel Compute Runtime (Level Zero / OpenCL), TBB, and pugixml");
}

QString fmtReportTime(double sec)
{
    const auto totalMs =
        std::max<int64_t>(0, static_cast<int64_t>(std::llround(sec * 1000.0)));
    const int64_t ms   = totalMs % 1000;
    const int64_t s    = (totalMs / 1000) % 60;
    const int64_t m    = (totalMs / 60000) % 60;
    const int64_t h    = totalMs / 3600000;
    if (h > 0)
    {
        return QString("%1:%2:%3.%4")
            .arg(h)
            .arg(m, 2, 10, QChar('0'))
            .arg(s, 2, 10, QChar('0'))
            .arg(ms, 3, 10, QChar('0'));
    }
    return QString("%1:%2.%3")
        .arg(m, 2, 10, QChar('0'))
        .arg(s, 2, 10, QChar('0'))
        .arg(ms, 3, 10, QChar('0'));
}

void writeBreakReport(const QString &inputUrl,
                      double fps,
                      uint64_t totalFrames,
                      double elapsedSecs,
                      bool bugLearned,
                      const std::vector<CandidateBreak> &stage1Candidates,
                      const std::vector<CandidateBreak> &finalCandidates,
                      bool stage2Ran)
{
    const QString envVal = qEnvironmentVariable("AICOMMFLAG_REPORT").trimmed();
    if (envVal.isEmpty())
        return;

    QString outPath = envVal;
    const QString low = envVal.toLower();
    if (low == "1" || low == "true" || low == "yes")
    {
        if (inputUrl.startsWith("myth://", Qt::CaseInsensitive))
        {
            outPath = QFileInfo(inputUrl).completeBaseName() + ".commflag.txt";
        }
        else
        {
            outPath = inputUrl + ".commflag.txt";
        }
    }
    else if (QFileInfo(envVal).isDir() || envVal.endsWith('/'))
    {
        QDir dir(envVal);
        if (!dir.exists())
            dir.mkpath(".");
        outPath = dir.filePath(QFileInfo(inputUrl).completeBaseName() + ".txt");
    }

    QFile outFile(outPath);
    if (!outFile.open(QIODevice::WriteOnly | QIODevice::Text |
                      QIODevice::Truncate))
    {
        LOG(VB_COMMFLAG, LOG_WARNING, LOC +
            QString("Unable to open AICOMMFLAG_REPORT file '%1': %2")
                .arg(outPath, outFile.errorString()));
        return;
    }

    QTextStream ts(&outFile);
    ts << "MythTV Version: " << GetMythSourceVersion() << '\n';
    ts << "MythTV Branch: " << GetMythSourcePath() << '\n';
    ts << "File: " << inputUrl << '\n';
    ts << QString("FPS: %1\n").arg(fps, 0, 'f', 3);
    ts << "Total frames: " << totalFrames << '\n';
    ts << QString("Elapsed: %1s\n").arg(elapsedSecs, 0, 'f', 2);
    ts << "Bug learned: " << (bugLearned ? "yes" : "no") << '\n';

    auto writeSection = [&](const QString &title,
                            const std::vector<CandidateBreak> &breaks) {
        ts << '\n' << title << '\n';
        ts << "Breaks: " << breaks.size() << '\n';
        for (size_t i = 0; i < breaks.size(); ++i)
        {
            const auto &brk = breaks[i];
            const double dur = std::max(0.0, brk.endSecs - brk.startSecs);
            ts << QString("Break #%1 (%2s)\n")
                      .arg(i + 1)
                      .arg(dur, 0, 'f', 1);
            ts << QString("  %1  frame %2 - comm starts\n")
                      .arg(fmtReportTime(brk.startSecs), -12)
                      .arg(brk.startFrame, 7);
            ts << QString("  %1  frame %2 - comm ends\n")
                      .arg(fmtReportTime(brk.endSecs), -12)
                      .arg(brk.endFrame, 7);
        }
    };

    writeSection(QStringLiteral("[Stage 1]"), stage1Candidates);
    if (stage2Ran)
        writeSection(QStringLiteral("[Stage 2]"), finalCandidates);

    LOG(VB_COMMFLAG, LOG_INFO, LOC +
        QString("Wrote commercial break report to '%1'").arg(outPath));
}
} // namespace

AICommDetector::AICommDetector(SkipType commDetectMethod,
                               bool showProgress,
                               bool fullSpeed,
                               MythCommFlagPlayer* player,
                               int chanid,
                               QDateTime startedAt,
                               QDateTime stopsAt,
                               QDateTime recordingStartedAt,
                               const QDateTime& recordingStopsAt,
                               bool useDB,
                               QString filename)
  : m_commDetectMethod(commDetectMethod)
  , m_showProgress(showProgress)
  , m_fullSpeed(fullSpeed)
  , m_player(player)
  , m_chanid(chanid)
  , m_startedAt(std::move(startedAt))
  , m_stopsAt(std::move(stopsAt))
  , m_recordingStartedAt(std::move(recordingStartedAt))
  , m_recordingStopsAt(recordingStopsAt)
  , m_useDB(useDB)
  , m_filename(std::move(filename))
  , m_isRecording(MythDate::current() < recordingStopsAt)
{
}

QString AICommDetector::resolveInputFilename() const
{
    if (!m_filename.isEmpty())
        return m_filename;

    if (m_useDB && m_chanid > 0 && m_recordingStartedAt.isValid())
    {
        ProgramInfo pginfo(m_chanid, m_recordingStartedAt);
        if (pginfo.GetChanID() != 0)
            return pginfo.GetPlaybackURL(false, true);
    }
    return {};
}

QString AICommDetector::selectOpenVinoDevice([[maybe_unused]]const QString &requested)
{
#ifdef USING_OPENVINO
    ov::Core core;
    QString req = requested.trimmed();
    const bool wantAuto = req.isEmpty() || (req.compare("AUTO", Qt::CaseInsensitive) == 0);
    const bool wantIgpu = (req.compare("IGPU", Qt::CaseInsensitive) == 0);
    const bool wantDgpu = (req.compare("DGPU", Qt::CaseInsensitive) == 0);

    // Explicit OpenVINO device name (e.g. "CPU", "GPU.0", "GPU.1", "NPU")
    if (!wantAuto && !wantIgpu && !wantDgpu)
    {
        try
        {
            std::string name = core.get_property(req.toStdString(), ov::device::full_name);
            LOG(VB_COMMFLAG, LOG_INFO, LOC +
                QString("Using requested OpenVINO device '%1' (%2)")
                    .arg(req, QString::fromStdString(name)));
            return req;
        }
        catch (const std::exception &e)
        {
            LOG(VB_COMMFLAG, LOG_WARNING, LOC +
                QString("Requested OpenVINO device '%1' unavailable (%2); falling back.")
                    .arg(req, e.what()));
        }
    }

    // Probe GPU indices directly instead of core.get_available_devices()
    // so OpenVINO does not load/initialize NPU plugins.
    QString igpuDev;
    QString igpuName;
    QString dgpuDev;
    QString dgpuName;
    for (const char *cand : {"GPU.0", "GPU.1", "GPU.2", "GPU"})
    {
        try
        {
            const std::string fullName = core.get_property(cand, ov::device::full_name);
            const auto devType = core.get_property(cand, ov::device::type);
            const QString qCand = QString::fromLatin1(cand);
            const QString qName = QString::fromStdString(fullName);

            if (devType == ov::device::Type::INTEGRATED && igpuDev.isEmpty())
            {
                igpuDev  = qCand;
                igpuName = qName;
            }
            else if (dgpuDev.isEmpty() &&
                     (devType == ov::device::Type::DISCRETE || igpuDev.isEmpty()))
            {
                dgpuDev  = qCand;
                dgpuName = qName;
            }
        }
        catch (const ov::Exception &e)
        {
            LOG(VB_COMMFLAG, LOG_DEBUG, LOC +
                QString("OpenVINO: probe '%1' not present: %2")
                    .arg(cand, e.what()));
        }
        catch (const std::exception &e)
        {
            LOG(VB_COMMFLAG, LOG_DEBUG, LOC +
                QString("OpenVINO: probe '%1' failed: %2")
                    .arg(cand, e.what()));
        }
    }

    if (wantIgpu && !igpuDev.isEmpty())
    {
        LOG(VB_COMMFLAG, LOG_INFO, LOC +
            QString("Selected integrated OpenVINO device '%1' (%2)")
                .arg(igpuDev, igpuName));
        return igpuDev;
    }
    if (wantDgpu && !dgpuDev.isEmpty())
    {
        LOG(VB_COMMFLAG, LOG_INFO, LOC +
            QString("Selected discrete OpenVINO device '%1' (%2)")
                .arg(dgpuDev, dgpuName));
        return dgpuDev;
    }
    if (wantIgpu || wantDgpu)
    {
        LOG(VB_COMMFLAG, LOG_WARNING, LOC +
            QString("Requested '%1' OpenVINO GPU not found; falling back to available device.")
                .arg(req));
    }

    // AUTO (or fallback): prefer dGPU, then iGPU, then CPU
    if (!dgpuDev.isEmpty())
    {
        LOG(VB_COMMFLAG, LOG_INFO, LOC +
            QString("Selected OpenVINO device '%1' (%2)").arg(dgpuDev, dgpuName));
        return dgpuDev;
    }
    if (!igpuDev.isEmpty())
    {
        LOG(VB_COMMFLAG, LOG_INFO, LOC +
            QString("Selected OpenVINO device '%1' (%2)").arg(igpuDev, igpuName));
        return igpuDev;
    }

    try
    {
        std::string name = core.get_property("CPU", ov::device::full_name);
        LOG(VB_COMMFLAG, LOG_INFO, LOC +
            QString("Selected OpenVINO device 'CPU' (%1)").arg(QString::fromStdString(name)));
        return QStringLiteral("CPU");
    }
    catch (const std::exception &e)
    {
        LOG(VB_COMMFLAG, LOG_ERR, LOC +
            QString("OpenVINO: CPU device unavailable (%1); no usable device found.")
                .arg(e.what()));
    }
#endif
    return {};
}

bool AICommDetector::probeInferenceBackends(const QString &requestedOvDevice,
                                            QString &selectedOvDevice)
{
    selectedOvDevice = selectOpenVinoDevice(requestedOvDevice);
    bool ok = !selectedOvDevice.isEmpty();

#ifdef USING_ONNXRUNTIME
    if (!ok)
    {
        try
        {
            auto providers = Ort::GetAvailableProviders();
            QStringList list;
            list.reserve(providers.size());
            for (const auto &p : providers)
                list << QString::fromStdString(p);

            LOG(VB_COMMFLAG, LOG_INFO, LOC +
                QString("ONNX Runtime %1 providers: [%2]")
                .arg(QString::fromUtf8(OrtGetApiBase()->GetVersionString()),
                     list.join(", ")));
            ok = true;
        }
        catch (const Ort::Exception &e)
        {
            LOG(VB_COMMFLAG, LOG_ERR, LOC +
                QString("ONNX Runtime init error: %1").arg(e.what()));
        }
    }
#endif

    if (!ok)
    {
#if !defined(USING_OPENVINO) && !defined(USING_ONNXRUNTIME)
        LOG(VB_COMMFLAG, LOG_ERR, LOC +
            "AI commercial detection is unavailable: MythTV was built without "
            "OpenVINO or ONNX Runtime support.");
#else
        LOG(VB_COMMFLAG, LOG_ERR, LOC +
            "No usable AI runtime initialized (OpenVINO and ONNX Runtime "
            "both failed).");
#endif
    }

    if (ok &&
        requestedOvDevice.compare("CPU", Qt::CaseInsensitive) != 0 &&
        (selectedOvDevice.isEmpty() ||
         selectedOvDevice.compare("CPU", Qt::CaseInsensitive) == 0) &&
        hasIntelRenderNode())
    {
#ifndef USING_OPENVINO
        LOG(VB_COMMFLAG, LOG_NOTICE, LOC +
            QString("Intel GPU detected; AI inference is running on CPU via "
                    "ONNX Runtime (VA-API decode still uses GPU). For optional "
                    "Intel GPU inference acceleration, %1 -- then reconfigure "
                    "and rebuild MythTV.")
                .arg(distroOpenVinoGpuHint()));
#else
        LOG(VB_COMMFLAG, LOG_NOTICE, LOC +
            QString("Intel GPU detected, but OpenVINO fell back to CPU "
                    "(missing GPU plugin or compute runtime). For optional "
                    "Intel GPU inference acceleration, check: %1")
                .arg(distroOpenVinoGpuHint()));
#endif
    }

    return ok;
}

bool AICommDetector::go()
{
    const QString inputUrl = resolveInputFilename();

    int chanOllamaEnable = -1;
    QString chanOllamaUrl;
    QString chanOllamaModel;
    QString chanOllamaPromptFile;

    if (m_useDB && m_chanid > 0)
    {
        ChannelInfo chanInfo;
        if (chanInfo.Load(static_cast<uint>(m_chanid)))
        {
            chanOllamaEnable     = chanInfo.m_ollamaEnable;
            chanOllamaUrl        = chanInfo.m_ollamaUrl.trimmed();
            chanOllamaModel      = chanInfo.m_ollamaModel.trimmed();
            chanOllamaPromptFile = chanInfo.m_ollamaPromptFile.trimmed();
        }
    }

    // Channel setting is tri-state: -1 = inherit global, 0 = off, 1 = on.
    const bool globalOllamaEnable =
        gCoreContext->GetBoolSetting("AICommDetectOllamaEnable", false);
    const bool ollamaEnabled =
        (chanOllamaEnable == 1) ||
        (chanOllamaEnable < 0 && globalOllamaEnable);

    Stage2Verifier::Config s2Cfg;
    s2Cfg.endpointUrl = !chanOllamaUrl.isEmpty()
        ? chanOllamaUrl
        : gCoreContext->GetSetting("AICommDetectOllamaUrl",
                                   "http://localhost:11434").trimmed();
    s2Cfg.modelName = !chanOllamaModel.isEmpty()
        ? chanOllamaModel
        : gCoreContext->GetSetting("AICommDetectOllamaModel",
                                   "qwen2.5vl:7b").trimmed();
    s2Cfg.promptConfigFile = !chanOllamaPromptFile.isEmpty()
        ? chanOllamaPromptFile
        : gCoreContext->GetSetting("AICommDetectOllamaPromptFile", "")
                             .trimmed();

    const int envTimeout =
        qEnvironmentVariableIntValue("AICOMMFLAG_OLLAMA_TIMEOUT_MS");
    if (envTimeout > 0)
        s2Cfg.requestTimeout = envTimeout;

    const bool useOllama =
        ollamaEnabled && !s2Cfg.endpointUrl.isEmpty() &&
        !s2Cfg.modelName.isEmpty();

    // Offline replay mode: re-run Stage 1 (and optional Stage 2) from a
    // previously dumped TSV telemetry file without re-decoding video.
    const QString replayPath = qEnvironmentVariable("AICOMMFLAG_REPLAY");
    if (!replayPath.isEmpty())
    {
        QElapsedTimer replayTimer;
        replayTimer.start();
        if (!m_stage1.loadTelemetry(replayPath))
            return false;

        m_totalDecodedFrames = m_stage1.lastFrameNumber() + 2;
        m_candidates = m_stage1.finalize(m_stage1.inferredFps(),
                                         m_totalDecodedFrames, m_breakMap,
                                         /*isFinal=*/true, useOllama);
        const auto stage1Candidates = m_candidates;
        const bool ranStage2 = useOllama && !inputUrl.isEmpty();

        if (ranStage2)
        {
            Stage2Verifier::verify(inputUrl, s2Cfg, m_stage1.inferredFps(),
                            m_totalDecodedFrames, m_stage1.hasLearnedBug(),
                            m_stage1.samples(), m_candidates, m_breakMap);
        }

        LOG(VB_COMMFLAG, LOG_INFO, LOC +
            QString("Replay completed in %1 ms (%2 breaks)")
                .arg(replayTimer.elapsed())
                .arg(m_candidates.size()));

        writeBreakReport(inputUrl.isEmpty() ? replayPath : inputUrl,
                         m_stage1.inferredFps(), m_totalDecodedFrames,
                         replayTimer.elapsed() / 1000.0,
                         m_stage1.hasLearnedBug(),
                         stage1Candidates, m_candidates, ranStage2);

        return true;
    }

    const QString reqOvDev = gCoreContext->GetSetting("AICommDetectDevice",
                                                      "AUTO");

    // Default VAAPI decode device to follow AICommDetectDevice
    // (AUTO/IGPU/DGPU) unless AICommDetectHwDevice is explicitly set
    // to a custom path/mode.
    QString reqHwDev = gCoreContext->GetSetting("AICommDetectHwDevice", "");
    if (reqHwDev.trimmed().isEmpty())
    {
        reqHwDev = (reqOvDev.compare("CPU", Qt::CaseInsensitive) == 0)
                       ? QStringLiteral("NONE")
                       : reqOvDev;
    }
    const QString hwDevice = (reqHwDev.compare("NONE",
                                               Qt::CaseInsensitive) == 0)
                                 ? QString()
                                 : resolveVaapiDevice(reqHwDev);

    QString activeOvDev;
    if (!probeInferenceBackends(reqOvDev, activeOvDev))
    {
        emit statusUpdate(tr("AI Commercial Detection unavailable "
                             "(no AI runtime)"));
        return false;
    }

    if (!m_recordingStopsAt.isValid() && m_useDB && m_chanid > 0 &&
        m_recordingStartedAt.isValid())
    {
        ProgramInfo pginfo(m_chanid, m_recordingStartedAt);
        if (pginfo.GetChanID() != 0)
        {
            m_recordingStopsAt = pginfo.GetRecordingEndTime();
            m_isRecording = MythDate::current() < m_recordingStopsAt;
        }
    }

    LOG(VB_COMMFLAG, LOG_INFO, LOC +
        QString("Starting (input='%1', hw='%2', ov='%3', ollama=%4, "
                "live=%5, stopsAt='%6')")
            .arg(inputUrl, hwDevice,
                 activeOvDev.isEmpty() ? "ORT-Fallback" : activeOvDev,
                 useOllama ? "on" : "off",
                 m_isRecording ? "yes" : "no",
                 m_recordingStopsAt.toString(Qt::ISODate)));

    emit statusUpdate(tr("AI Commercial Detection"));

    // Honor MythTV's JobQueueCPU (0=Low, 1=Medium, 2=High) unless fullSpeed
    // was requested (CLI run or JobQueueCPU == High). Per-batch sleep
    // (45ms Low, 20ms Medium) prevents background flagging from starving
    // live playback or recordings.
    const int jobCpu = gCoreContext->GetNumSetting("JobQueueCPU", 0);

    const bool runLowPrio = !m_fullSpeed;
    int throttleMs = 0;
    if (!m_fullSpeed)
    {
        const int cpu1ms = (jobCpu == 1) ? 20 : 0;
        throttleMs = (jobCpu == 0) ? 45 : cpu1ms;
    }

    const QString modelDir = gCoreContext->GetSetting("AICommDetectModelDir",
                                                      "");
    if (!m_stage1.init(modelDir, activeOvDev, runLowPrio))
    {
        emit statusUpdate(tr("AI Commercial Detection failed "
                             "(missing transnetv2.onnx; run "
                             "export_transnetv2.py)"));
        return false;
    }

    HwScaledFrameReader reader;
    if (!reader.open(inputUrl, hwDevice, m_fullSpeed, throttleMs))
        return false;

    double totalDurationSecs = 0.0;
    if (m_recordingStartedAt.isValid() && m_recordingStopsAt.isValid())
    {
        const qint64 recSecs = m_recordingStartedAt.secsTo(m_recordingStopsAt);
        if (recSecs > 0)
            totalDurationSecs = static_cast<double>(recSecs);
    }
    if (totalDurationSecs <= 0.0)
        totalDurationSecs = reader.durationSeconds();

    uint64_t aiSamples = 0;
    uint64_t silentSamples = 0;
    QElapsedTimer timer;
    timer.start();

    reader.scanStream(
        [&](const ScaledVideoSample &s) -> bool
        {
            ++aiSamples;
            if (s.audioRmsDb < -52.0F)
                ++silentSamples;

            m_stage1.pushSample(s);

            // At ~30 Hz AI sample rate: breathe every ~10s (300 samples) to
            // stay responsive to pause/stop; emit progress every ~50s (1500).
            if ((aiSamples % 300) == 0)
            {
                emit breathe();
                while (m_bPaused && !m_bStop)
                {
                    std::this_thread::sleep_for(std::chrono::milliseconds(250));
                    emit breathe();
                }
            }

            if ((aiSamples % 1500) == 0)
            {

                const double speedX =
                    s.ptsSeconds / std::max(0.001, timer.elapsed() / 1000.0);
                const int pct = (totalDurationSecs > 1.0)
                    ? std::clamp(static_cast<int>((s.ptsSeconds * 100.0) / totalDurationSecs), 0, 99)
                    : -1;

                if (pct >= 0)
                {
                    emit statusUpdate(tr("%1% Completed @ %2x (%3s)")
                                          .arg(pct)
                                          .arg(speedX, 0, 'f', 1)
                                          .arg(static_cast<int>(s.ptsSeconds)));
                }
                else
                {
                    emit statusUpdate(tr("Scanning video: %1s (%2x)")
                                          .arg(static_cast<int>(s.ptsSeconds))
                                          .arg(speedX, 0, 'f', 1));
                }

                if (m_showProgress)
                {
                    const QString pctStr = (pct >= 0)
                        ? QString("%1% - ").arg(pct, 2)
                        : QString();
                    LOG(VB_COMMFLAG, LOG_INFO, LOC +
                        QString("%1Scanned %2 frames (%3s video) @ %4x realtime")
                            .arg(pctStr)
                            .arg(s.frameNumber)
                            .arg(s.ptsSeconds, 0, 'f', 0)
                            .arg(speedX, 0, 'f', 1));
                }

                // During in-progress recordings, wait until >=3 min (5400
                // samples) so bug-learning has enough context, then push
                // interim break lists every ~5 min (9000 samples).
                const bool periodicLiveSync =
                    m_isRecording && ((aiSamples % 9000) == 0);
                if ((m_sendBreakMapUpdate || periodicLiveSync) &&
                    aiSamples >= 5400)
                {
                    const auto prevCount = m_breakMap.size();
                    m_stage1.finalize(reader.frameRate(),
                                      reader.totalDecodedFrames(),
                                      m_breakMap, /*isFinal=*/false);

                    if (m_sendBreakMapUpdate || m_breakMap.size() != prevCount)
                    {
                        m_sendBreakMapUpdate = false;
                        if (m_useDB && m_chanid > 0 &&
                            m_recordingStartedAt.isValid())
                        {
                            ProgramInfo pginfo(m_chanid, m_recordingStartedAt);
                            if (pginfo.GetChanID() != 0)
                                pginfo.SaveCommBreakList(m_breakMap);
                        }
                        LOG(VB_COMMFLAG, LOG_INFO, LOC +
                            QString("Live update @ %1s: %2 break(s) active")
                                .arg(static_cast<int>(s.ptsSeconds))
                                .arg(m_breakMap.size() / 2));
                        if (m_useDB)
                            emit gotNewCommercialBreakList();
                    }
                }
            }
            return !m_bStop;
        },
        [this] {
            emit breathe();
            while (m_bPaused && !m_bStop)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(250));
                emit breathe();
            }

            // Allow a 2-minute grace period past recordingStopsAt in case
            // recordingFinished() was missed or the file is still flushing.
            if (m_isRecording && m_recordingStopsAt.isValid() &&
                MythDate::current() > m_recordingStopsAt.addSecs(120))
            {
                LOG(VB_COMMFLAG, LOG_INFO, LOC +
                    "Recording end time passed with no new data; finishing.");
                m_isRecording = false;
            }
            return m_isRecording && !m_bStop;
        });

    m_totalDecodedFrames = reader.totalDecodedFrames();
    m_candidates = m_stage1.finalize(reader.frameRate(),
                                     m_totalDecodedFrames, m_breakMap,
                                     /*isFinal=*/true, useOllama);
    const auto stage1Candidates = m_candidates;

    if (m_bStop)
    {
        LOG(VB_COMMFLAG, LOG_INFO, LOC + "Aborted by user/JobQueue stop.");
        return false;
    }

    LOG(VB_COMMFLAG, LOG_INFO, LOC +
        QString("Decode pass complete: %1 total frames, %2 AI samples, %3 silent samples in %4s")
            .arg(m_totalDecodedFrames)
            .arg(aiSamples)
            .arg(silentSamples)
            .arg(timer.elapsed() / 1000.0, 0, 'f', 2));

    if (useOllama)
    {
        const bool s2Ok = Stage2Verifier::verify(
            inputUrl,
            s2Cfg,
            reader.frameRate(),
            m_totalDecodedFrames,
            m_stage1.hasLearnedBug(),
            m_stage1.samples(),
            m_candidates,
            m_breakMap,
            [this]() -> bool {
                emit breathe();
                while (m_bPaused && !m_bStop)
                {
                    std::this_thread::sleep_for(std::chrono::milliseconds(250));
                    emit breathe();
                }
                return m_bStop;
            },
            [this](const QString &msg) {
                emit statusUpdate(msg);
            });

        if (!s2Ok && m_bStop)
        {
            LOG(VB_COMMFLAG, LOG_INFO, LOC +
                "Aborted during Stage 2 verification.");
            return false;
        }
    }

    if (m_sendBreakMapUpdate || !m_breakMap.empty())
    {
        m_sendBreakMapUpdate = false;
        if (m_useDB)
            emit gotNewCommercialBreakList();
    }

    writeBreakReport(inputUrl, reader.frameRate(), m_totalDecodedFrames,
                     timer.elapsed() / 1000.0,
                     m_stage1.hasLearnedBug(),
                     stage1Candidates, m_candidates, useOllama);

    return true;
}

void AICommDetector::GetCommercialBreakList(frm_dir_map_t &marks)
{
    marks = m_breakMap;
}

void AICommDetector::recordingFinished(long long totalFileSize)
{
    LOG(VB_COMMFLAG, LOG_INFO, LOC +
        QString("recordingFinished(totalFileSize=%1) called")
        .arg(totalFileSize));
    m_totalFileSize = totalFileSize;
    m_isRecording   = false;
}

void AICommDetector::requestCommBreakMapUpdate()
{
    m_sendBreakMapUpdate = true;
}

void AICommDetector::PrintFullMap(std::ostream &out,
                                  const frm_dir_map_t *comm_breaks,
                                  bool verbose) const
{
    out << "AICommDetector break map entries: "
        << (comm_breaks ? comm_breaks->size() : m_breakMap.size()) << '\n';
    m_stage1.dumpTelemetry(out, comm_breaks
                           ? comm_breaks
                           : &m_breakMap, verbose);
}

#include "moc_AICommDetector.cpp"
