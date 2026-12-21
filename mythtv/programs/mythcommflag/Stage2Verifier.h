#ifndef STAGE2VERIFIER_H
#define STAGE2VERIFIER_H

// Qt headers (QChar first to avoid GCC 16 -Wsfinae-incomplete in Qt headers)
#include <QChar>
#include <QByteArray>
#include <QImage>
#include <QJsonObject>
#include <QString>

// C++ headers
#include <cstdint>
#include <functional>
#include <vector>

// MythTV headers
#include "libmythtv/programtypes.h"
#include "Stage1Analyzer.h"

class Stage2Verifier
{
  public:
    struct Config
    {
        QString endpointUrl    {QStringLiteral("http://localhost:11434")};
        QString modelName      {QStringLiteral("qwen2.5vl:7b")};
        QString promptConfigFile;
        int     requestTimeout {180000}; // ms per HTTP call
        int     interCallMs    {1000};   // pacing gap for shared GPUs
    };

    Stage2Verifier() = default;
    ~Stage2Verifier() = default;

    Stage2Verifier(const Stage2Verifier&) = delete;
    Stage2Verifier& operator=(const Stage2Verifier&) = delete;

    static bool verify(const QString &inputUrl,
                const Config &cfg,
                double fps,
                uint64_t totalDecodedFrames,
                bool hasLearnedBug,
                const std::vector<SampleTelemetry> &telemetry,
                std::vector<CandidateBreak> &candidates,
                frm_dir_map_t &breakMap,
                const std::function<bool()> &shouldStop = nullptr,
                const std::function<void(const QString&)> &statusCb = nullptr);

    static void dumpSheetDebug(const QString &tag,
                               const QByteArray &jpegBytes,
                               const QString &prompt,
                               const QJsonObject &response,
                               double origSec,
                               double newSec);

  private:
    class RandomAccessGrabber;

    static bool isDeepBlackSilence(double sec,
                                   const std::vector<SampleTelemetry> &tel);

    // Returns true if Stage 1's candidate break needs Ollama
    // grid/zoom verification. Defaults match PromptTemplates in
    // Stage2Verifier.cpp: confNoLogo = 0.72F (bug-less, requires
    // crisp black+silence bookends) confBookended = 0.67F
    // (bug-learned, bookended or anchored at head/tail)
    // confUnbookended = 0.88F (bug-learned, no black+silence bookends
    // required)
    static bool needsDeepScan(const CandidateBreak &brk,
                              double totalSecs,
                              bool hasLearnedBug,
                              const std::vector<SampleTelemetry> &tel,
                              float confNoLogo      = 0.72F,
                              float confBookended   = 0.67F,
                              float confUnbookended = 0.88F);

    static QByteArray buildContactSheetJpeg(const std::vector<QImage> &tiles,
                                            const std::vector<QString> &labels,
                                            int cols = 2,
                                            int rows = 2);
    static size_t snapSecondsToTelemetry(
        double targetSecs, double maxRadiusSecs, bool isStart,
        const std::vector<SampleTelemetry> &telemetry);

    static bool queryOllamaJson(const Config &cfg,
                         const QString &prompt,
                         const QByteArray &jpegBytes,
                         const QJsonObject &schema,
                         QJsonObject &outResult,
                         const std::function<bool()> &shouldStop,
                         bool think = false);
};

#endif // STAGE2VERIFIER_H
