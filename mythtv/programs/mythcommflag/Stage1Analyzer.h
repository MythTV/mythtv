#ifndef STAGE1ANALYZER_H
#define STAGE1ANALYZER_H

// C++ headers
#include <array>
#include <cstdint>
#include <memory>
#include <ostream>
#include <vector>

// Qt headers
#include <QChar>
#include <QString>

// MythTV headers
#include "libmythtv/programtypes.h"
#include "HwScaledFrameReader.h"

struct CandidateBreak
{
    uint64_t startFrame {0};
    uint64_t endFrame   {0};
    double   startSecs  {0.0};
    double   endSecs    {0.0};
    float    confidence {0.0F};
    bool     validated  {false};
    QString  reason;
};

struct SampleTelemetry
{
    uint64_t frameNumber {0};
    double   ptsSeconds  {0.0};
    float    cutProb     {0.0F};
    float    lumaMean    {0.0F};
    float    frameMad    {0.0F};
    float    audioRmsDb  {-90.0F};
    int      audioChans  {0};
    float    logoScore   {0.5F};
    float    ratingScore {0.0F}; // [0..1] top-left stationary TV-rating box indicator

    // Bit-packed 48x24 binary edge map for each of the 4 corners (4 x 144 bytes = 576B,
    // subsampled 2x2 -> 24x12 = 36 bytes per corner = 144 bytes total)
    std::array<uint8_t, 144> cornerEdgeBits {};
};

class Stage1Analyzer
{
  public:
    Stage1Analyzer();
    ~Stage1Analyzer();

    Stage1Analyzer(const Stage1Analyzer&) = delete;
    Stage1Analyzer& operator=(const Stage1Analyzer&) = delete;

    bool init(const QString &modelDir, const QString &ovDevice,
              bool lowPriority = true);
    void pushSample(const ScaledVideoSample &sample);
    std::vector<CandidateBreak> finalize(double fps,
                                         uint64_t totalDecodedFrames,
                                         frm_dir_map_t &breakMap,
                                         bool isFinal = true,
                                         bool hasStage2 = false);

    double   inferredFps()     const;
    bool     hasLearnedBug()   const { return m_hasLearnedBug; }
    const std::vector<SampleTelemetry>& samples() const { return m_samples; }
    uint64_t lastFrameNumber() const
    {
        return m_samples.empty() ? 0 : m_samples.back().frameNumber;
    }

    bool loadTelemetry(const QString &tsvPath);
    void dumpTelemetry(std::ostream &out, const frm_dir_map_t *breaks,
                       bool verbose) const;

  private:
    struct InferenceImpl;
    std::unique_ptr<InferenceImpl> m_impl;

    void inferWindow(const std::vector<uint8_t> &batchRgb,
                     size_t validCount,
                     size_t globalStartIdx,
                     size_t writeFromLocal,
                     size_t writeToLocal);
    void computeLogoScores(bool quiet = false);
    size_t snapBoundary(size_t approxIdx, size_t searchRadius, bool isStart) const;
    void flushAsyncInference();

    bool                         m_asyncPending   {false};
    size_t                       m_asyncGlobalIdx {0};
    size_t                       m_asyncValidCnt  {0};
    size_t                       m_asyncWriteFrom {0};
    size_t                       m_asyncWriteTo   {0};
    std::vector<uint8_t>         m_asyncRgbBuf;

    std::vector<SampleTelemetry> m_samples;
    std::vector<uint8_t>         m_ringRgb;
    std::vector<uint8_t>         m_prevLuma;
    size_t                       m_totalPushed     {0};
    size_t                       m_nextInferAt     {100};
    bool                         m_hasLearnedBug   {false};
    bool                         m_weakBug         {false};
    bool                         m_replayedFromTsv {false};

};

#endif // STAGE1ANALYZER_H
