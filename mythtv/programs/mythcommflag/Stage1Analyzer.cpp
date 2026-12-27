#include "Stage1Analyzer.h"

// C++ headers
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <iomanip>

// Qt headers
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>

// MythTV headers
#include "libmythbase/mythdirs.h"
#include "libmythbase/mythlogging.h"

#ifdef USING_OPENVINO
#include <openvino/openvino.hpp>
#endif
#ifdef USING_ONNXRUNTIME
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wshadow"
#include <onnxruntime_cxx_api.h>
#pragma GCC diagnostic pop
#endif

#define LOC QString("Stage1Analyzer: ")

namespace {
// TransNetV2 expects 100-frame windows. Striding by 80 and writing only the
// interior [10..90) discards the 10-frame borders where the network lacks
// symmetric temporal context for shot-cut prediction.
constexpr size_t kWinLen    = 100;
constexpr size_t kWinStride = 80;

constexpr size_t kFrameBytes =
    static_cast<size_t>(HwScaledFrameReader::kModelW) *
    HwScaledFrameReader::kModelH * 3; // 3888 bytes

#if defined(USING_OPENVINO) || defined(USING_ONNXRUNTIME)
inline float sigmoid(float x)
{
    if (x >= 0.0F)
    {
        const float z = std::exp(-x);
        return 1.0F / (1.0F + z);
    }
    const float z = std::exp(x);
    return z / (1.0F + z);
}
#endif
} // namespace

struct Stage1Analyzer::InferenceImpl
{
    bool useOpenVINO {false};
#ifdef USING_OPENVINO
    ov::Core            ovCore;
    ov::CompiledModel   ovCompiled;
    ov::InferRequest    ovRequest;
#endif
#ifdef USING_ONNXRUNTIME
    Ort::Env            ortEnv {ORT_LOGGING_LEVEL_WARNING, "MythCommFlag"};
    std::unique_ptr<Ort::Session> ortSession;
    Ort::MemoryInfo     ortMemInfo {
        Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault),};
#endif
};

Stage1Analyzer::Stage1Analyzer()
    : m_impl(std::make_unique<InferenceImpl>())
{
    m_ringRgb.reserve(kWinLen * kFrameBytes);
}

Stage1Analyzer::~Stage1Analyzer()
{
    flushAsyncInference();
}

bool Stage1Analyzer::init(const QString &modelDir,
                          [[maybe_unused]]const QString &ovDevice,
                          [[maybe_unused]]bool lowPriority)
{
    QString dir = modelDir.trimmed();
    if (dir.isEmpty())
        dir = GetShareDir() + "commflag/models";

    const QString modelPath = QDir(dir).filePath("transnetv2.onnx");
    if (!QFileInfo::exists(modelPath))
    {
        LOG(VB_COMMFLAG, LOG_ERR, LOC +
            QString("Model not found at '%1'. Generate it by running: "
                    "sudo export_transnetv2.py --output '%1'")
                .arg(modelPath));
        return false;
    }

#ifdef USING_OPENVINO
    if (!ovDevice.isEmpty())
    {
        try
        {
            const QByteArray pathUtf8 = modelPath.toUtf8();
            const std::string devName = ovDevice.toStdString();
            auto model = m_impl->ovCore.read_model(pathUtf8.constData());

            ov::AnyMap config;
            config.emplace(ov::hint::performance_mode(
                ov::hint::PerformanceMode::LATENCY));

            bool hasPriority = false;
            try
            {
                const auto props = m_impl->ovCore.get_property(
                    devName, ov::supported_properties);
                hasPriority = std::ranges::find(
                    props, ov::hint::model_priority.name()) != props.end();
            }
            catch (const std::exception &)
            {
                hasPriority = false;
            }

            if (hasPriority)
            {
                const auto priority = lowPriority ? ov::hint::Priority::LOW
                                                  : ov::hint::Priority::MEDIUM;
                config.emplace(ov::hint::model_priority(priority));
            }

            m_impl->ovCompiled = m_impl->ovCore.compile_model(
                model, devName, config);
            m_impl->ovRequest = m_impl->ovCompiled.create_infer_request();
            m_impl->useOpenVINO = true;

            LOG(VB_COMMFLAG, LOG_INFO, LOC +
                QString("Loaded '%1' on OpenVINO '%2' (priority=%3)")
                    .arg(modelPath, ovDevice,
                         hasPriority ? (lowPriority ? "LOW" : "MEDIUM")
                                     : "default"));
            return true;
        }
        catch (const std::exception &e)
        {
            LOG(VB_COMMFLAG, LOG_WARNING, LOC +
                QString("OpenVINO compile failed (%1); "
                        "trying ONNX Runtime fallback.")
                .arg(e.what()));
        }
    }
#endif

#ifdef USING_ONNXRUNTIME
    try
    {
        Ort::SessionOptions opts;
        opts.SetIntraOpNumThreads(lowPriority ? 2 : 4);
        opts.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
        const QByteArray pathUtf8 = modelPath.toUtf8();
        m_impl->ortSession = std::make_unique<Ort::Session>(
            m_impl->ortEnv, pathUtf8.constData(), opts);
        m_impl->useOpenVINO = false;

        LOG(VB_COMMFLAG, LOG_INFO, LOC +
            QString("Loaded '%1' on ONNX Runtime CPU (threads=%2)")
                .arg(modelPath).arg(lowPriority ? 2 : 4));
        return true;
    }
    catch (const std::exception &e)
    {
        LOG(VB_COMMFLAG, LOG_ERR, LOC +
            QString("ONNX Runtime load error: %1").arg(e.what()));
    }
#endif

#if !defined(USING_OPENVINO) && !defined(USING_ONNXRUNTIME)
    LOG(VB_COMMFLAG, LOG_ERR, LOC +
        "AI commercial detection was disabled at compile time "
        "(neither OpenVINO nor ONNX Runtime is enabled).");
#endif
    return false;
}

void Stage1Analyzer::flushAsyncInference()
{
#ifdef USING_OPENVINO
    if (m_asyncPending && m_impl->useOpenVINO)
    {
        m_impl->ovRequest.wait();
        const ov::Tensor outTensor = m_impl->ovRequest.get_output_tensor(0);
        const auto *ptr = outTensor.data<const float>();
        const size_t limit = std::min(m_asyncWriteTo, m_asyncValidCnt);
        for (size_t i = m_asyncWriteFrom; i < limit; ++i)
        {
            const size_t gIdx = m_asyncGlobalIdx + i;
            if (gIdx < m_samples.size())
                m_samples[gIdx].cutProb = sigmoid(ptr[i]);
        }
        m_asyncPending = false;
    }
#endif
}

void Stage1Analyzer::inferWindow([[maybe_unused]]const std::vector<uint8_t> &batchRgb,
                                 size_t validCount,
                                 [[maybe_unused]]size_t globalStartIdx,
                                 size_t writeFromLocal,
                                 size_t writeToLocal)
{
    if (validCount == 0 || writeFromLocal >= writeToLocal)
        return;

#ifdef USING_OPENVINO
    if (m_impl->useOpenVINO)
    {
        // Wait for the PREVIOUS 80-frame window (which ran while
        // FFmpeg decoded!)
        flushAsyncInference();

        m_asyncRgbBuf    = batchRgb;
        m_asyncValidCnt  = validCount;
        m_asyncGlobalIdx = globalStartIdx;
        m_asyncWriteFrom = writeFromLocal;
        m_asyncWriteTo   = writeToLocal;

        ov::Tensor inTensor(ov::element::u8, {1, kWinLen, 27, 48, 3},
                            m_asyncRgbBuf.data());
        m_impl->ovRequest.set_input_tensor(inTensor);
        m_impl->ovRequest.start_async();
        m_asyncPending = true;
        return;
    }
#endif

#ifdef USING_ONNXRUNTIME
    if (!m_impl->useOpenVINO && m_impl->ortSession)
    {
        const std::array<int64_t, 5> inShape {1, kWinLen, 27, 48, 3};
        Ort::Value inTensor = Ort::Value::CreateTensor<uint8_t>(
            m_impl->ortMemInfo, const_cast<uint8_t *>(batchRgb.data()),
            batchRgb.size(), inShape.data(), inShape.size());

        static constexpr std::array kInNames  {"input"};
        static constexpr std::array kOutNames {"single_frame_pred"};
        auto outs = m_impl->ortSession->Run(
            Ort::RunOptions{nullptr}, kInNames.data(), &inTensor, 1,
            kOutNames.data(), 1);

        const auto *ptr = outs[0].GetTensorData<float>();
        const size_t limit = std::min(writeToLocal, validCount);
        for (size_t i = writeFromLocal; i < limit; ++i)
        {
            const size_t gIdx = globalStartIdx + i;
            if (gIdx < m_samples.size())
                m_samples[gIdx].cutProb = sigmoid(ptr[i]);
        }
    }
#endif
}

void Stage1Analyzer::pushSample(const ScaledVideoSample &sample)
{
    SampleTelemetry t;
    t.frameNumber = sample.frameNumber;
    t.ptsSeconds  = sample.ptsSeconds;
    t.audioRmsDb  = sample.audioRmsDb;
    t.audioChans  = sample.audioChans;

    const int W = HwScaledFrameReader::kScaleW;
    const int H = HwScaledFrameReader::kScaleH;
    const size_t pixCount = static_cast<size_t>(W) * H;

    if (sample.luma192x108.size() == pixCount)
    {
        uint64_t sumLuma = 0;
        uint64_t sumDiff = 0;
        const bool hasPrev = (m_prevLuma.size() == pixCount);
        for (size_t i = 0; i < pixCount; ++i)
        {
            const uint8_t cur = sample.luma192x108[i];
            sumLuma += cur;
            if (hasPrev)
                sumDiff +=
                    static_cast<uint64_t>(std::abs(static_cast<int>(cur) -
                                           static_cast<int>(m_prevLuma[i])));
        }
        t.lumaMean = static_cast<float>(sumLuma) / static_cast<float>(pixCount);
        t.frameMad = hasPrev
                     ? (static_cast<float>(sumDiff) /
                        static_cast<float>(pixCount))
                     : 10.0F;
        m_prevLuma = sample.luma192x108;

        // Spatial 24x12 binary edge grid (step=2 over 48x24 corner
        // ROIs = 288 bits = 36B/corner), combining luma + NV12 chroma
        // edges so colored bugs (e.g. red text on warm/dark scenes)
        // register reliably.
        const bool hasUv =
            (sample.uv96x54.size() == static_cast<size_t>(W) * (H / 2));
        const std::array<int,4> ox = {2, W - 50, 2, W - 50};
        const std::array<int,4> oy = {2, 2, H - 26, H - 26};
        for (int c = 0; c < 4; ++c)
        {
            int bitIdx = 0;
            for (int gy = 0; gy < 12; ++gy)
            {
                const ptrdiff_t y = oy[c] + (gy * 2);
                const ptrdiff_t cy = y / 2;
                const uint8_t *uvRow  = hasUv
                                        ? (sample.uv96x54.data() + (cy * W))
                                        : nullptr;
                const uint8_t *uvRowU = hasUv
                                        ? (sample.uv96x54.data() + ((cy - 1) * W))
                                        : nullptr;
                const uint8_t *uvRowD = hasUv
                                        ? (sample.uv96x54.data() + ((cy + 1) * W))
                                        : nullptr;

                for (int gx = 0; gx < 24; ++gx, ++bitIdx)
                {
                    const int x = ox[c] + (gx * 2);

                    // 2x2 max-pool over the luma cell so thin 1px cursive
                    // strokes don't alias between sample points. Manhattan
                    // gradient >=24 rejects MPEG block noise while retaining
                    // faint translucent station bugs.
                    bool isEdge = false;
                    for (int dyOff = 0; dyOff < 2 && !isEdge; ++dyOff)
                    {
                        const ptrdiff_t py  = y + dyOff;
                        const uint8_t *row  = sample.luma192x108.data() +
                                              (py * W);
                        const uint8_t *rowU = sample.luma192x108.data() +
                                              ((py - 1) * W);
                        const uint8_t *rowD = sample.luma192x108.data() +
                                              ((py + 1) * W);
                        for (int dxOff = 0; dxOff < 2; ++dxOff)
                        {
                            const int px = x + dxOff;
                            const int dx = std::abs(static_cast<int>(row[px + 1]) -
                                                    static_cast<int>(row[px - 1]));
                            const int dy = std::abs(static_cast<int>(rowD[px]) -
                                                    static_cast<int>(rowU[px]));
                            if ((dx + dy) >= 24)
                            {
                                isEdge = true;
                                break;
                            }
                        }
                    }

                    if (!isEdge && hasUv)
                    {
                        const int uIdx = x;       // (x / 2) * 2
                        const int vIdx = x + 1;
                        const int uGrad =
                            std::abs(static_cast<int>(uvRow[uIdx + 2]) -
                                     static_cast<int>(uvRow[uIdx - 2])) +
                            std::abs(static_cast<int>(uvRowD[uIdx]) -
                                     static_cast<int>(uvRowU[uIdx]));
                        const int vGrad =
                            std::abs(static_cast<int>(uvRow[vIdx + 2]) -
                                     static_cast<int>(uvRow[vIdx - 2])) +
                            std::abs(static_cast<int>(uvRowD[vIdx]) -
                                     static_cast<int>(uvRowU[vIdx]));
                        isEdge = (uGrad >= 20 || vGrad >= 20);
                    }

                    if (isEdge)
                    {
                        t.cornerEdgeBits[(c * 36) + (bitIdx >> 3)] |=
                            static_cast<uint8_t>(1U << (bitIdx & 7));
                    }
                }
            }
        }
    }

    m_samples.push_back(t);

    if (sample.rgb48x27.size() == kFrameBytes)
    {
        if (m_ringRgb.size() == kWinLen * kFrameBytes)
        {
            std::memmove(m_ringRgb.data(),
                         m_ringRgb.data() + (kWinStride * kFrameBytes),
                         (kWinLen - kWinStride) * kFrameBytes);
            m_ringRgb.resize((kWinLen - kWinStride) * kFrameBytes);
        }
        m_ringRgb.insert(m_ringRgb.end(),
                         sample.rgb48x27.begin(), sample.rgb48x27.end());
    }

    ++m_totalPushed;
    if (m_totalPushed == m_nextInferAt &&
        m_ringRgb.size() == kWinLen * kFrameBytes)
    {
        const size_t winStart  = m_totalPushed - kWinLen;
        const size_t writeFrom = (winStart == 0) ? 0 : 10;
        inferWindow(m_ringRgb, kWinLen, winStart, writeFrom, 90);
        m_nextInferAt += kWinStride;
    }
}

void Stage1Analyzer::computeLogoScores(bool quiet)
{
    m_hasLearnedBug = false;
    m_weakBug       = false;
    const size_t N = m_samples.size();
    // Need >=10s of samples so short clips cannot learn static title cards.
    if (N < 300)
        return;

    // Detect top-left (corner 0) stationary TV-PG / TV-14 rating box:
    // a typical badge occupies 12..95 edge cells and stays >75% identical
    // across a 5-second (~150-sample) span right after a cut.
    const size_t fiveSec = std::min<size_t>(150, N / 10);
    for (size_t i = 0; i + fiveSec < N; ++i)
    {
        int curBits = 0;
        int persistentBits = 0;
        for (int byteIdx = 0; byteIdx < 36; ++byteIdx)
        {
            const uint8_t b0 = m_samples[i].cornerEdgeBits[byteIdx];
            const uint8_t b1 =
                m_samples[i + (fiveSec / 2)].cornerEdgeBits[byteIdx];
            const uint8_t b2 = m_samples[i + fiveSec].cornerEdgeBits[byteIdx];
            curBits        += __builtin_popcount(static_cast<unsigned int>(b0));
            persistentBits +=
                __builtin_popcount(static_cast<unsigned int>(b0 & b1 & b2));
        }
        if (curBits >= 12 && curBits <= 95)
        {
            m_samples[i].ratingScore =
                static_cast<float>(persistentBits) /
                static_cast<float>(curBits);
        }
    }

    // Sample the interior 10%..90% of the recording (skipping pre/post-roll)
    // and ignore dark fades (<22 luma) where a translucent bug disappears.
    const size_t startIdx = N / 10;
    const size_t endIdx   = (N * 9) / 10;
    const size_t step     = std::max<size_t>(1, (endIdx - startIdx) / 600);

    std::array<std::array<uint32_t, 288>, 4> freq {};
    uint32_t sampled = 0;

    for (size_t i = startIdx; i < endIdx; i += step)
    {
        if (m_samples[i].lumaMean < 22.0F)
            continue;
        for (int c = 0; c < 4; ++c)
        {
            for (int b = 0; b < 288; ++b)
            {
                if (m_samples[i].cornerEdgeBits[(c * 36) + (b >> 3)] &
                    (1U << (b & 7)))
                {
                    ++freq[c][b];
                }
            }
        }
        ++sampled;
    }

    if (sampled < 50)
        return;

    // A permanent station bug appears in >42% of mid-show frames even after
    // subtracting ~25-30% commercial time and occasional dark/washed-out shots.
    const auto minHits = static_cast<uint32_t>(sampled * 0.42);
    int bestCorner = -1;
    int bestMaskCount = 0;
    size_t bestHighLogoCount = 0;
    std::array<uint8_t, 36> bestMask {};

    // Suppress horizontal letterbox bar edges that span both corners of a
    // top (0/1) or bottom (2/3) pair on the same grid row.
    for (int pair = 0; pair < 2; ++pair)
    {
        const int cL = pair * 2;
        const int cR = cL + 1;
        for (int gy = 0; gy < 12; ++gy)
        {
            int hitsL = 0;
            int hitsR = 0;
            for (int gx = 0; gx < 24; ++gx)
            {
                const int b = (gy * 24) + gx;
                if (freq[cL][b] >= minHits) ++hitsL;
                if (freq[cR][b] >= minHits) ++hitsR;
            }
            if (hitsL >= 18 && hitsR >= 18)
            {
                for (int gx = 0; gx < 24; ++gx)
                {
                    const int b = (gy * 24) + gx;
                    freq[cL][b] = 0;
                    freq[cR][b] = 0;
                }
            }
        }
    }

    for (int c = 0; c < 4; ++c)
    {
        uint32_t thresh = minHits;
        // If >60 cells fire (e.g. cable-news lower-third banner
        // touching corner), tighten threshold so we isolate only the
        // permanent core station bug (<=55 cells).
        std::array<uint32_t, 288> sortedFreq = freq[c];
        std::ranges::sort(sortedFreq, std::greater<>());
        if (sortedFreq[55] >= minHits)
            thresh = std::max(minHits, sortedFreq[45]);

        std::array<uint8_t, 36> mask {};
        int maskBits = 0;
        for (int b = 0; b < 288; ++b)
        {
            if (freq[c][b] >= thresh)
            {
                mask[b >> 3] |= static_cast<uint8_t>(1U << (b & 7));
                ++maskBits;
            }
        }

        // Reject tiny noise specks (<6 cells) and full-corner tickers/banners
        // (>180 of 288 cells).
        if (maskBits < 6 || maskBits > 180)
            continue;

        const int base = c * 36;
        const float bgCells = static_cast<float>(std::max(1, 288 - maskBits));
        size_t highLogoCount = 0;
        for (size_t i = 0; i < N; ++i)
        {
            int maskHits = 0;
            int clutterHits = 0;
            for (int byteIdx = 0; byteIdx < 36; ++byteIdx)
            {
                const uint8_t edges = m_samples[i].cornerEdgeBits[base + byteIdx];
                const uint8_t m     = mask[byteIdx];
                maskHits    += __builtin_popcount(static_cast<unsigned int>(edges & m));
                clutterHits += __builtin_popcount(static_cast<unsigned int>(edges & ~m));
            }
            const float recall  = static_cast<float>(maskHits) /
                                  static_cast<float>(maskBits);
            const float clutter = static_cast<float>(clutterHits) / bgCells;

            // Allow up to 30% background scene edges in the corner without
            // penalty; penalize busy full-corner ad graphics at 1.2x.
            // Score >=0.55 means the learned bug is present on this frame.
            const float excessClutter = std::max(0.0F, clutter - 0.30F);
            const float score = std::clamp(recall - (excessClutter * 1.20F),
                                           0.0F, 1.0F);
            if (score >= 0.55F)
                ++highLogoCount;
        }

        // A reliable station bug stays locked on for >=58% of all frames.
        // Transient lower-thirds (~30-35%) and faint cursive bugs (~50-55%,
        // which vary slightly across GPU scalers) fall back to bug-less mode.
        if (highLogoCount < (N * 58) / 100)
        {
            if (!quiet)
            {
                LOG(VB_COMMFLAG, LOG_INFO, LOC +
                    QString("Rejecting transient corner %1 mask "
                            "(only %2% persistent)")
                    .arg(c).arg((highLogoCount * 100) / N));
            }
            continue;
        }

        if (highLogoCount > bestHighLogoCount ||
            (highLogoCount == bestHighLogoCount && maskBits > bestMaskCount))
        {
            bestHighLogoCount = highLogoCount;
            bestMaskCount     = maskBits;
            bestMask          = mask;
            bestCorner        = c;
        }
    }

    if (bestCorner < 0)
        return;

    const int base = bestCorner * 36;
    const float bgCells = static_cast<float>(std::max(1, 288 - bestMaskCount));
    for (size_t i = 0; i < N; ++i)
    {
        int maskHits = 0;
        int clutterHits = 0;
        for (int byteIdx = 0; byteIdx < 36; ++byteIdx)
        {
            const uint8_t edges = m_samples[i].cornerEdgeBits[base + byteIdx];
            const uint8_t m     = bestMask[byteIdx];
            maskHits    += __builtin_popcount(static_cast<unsigned int>(edges & m));
            clutterHits += __builtin_popcount(static_cast<unsigned int>(edges & ~m));
        }
        const float recall  = static_cast<float>(maskHits) /
                              static_cast<float>(bestMaskCount);
        const float clutter = static_cast<float>(clutterHits) / bgCells;
        const float excessClutter = std::max(0.0F, clutter - 0.30F);
        m_samples[i].logoScore = std::clamp(recall -
                                            (excessClutter * 1.20F),
                                            0.0F, 1.0F);
    }

    m_hasLearnedBug = true;
    const size_t persistPct = (bestHighLogoCount * 100) / N;

    // Flag sparse bugs (<16 edge cells) as weak so unbookended breaks get
    // capped at conf=0.82 and routed to Stage 2. (persistPct < 58 is already
    // rejected above, kept here as a defensive guard.)
    m_weakBug = (bestMaskCount < 16 || persistPct < 58);

    if (!quiet)
    {
        LOG(VB_COMMFLAG, LOG_INFO, LOC +
            QString("Learned spatial bug mask in corner %1 "
                    "(%2 active edge cells, %3% persistent)")
            .arg(bestCorner).arg(bestMaskCount).arg(persistPct));
    }
}

size_t Stage1Analyzer::snapBoundary(size_t approxIdx, size_t searchRadius,
                                    bool isStart) const
{
    const size_t N = m_samples.size();
    if (N == 0)
        return 0;

    const size_t lo = (approxIdx > searchRadius)
                      ? (approxIdx - searchRadius)
                      : 0;
    const size_t hi = std::min(N - 1, approxIdx + searchRadius);

    size_t bestIdx = approxIdx;
    float bestWeight = -1.0F;

    for (size_t i = lo; i <= hi; ++i)
    {
        const auto &s = m_samples[i];

        // Limited-range YUV black sits at luma ~16: <18.5 is a true black
        // fade (+1.60), <25.0 is a near-black dip (+0.70). Digital silence
        // (<-65 dB) adds +0.85; a quiet audio dip (<-50 dB) adds +0.35.
        float w = s.cutProb;
        if (s.lumaMean < 18.5F)
            w += 1.60F;
        else if (s.lumaMean < 25.0F)
            w += 0.70F;

        if (s.audioRmsDb < -65.0F)
            w += 0.85F;
        else if (s.audioRmsDb < -50.0F)
            w += 0.35F;

        // Slight distance penalty keeps the snap near approxIdx; on break
        // ends (!isStart), ties within 0.02 prefer the later frame so
        // playback resumes after the last black frame.
        const float distPen =
            0.002F * static_cast<float>((i > approxIdx)
                                        ? (i - approxIdx)
                                        : (approxIdx - i));
        w -= distPen;

        if (w > bestWeight ||
            (std::abs(w - bestWeight) < 0.02F && !isStart && i > bestIdx))
        {
            bestWeight = w;
            bestIdx    = i;
        }
    }
    return bestIdx;
}

std::vector<CandidateBreak> Stage1Analyzer::finalize(double fps,
                                                     uint64_t totalDecodedFrames,
                                                     frm_dir_map_t &breakMap,
                                                     bool isFinal,
                                                     bool hasStage2)
{
    breakMap.clear();
    std::vector<CandidateBreak> result;
    const size_t N = m_samples.size();
    if (N < 150)
        return result;

    if (isFinal)
    {
        flushAsyncInference();
        const size_t alreadyWritten = (m_nextInferAt > kWinLen)
                                      ? (m_nextInferAt - 90)
                                      : 0;
        if (alreadyWritten < N && !m_ringRgb.empty())
        {
            const size_t valid = m_ringRgb.size() / kFrameBytes;
            const size_t winStart = N - valid;
            std::vector<uint8_t> padded(kWinLen * kFrameBytes, 0);
            std::memcpy(padded.data(), m_ringRgb.data(), m_ringRgb.size());
            const size_t fromLocal = (alreadyWritten > winStart)
                                     ? (alreadyWritten - winStart)
                                     : 0;
            inferWindow(padded, valid, winStart, fromLocal, valid);
            flushAsyncInference();
        }
    }

    if (!m_replayedFromTsv)
        computeLogoScores(!isFinal);

    const double totalSecs = m_samples.back().ptsSeconds;
    const int numSec = static_cast<int>(std::ceil(totalSecs)) + 1;
    if (numSec < 30)
        return result;

    std::vector<size_t> secFirstSample(numSec, 0);
    std::vector<int>    secCuts(numSec, 0);
    std::vector<float>  secMaxCut(numSec, 0.0F);
    std::vector<float>  secMinLuma(numSec, 255.0F);
    std::vector<float>  secMinDb(numSec, 0.0F);
    std::vector<float>  secLogo(numSec, 0.5F);
    std::vector<float>  secRating(numSec, 0.0F);
    std::vector<float>  secMad(numSec, 10.0F);

    size_t cursor = 0;
    for (int s = 0; s < numSec; ++s)
    {
        while (cursor < N && m_samples[cursor].ptsSeconds <
               static_cast<double>(s))
            ++cursor;
        secFirstSample[s] = std::min(cursor, N - 1);

        double sumL = 0.0;
        double sumR = 0.0;
        double sumM = 0.0;
        int cnt = 0;
        int cuts = 0;

        size_t j = cursor;
        while (j < N && m_samples[j].ptsSeconds < static_cast<double>(s + 1))
        {
            sumL += static_cast<double>(m_samples[j].logoScore);
            sumR += static_cast<double>(m_samples[j].ratingScore);
            sumM += static_cast<double>(m_samples[j].frameMad);
            secMaxCut[s]  = std::max(secMaxCut[s],  m_samples[j].cutProb);
            secMinLuma[s] = std::min(secMinLuma[s], m_samples[j].lumaMean);
            secMinDb[s]   = std::min(secMinDb[s],   m_samples[j].audioRmsDb);
            // Rising-edge shot cut (>=0.40 catches real cuts without
            // double-counting multi-frame dissolves).
            if (m_samples[j].cutProb >= 0.40F &&
                (j == 0 || m_samples[j - 1].cutProb < 0.40F))
            {
                ++cuts;
            }
            ++cnt;
            ++j;
        }
        if (cnt > 0)
        {
            secLogo[s]   = static_cast<float>(sumL / cnt);
            secRating[s] = static_cast<float>(sumR / cnt);
            secMad[s]    = static_cast<float>(sumM / cnt);
            secCuts[s]   = cuts;
        }
    }

    // A dark+silence act-out / pod boundary over a 2-second pair:
    //  1) Standard fade-to-black (<21 luma) with digital silence (<-65 dB),
    //  2) Deep black (<18.5 luma) with moderate audio dip (<-49 dB) + cut,
    //  3) Pure limited-range black (<17.5 luma) on a hard cut (>=0.85) when
    //     background music bridges the audio across the cut.
    auto isDarkSilenceSec = [&](int s) -> bool
    {
        if (s <= 0 || s + 1 >= numSec)
            return false;
        const float luma2 = std::min(secMinLuma[s], secMinLuma[s + 1]);
        const float db2   = std::min(secMinDb[s],   secMinDb[s + 1]);
        const float cut2  = std::max(secMaxCut[s],  secMaxCut[s + 1]);
        return (luma2 < 21.0F && db2 < -65.0F) ||
            (luma2 < 18.5F && db2 < -49.0F && cut2 >= 0.40F) ||
            (luma2 < 17.5F && cut2 >= 0.85F);
    };

    // Broader pod/spot transition detector that also catches hot-switched ads
    // lacking a black frame. Require a deeper audio dip (-58 dB vs -47 dB)
    // when no bug is learned so normal action cuts are not misclassified.
    auto isPodTransitionSec = [&](int s) -> bool
    {
        if (s <= 0 || s >= numSec)
            return false;
        const float db2 = (s + 1 < numSec)
                          ? std::min(secMinDb[s], secMinDb[s + 1])
                          : secMinDb[s];
        const float dipThresh = m_hasLearnedBug ? -47.0F : -58.0F;
        const bool cutWithDip = (secMaxCut[s] >= 0.80F) && (db2 < dipThresh);
        const bool medCutMute = (secMaxCut[s] >= 0.45F) && (db2 < -60.0F);
        return isDarkSilenceSec(s) || cutWithDip || medCutMute;
    };

    std::vector<float> adProb(numSec, 0.0F);
    for (int s = 0; s < numSec; ++s)
    {
        const int w0 = std::max(0, s - 10);
        const int w1 = std::min(numSec - 1, s + 10);
        const double winDur = std::max(1, w1 - w0 + 1);

        int winCuts = 0;
        int winTrans = 0;
        double sumLogo = 0.0;
        double sumMad  = 0.0;
        for (int k = w0; k <= w1; ++k)
        {
            winCuts  += secCuts[k];
            winTrans += isPodTransitionSec(k) ? 1 : 0;
            sumLogo  += static_cast<double>(secLogo[k]);
            sumMad   += static_cast<double>(secMad[k]);
        }

        const double cutRate  = winCuts / winDur;
        const double meanLogo = sumLogo / winDur;
        const double meanMad  = sumMad  / winDur;

        // 21-second sliding window smooths over single slow shots
        // inside a pod.  Typical commercials cut every 2-4s
        // (>=0.24-0.38 cuts/s) with the bug off (<0.30); scripted
        // drama/news averages <0.12 cuts/s with bug >0.58.  Without a
        // learned bug, rely more heavily on cut cadence alone.
        float score = 0.0F;
        if (m_hasLearnedBug)
        {
            if (meanLogo < 0.30)      score += 0.50F;
            else if (meanLogo < 0.45) score += 0.25F;
            else if (meanLogo > 0.58) score -= 0.60F;

            if (cutRate >= 0.38)      score += 0.35F;
            else if (cutRate >= 0.24) score += 0.18F;
            else if (cutRate < 0.12)  score -= 0.25F;
        }
        else
        {
            if (cutRate >= 0.36)      score += 0.55F;
            else if (cutRate >= 0.24) score += 0.30F;
            else if (cutRate < 0.14)  score -= 0.35F;
        }

        // 15s/30s spot boundaries inside a pod create clusters of transitions.
        if (winTrans >= 2)        score += 0.25F;
        else if (winTrans == 1)   score += 0.10F;

        // Only count low-motion static end-cards as ad evidence when
        // a learned station bug has explicitly turned OFF; without a
        // learned bug, meanMad < 1.2 is simply a calm dialogue or
        // studio shot!
        if (m_hasLearnedBug && meanLogo < 0.35 && meanMad < 1.2)
            score += 0.45F;

        adProb[s] = score;
    }

    struct SecSpan { int s0; int s1; };
    std::vector<SecSpan> spans;
    int inStart = -1;
    // Low positive threshold (>0.12) captures full span edges; weak false
    // spans are filtered out later by minAvgScore and duration checks.
    for (int s = 0; s < numSec; ++s)
    {
        if (adProb[s] > 0.12F)
        {
            if (inStart < 0) inStart = s;
        }
        else if (inStart >= 0)
        {
            spans.push_back({inStart, s});
            inStart = -1;
        }
    }
    if (inStart >= 0)
        spans.push_back({inStart, numSec - 1});

    std::vector<SecSpan> merged;
    merged.reserve(spans.size());
    for (const auto &sp : spans)
    {
        bool canBridge = false;
        if (!merged.empty())
        {
            const int gap = sp.s0 - merged.back().s1;
            const int tot = sp.s1 - merged.back().s0;

            // Bridge gaps <=42s (e.g. one slow 30s spot + transition) within
            // a normal <=380s pod, unless a learned bug stayed solidly locked
            // on (>=10s) with calm show pacing (<0.30 cuts/s).
            if (gap <= 42 && tot <= 380)
            {
                bool calmBugShow = false;
                if (m_hasLearnedBug && gap >= 10)
                {
                    int bugRun = 0;
                    int maxBugRun = 0;
                    int gapCuts = 0;
                    for (int k = merged.back().s1; k < sp.s0; ++k)
                    {
                        gapCuts += secCuts[k];
                        if (secLogo[k] > 0.58F)
                            maxBugRun = std::max(maxBugRun, ++bugRun);
                        else
                            bugRun = 0;
                    }
                    const double gapRate = gapCuts / std::max(1.0, double(gap));
                    calmBugShow = (maxBugRun >= 10 && gapRate < 0.30);
                }
                canBridge = !calmBugShow;
            }
            else if (gap <= 75 && tot <= 350)
            {
                // Bridge a 45-75s spot/promo inside a pod unless a learned bug
                // stayed locked on (>0.58 for >=6s) with calm show pacing
                // (<0.34 cuts/s), or bug-less pacing dropped below 0.12 cuts/s.
                int bugRun = 0;
                bool bugLocked = false;
                int gapCuts = 0;
                for (int k = merged.back().s1; k < sp.s0; ++k)
                {
                    gapCuts += secCuts[k];
                    if (m_hasLearnedBug && secLogo[k] > 0.58F)
                    {
                        if (++bugRun >= 6)
                            bugLocked = true;
                    }
                    else
                    {
                        bugRun = 0;
                    }
                }
                const double gapRate = gapCuts / std::max(1.0, double(gap));
                bool blocked = bugLocked && (gap > 65 || gapRate < 0.34 ||
                                              tot > 360);
                if (!m_hasLearnedBug && gapRate < 0.12)
                    blocked = true;
                canBridge = !blocked;
            }
        }

        if (canBridge)
            merged.back().s1 = sp.s1;
        else
            merged.push_back(sp);
    }

    // If a recording starts mid-break or during the previous program, the
    // station bug often first locks on (>0.60 for >=8s) between 20s..220s;
    // seed a pre-roll candidate [0..firstBugSec] so Step 3 can refine it.
    if (m_hasLearnedBug)
    {
        int firstBugSec = -1;
        int runLen = 0;
        for (int s = 5; s < std::min(numSec - 5, 220); ++s)
        {
            if (secLogo[s] > 0.60F)
            {
                if (++runLen >= 8)
                {
                    firstBugSec = s - 7;
                    break;
                }
            }
            else
            {
                runLen = 0;
            }
        }
        if (firstBugSec >= 20)
        {
            while (!merged.empty() && merged.front().s1 <= firstBugSec + 15)
                merged.erase(merged.begin());
            if (merged.empty() || merged.front().s0 > firstBugSec)
                merged.insert(merged.begin(), {0, firstBugSec});
        }
    }

    const double sampleHz = (N - 1) / std::max(1.0, totalSecs);
    const auto   snapRad  = static_cast<size_t>(4.0 * sampleHz);

    for (size_t idx = 0; idx < merged.size(); ++idx)
    {
        auto sp                   = merged[idx];
        const int origS0          = sp.s0;
        const int origS1          = sp.s1;
        const bool isPreRollCand  = (sp.s0 <= 15);
        const bool isPostRollCand = isFinal && (sp.s1 >= numSec - 35);
        bool confirmedPreRoll     = false;
        int scoreStart            = -1;

        // 1) Strip window-smoothing smear & brief dark-shot dips
        // while station bug is still ON
        if (m_hasLearnedBug)
        {
            if (!isPreRollCand)
            {
                int lastLogoOn = -1;
                const int lim = std::min(sp.s1 - 30, sp.s0 + 80);
                for (int k = sp.s0; k + 2 <= lim; ++k)
                {
                    if (secLogo[k] > 0.55F && secLogo[k + 1] >
                        0.55F && secLogo[k + 2] > 0.55F)
                    {
                        bool darkEntryBefore = false;
                        int offAfterEntry = 0;
                        for (int m = std::max(1, sp.s0 - 3); m < k; ++m)
                        {
                            if (isDarkSilenceSec(m))
                                darkEntryBefore = true;
                            if (darkEntryBefore && secLogo[m] < 0.25F)
                                ++offAfterEntry;
                        }
                        if (!darkEntryBefore || offAfterEntry < 8)
                            lastLogoOn = k + 2;
                    }
                }
                if (lastLogoOn >= sp.s0)
                    sp.s0 = lastLogoOn + 1;
            }
            if (!isPostRollCand)
            {
                int firstLogoOn = -1;
                const int lim = std::max(sp.s0 + 30, sp.s1 - 45);
                for (int k = sp.s1; k - 2 >= lim; --k)
                {
                    if (secLogo[k] > 0.55F &&
                        secLogo[k - 1] > 0.55F && secLogo[k - 2] > 0.55F)
                    {
                        // Verify this isn't a brief 5-10s network
                        // bumper inside the pod followed by >=12s of
                        // bug-off commercials before a dark+silence
                        // exit (e.g. 976..985s before 1016.1s).
                        int offAfter = 0;
                        bool darkExitAfter = false;
                        for (int m = k + 1;
                             m <= std::min(numSec - 2, sp.s1 + 5); ++m)
                        {
                            if (secLogo[m] < 0.25F)
                                ++offAfter;
                            if (offAfter >= 12 && isDarkSilenceSec(m))
                                darkExitAfter = true;
                        }
                        if (!darkExitAfter)
                            firstLogoOn = k - 2;
                    }
                }
                if (firstLogoOn >= 0 && firstLogoOn <= sp.s1)
                    sp.s1 = firstLogoOn - 1;
            }
        }

        // 1B) Extend sp.s1 up to +50s (+65s bug-less) if a slow trailing spot
        // ended the span early, stopping if the bug returns for 3s (unless a
        // deep black+silence + TV rating-badge show return sits further ahead)
        // or total pod length exceeds 320s. Never extend past a dark+silence
        // fade already followed by a TV rating badge; if baseS1 was already
        // dark+silence, require genuine commercial pacing (and logo-off when
        // learned) so resumed show scenes are not swallowed.
        if (!isPreRollCand && !isPostRollCand &&
            (!isDarkSilenceSec(sp.s1) || (sp.s1 - sp.s0) < 245))
        {
            const int baseS1 = sp.s1;
            const bool baseIsDark = isDarkSilenceSec(baseS1);
            const int maxExt = std::min(numSec - 5,
                                        baseS1 + (m_hasLearnedBug ? 50 : 65));

            auto hasRatingAfter = [&](int edgeSec) -> bool
            {
                int ratSec = 0;
                const int ratHi = std::min(numSec - 1, edgeSec + 15);
                for (int r = edgeSec + 1; r <= ratHi; ++r)
                {
                    if (secRating[r] >= 0.65F)
                        ++ratSec;
                }
                return ratSec >= 3;
            };

            auto hasRatingReturnAhead = [&](int fromSec) -> bool
            {
                for (int k = fromSec + 1; k <= maxExt; ++k)
                {
                    const float l2 = std::min(secMinLuma[k], secMinLuma[k + 1]);
                    const float d2 = std::min(secMinDb[k],   secMinDb[k + 1]);
                    if (l2 >= 18.5F || d2 >= -75.0F)
                        continue;

                    if (hasRatingAfter(k))
                        return true;
                }
                return false;
            };

            if (!(baseIsDark && hasRatingAfter(baseS1)))
            {
                for (int cand = baseS1 + 1; cand <= maxExt; ++cand)
                {
                    if (m_hasLearnedBug && cand + 2 < numSec &&
                        secLogo[cand] > 0.55F && secLogo[cand + 1] > 0.55F &&
                        secLogo[cand + 2] > 0.55F &&
                        !hasRatingReturnAhead(cand))
                    {
                        break;
                    }
                    if (isDarkSilenceSec(cand) && (cand - sp.s0) <= 320)
                    {
                        int extCuts = 0;
                        double extLogoSum = 0.0;
                        for (int k = baseS1 + 1; k < cand; ++k)
                        {
                            extCuts    += secCuts[k];
                            extLogoSum += static_cast<double>(secLogo[k]);
                        }
                        const double extDur =
                            std::max(1.0, static_cast<double>(cand - baseS1));
                        const double extRate = extCuts / extDur;
                        const double extLogo = extLogoSum / extDur;
                        const bool looksLikeAds =
                            m_hasLearnedBug
                            ? (extLogo < 0.25 && extRate >= 0.28)
                            : (extRate >= 0.30);

                        if (!baseIsDark || looksLikeAds)
                        {
                            sp.s1 = cand;
                            if (hasRatingAfter(cand))
                                break;
                        }
                    }
                }
            }
        }

        // 1D) Prepend leading bug-on in-house promos (14..160s before sp.s0,
        // total <=285s) that start after a deep black+silence act-out
        // (<=17.5 luma, <=-70 dB) and keep fast promo pacing (>=0.36 cuts/s)
        // after calmer preceding show content (<0.30 cuts/s or bug >=0.55).
        if (m_hasLearnedBug && !isPreRollCand && !isPostRollCand &&
            (sp.s1 - sp.s0) < 225)
        {
            const int lookBackLo = std::max(15, sp.s0 - 160);
            const int lookBackHi = sp.s0 - 14;
            for (int cand = lookBackLo; cand <= lookBackHi; ++cand)
            {
                if (!isDarkSilenceSec(cand) || (sp.s1 - cand) > 285)
                    continue;
                const float cLuma2 =
                    std::min(secMinLuma[cand], secMinLuma[cand + 1]);
                const float cDb2   =
                    std::min(secMinDb[cand],   secMinDb[cand + 1]);
                if (cLuma2 > 17.5F || cDb2 > -70.0F)
                    continue;

                int promoCuts = 0;
                for (int k = cand + 1; k < sp.s0; ++k)
                    promoCuts += secCuts[k];
                const double promoDur  = std::max(1, sp.s0 - 1 - cand);
                const double promoRate = promoCuts / promoDur;

                int prevShowCuts = 0;
                double prevLogoSum = 0.0;
                const int prevLo = std::max(1, cand - 22);
                for (int k = prevLo; k < cand - 1; ++k)
                {
                    prevShowCuts += secCuts[k];
                    prevLogoSum  += static_cast<double>(secLogo[k]);
                }
                const double prevDur  = std::max(1, cand - 1 - prevLo);
                const double prevRate = prevShowCuts / prevDur;
                const double prevLogo = prevLogoSum / prevDur;

                if (promoRate >= 0.36 && (prevRate < 0.30 || prevLogo >= 0.55))
                {
                    scoreStart = sp.s0; // Score adProb on the bug-off commercial body
                    sp.s0      = cand;
                    break;
                }
            }
        }

        // 2) Advance start past early pre-break bug fade-out
        //    (including post-roll!): Start at sp.s0 - 2 so
        //    transitions right on the bug-off frame (e.g. Break 4)
        //    aren't skipped!
        if (!isPreRollCand && scoreStart < 0)
        {
            const int minRem  = isPostRollCand ? 10 : 45;
            const int search0 = std::max(1, sp.s0 - 3);
            const int nonPostCap = isDarkSilenceSec(sp.s0) ? 58 : 150;
            const int advCap  = isPostRollCand ? 360 : nonPostCap;
            const int maxAdv  = std::min(sp.s1 - minRem, sp.s0 + advCap);

            // A) Find the earliest dark+silence boundary that isn't
            // followed by calm show scenes
            int darkStart = -1;
            float darkScore = 0.0F;
            for (int cand = search0; cand <= maxAdv; ++cand)
            {
                if (!isDarkSilenceSec(cand))
                    continue;

                const float luma2 = (cand + 1 < numSec)
                                        ? std::min(secMinLuma[cand],
                                                   secMinLuma[cand + 1])
                                        : secMinLuma[cand];
                const float db2   = (cand + 1 < numSec)
                                        ? std::min(secMinDb[cand],
                                                   secMinDb[cand + 1])
                                        : secMinDb[cand];
                // Deep black (<17.0 luma) + near-total silence (<-80 dB mid,
                // <-68 dB post-roll) marks an unmistakable act-out fade.
                const bool unmistakableActOut =
                    (luma2 < 17.0F && db2 < (isPostRollCand
                                             ? -68.0F
                                             : -80.0F));

                // Never skip >15s forward across rapid-cut ads/promos
                // already in progress, unless the pre-fade segment
                // was a dark show scene (<38 luma, where the bug
                // washed out) or post-roll!
                if (cand - sp.s0 > 15)
                {
                    int preCuts = 0;
                    double sumMinLuma = 0.0;
                    double sumPreLogo = 0.0;
                    double sumPreMad  = 0.0;
                    for (int k = sp.s0 + 1; k < cand; ++k)
                    {
                        preCuts    += secCuts[k];
                        sumMinLuma += static_cast<double>(secMinLuma[k]);
                        sumPreLogo += static_cast<double>(secLogo[k]);
                        sumPreMad  += static_cast<double>(secMad[k]);
                    }
                    const double preDur =
                        std::max(1.0, double(cand - 1 - sp.s0));
                    const double avgPreLuma = sumMinLuma / preDur;
                    const double avgPreLogo = sumPreLogo / preDur;
                    const double avgPreMad  = sumPreMad  / preDur;

                    // Bug off (<0.20) + active motion (>=2.5 MAD) means ads
                    // are already running, so do not advance past them.
                    const bool alreadyInAds =
                        m_hasLearnedBug && !isPostRollCand &&
                        avgPreLogo < 0.20 && avgPreMad >= 2.5;

                    const bool allowActOutScan =
                        !alreadyInAds &&
                        unmistakableActOut && !isDarkSilenceSec(sp.s0) &&
                        (isPostRollCand ||
                         (darkStart < 0 && cand - sp.s0 <= 55 &&
                          (sp.s1 - cand) >= 180) ||
                         (avgPreLuma < 38.0 && cand - sp.s0 <= 65) ||
                         ((sp.s1 - sp.s0) > 320 && cand - sp.s0 <= 90));

                    // Stop advancing if >15s of rapid-cut (>=0.38 cuts/s)
                    // content precedes cand, unless allowActOutScan permits
                    // skipping a washed-out dark scene (<38 luma) or long span.
                    if (!allowActOutScan && (preCuts / preDur) >= 0.38)
                        break;
                }

                const float sc = ((24.0F - luma2) * 0.20F) +
                                 ((-55.0F - db2) * 0.05F);

                bool calmShowBetween = false;
                if (darkStart > 0 && cand - darkStart >= 35)
                {
                    int midCuts = 0;
                    double sumMidLogo = 0.0;
                    for (int k = darkStart + 2; k < cand - 1; ++k)
                    {
                        midCuts += secCuts[k];
                        sumMidLogo += static_cast<double>(secLogo[k]);
                    }
                    const double dur = std::max(1, cand - darkStart - 3);

                    // If we have a learned bug and it stayed OFF
                    // (<0.25) between darkStart and cand, that
                    // stretch is slow commercials, NOT the show
                    // (unless dark night scene <38 luma washed out
                    // bug)!
                    double sumMidLuma = 0.0;
                    for (int k = darkStart + 2; k < cand - 1; ++k)
                        sumMidLuma += static_cast<double>(secMinLuma[k]);
                    const bool bugPresentOrDark =
                        !m_hasLearnedBug ||
                        ((sumMidLogo / dur) >= 0.25) ||
                        ((sumMidLuma / dur) < 38.0) ||
                        ((sp.s1 - darkStart) > 320);
                    calmShowBetween = bugPresentOrDark &&
                                      ((midCuts / dur) < 0.28);
                }

                if (darkStart < 0 || calmShowBetween ||
                    (cand - darkStart <= 12 && sc > darkScore + 0.60F))
                {
                    darkStart = cand;
                    darkScore = sc;
                }
            }

            // B) Check if Spot #1 entered via a zero-black-frame hard
            // cut 15s/30s/45s before darkStart. Require real
            // commercial motion (meanMad >= 3.5 and no static
            // studio/chyron hold) so a washed-out bug on a still news
            // shot doesn't get mistaken for a leading spot.
            int chosenStart = darkStart;
            if (darkStart > 0)
            {
                for (int cand = search0; cand <= darkStart - 14; ++cand)
                {
                    if (!isPodTransitionSec(cand))
                        continue;
                    const int spotLen = darkStart - cand;
                    const bool isStdSpot = (spotLen >= 14 && spotLen <= 16) ||
                                           (spotLen >= 29 && spotLen <= 31) ||
                                           (spotLen >= 44 && spotLen <= 46);
                    if (!isStdSpot)
                        continue;

                    int spotCuts = 0;
                    double spotLogo = 0.0;
                    double spotMad  = 0.0;
                    bool hasStaticHold = false;
                    for (int k = cand + 1; k < darkStart; ++k)
                    {
                        spotCuts += secCuts[k];
                        spotLogo += static_cast<double>(secLogo[k]);
                        spotMad  += static_cast<double>(secMad[k]);
                        if (secMad[k] < 0.60F)
                            hasStaticHold = true;
                    }
                    const double dur = std::max(1, spotLen - 1);
                    if (!hasStaticHold &&
                        (spotMad / dur) >= 3.5 &&
                        (spotLogo / dur) < 0.08 &&
                        (spotCuts / dur) >= 0.24)
                    {
                        chosenStart = cand;
                        break;
                    }
                }
            }
            else
            {
                for (int cand = search0; cand <= maxAdv; ++cand)
                {
                    if (isPodTransitionSec(cand))
                    {
                        chosenStart = cand;
                        break;
                    }
                }
            }

            if (chosenStart > 0)
                sp.s0 = chosenStart;
        }

        // 3) Rewind end past delayed post-break bug fade-in (up to
        // 90s, or cold-open at EOF), unless mid-roll sp.s1 is already a
        // clean black+silence return fade with no earlier dark fade!
        {
            const bool endAlreadyDark =
                !isPreRollCand && !isPostRollCand &&
                (isDarkSilenceSec(sp.s1) ||
                 isDarkSilenceSec(std::max(1, sp.s1 - 1)));
            const int backCap = isPostRollCand ? 175 : 90;
            const int maxBack = isPreRollCand
                                ? (sp.s1 - 15)
                                : std::min(backCap, sp.s1 - sp.s0 - 12);
            const int minBack = isPostRollCand ? 60 : 4;
            for (int back = maxBack; back >= minBack; --back)
            {
                const int cand = sp.s1 - back;
                if (endAlreadyDark && !isDarkSilenceSec(cand))
                    continue;
                if (cand <= 0)
                    continue;

                const float candDbCheck = (cand + 1 < numSec)
                                          ? std::min(secMinDb[cand],
                                                     secMinDb[cand + 1])
                                          : secMinDb[cand];
                const bool podTrans = isPodTransitionSec(cand);
                const bool softHotSwitch =
                    !podTrans && !isPreRollCand && !isPostRollCand &&
                    !endAlreadyDark && secMaxCut[cand] >= 0.70F &&
                    secMinLuma[cand] < 26.0F && candDbCheck < -45.0F;
                if (!podTrans && !softHotSwitch)
                    continue;

                int tailDarkTrans = 0;
                int tailCuts      = 0;
                int ratingSec     = 0;
                int tailLogoOn    = 0;
                float maxRating   = 0.0F;
                for (int k = cand + 4; k < sp.s1; ++k)
                {
                    if (isDarkSilenceSec(k) && !isDarkSilenceSec(k - 1))
                        ++tailDarkTrans;
                    tailCuts += secCuts[k];
                    if (m_hasLearnedBug && secLogo[k] > 0.55F)
                        ++tailLogoOn;
                    if (k <= cand + 20)
                    {
                        if (secRating[k] >= 0.48F) ++ratingSec;
                        maxRating = std::max(maxRating, secRating[k]);
                    }
                }
                const double tailDur  = std::max(1, back - 4);
                const double tailRate = tailCuts / tailDur;
                const float candLuma2 = (cand + 1 < numSec)
                                        ? std::min(secMinLuma[cand],
                                                   secMinLuma[cand + 1])
                                        : secMinLuma[cand];
                const float candDb2   = (cand + 1 < numSec)
                                        ? std::min(secMinDb[cand],
                                                   secMinDb[cand + 1])
                                        : secMinDb[cand];
                const bool deepShowStart =
                    (isPreRollCand || isPostRollCand) &&
                    (candLuma2 < 19.0F) && (candDb2 < -80.0F);

                // Promos for other shows also display TV-PG/TV-14 rating
                // badges! Only trust a rating badge (or fast post-fade
                // cuts) if the learned station bug comes back ON, or if
                // cut pacing is calm show dialogue (< 0.28 cuts/s).
                const bool bugConfirmsShow =
                    !m_hasLearnedBug || (tailLogoOn >= 3);
                const double darkTailRate = bugConfirmsShow ? 0.55 : 0.30;
                const double maxTailRate = isDarkSilenceSec(cand)
                                           ? darkTailRate
                                           : 0.28;
                const bool allowRateRewind =
                    softHotSwitch
                    ? (tailRate < 0.22)
                    : ((isDarkSilenceSec(cand) || bugConfirmsShow ||
                        back <= 15) &&
                       (tailRate < maxTailRate));
                const bool deepDarkFade =
                    (candLuma2 < 18.5F) && (candDb2 < -75.0F);
                const bool ratingConfirmsShow =
                    maxRating >= 0.65F &&
                    (m_hasLearnedBug
                     ? ((ratingSec >= 3 && tailLogoOn >= 3 && tailRate < 0.45) ||
                        (deepDarkFade && tailRate < 0.45 &&
                         (ratingSec >= 3 || (ratingSec >= 2 && maxRating >= 0.80F))) ||
                        (isDarkSilenceSec(cand) && ratingSec >= 4 &&
                         maxRating >= 0.85F && tailRate < 0.35))
                     : (ratingSec >= 3 && tailRate < 0.28));
                const bool confirmedRecapStart =
                    isPreRollCand && deepShowStart &&
                    tailDarkTrans <= 1 && tailRate < 0.50;

                const bool allowRewind = isPostRollCand
                                         ? (deepShowStart &&
                                            tailDarkTrans == 0 &&
                                            tailRate < 0.24)
                                         : (confirmedRecapStart ||
                                            (tailDarkTrans == 0 &&
                                             (ratingConfirmsShow ||
                                              allowRateRewind ||
                                              deepShowStart)));
                if (allowRewind)
                {
                    sp.s1 = cand;
                    if (confirmedRecapStart)
                        confirmedPreRoll = true;
                    break;
                }
            }
        }

        // 3B) If a bug-less act bled into a pod (sp > 380s, or
        // !m_hasLearnedBug where either end lacks a dark+silence
        // transition), isolate the best dark+silence-bookended
        // commercial pod (110s..340s) in the vicinity.
        const bool unbookendedBugless =
            !m_hasLearnedBug &&
            (!(isDarkSilenceSec(sp.s0) ||
               isDarkSilenceSec(std::max(1, sp.s0 - 1))) ||
             !(isDarkSilenceSec(sp.s1) ||
               isDarkSilenceSec(std::max(1, sp.s1 - 1))));

        if (!isPreRollCand && !isPostRollCand &&
            ((sp.s1 - sp.s0) > 380 || unbookendedBugless))
        {
            int bestP0 = -1;
            int bestP1 = -1;
            double bestPodScore = -1.0;

            const int scanLo = std::max(1, (m_hasLearnedBug ? (sp.s0 - 3)
                                                            : (origS0 - 165)));
            const int scanHi = std::min(numSec - 2,
                                        sp.s1 + (m_hasLearnedBug ? 5 : 90));
            std::vector<int> darkPts;
            for (int k = scanLo; k <= scanHi; ++k)
            {
                if (isDarkSilenceSec(k) && !isDarkSilenceSec(k - 1))
                    darkPts.push_back(k);
            }

            for (size_t a = 0; a < darkPts.size(); ++a)
            {
                for (size_t b = a + 1; b < darkPts.size(); ++b)
                {
                    const int p0  = darkPts[a];
                    const int p1  = darkPts[b];
                    const int dur = p1 - p0;
                    if (dur < 110 || dur > 340)
                        continue;

                    int cuts = 0;
                    for (int k = p0 + 1; k < p1; ++k)
                        cuts += secCuts[k];
                    const double cutRate = static_cast<double>(cuts) / dur;
                    if (cutRate < (m_hasLearnedBug ? 0.24 : 0.25))
                        continue;

                    double sc = static_cast<double>(cuts) - (0.22 * dur);
                    if (m_hasLearnedBug && std::abs(p1 - sp.s1) <= 3)
                        sc += 5.0;
                    if (sc > bestPodScore)
                    {
                        bestPodScore = sc;
                        bestP0 = p0;
                        bestP1 = p1;
                    }
                }
            }

            if (bestP0 > 0 && bestP1 > bestP0)
            {
                if ((origS1 - origS0) >= 650)
                {
                    if (origS1 - (bestP1 + 35) >= 220)
                        merged.insert(merged.begin() + idx + 1,
                                      {bestP1 + 35, origS1});
                    if ((bestP0 - 35) - origS0 >= 220)
                        merged.insert(merged.begin() + idx + 1,
                                      {origS0, bestP0 - 35});
                }
                sp.s0 = bestP0;
                sp.s1 = bestP1;
            }
            else if (!m_hasLearnedBug) // NOLINT(readability-redundant-nested-if)
            {
                // Without Stage 2 to verify unbookended bug-less spans, drop
                // them to avoid false positives. When Stage 2 is enabled,
                // keep plausible-length spans (>= 90s) so Ollama can verify or
                // reject them.
                if (!hasStage2 || (sp.s1 - sp.s0) < 90 || (sp.s1 - sp.s0) > 380)
                    continue;
            }
        }


        // Reject false opening breaks caused by a 2-3 minute delayed
        // bug at show start if a TV-* rating badge appeared right
        // after a hot-switch transition (not a deep black+silence break!)
        if (isPreRollCand && !confirmedPreRoll && sp.s1 <= 70 &&
            !isDarkSilenceSec(sp.s1))
        {
            int postRating = 0;
            for (int k = sp.s1 + 1; k <= std::min(numSec - 1, sp.s1 + 20); ++k)
                if (secRating[k] > 0.58F) ++postRating;
            int headCuts = 0;
            for (int k = sp.s0; k < sp.s1; ++k) headCuts += secCuts[k];
            if (postRating >= 3 &&
                (headCuts / std::max(1.0, double(sp.s1 - sp.s0))) < 0.35)
                continue;
        }

        const int scS0     = (scoreStart > sp.s0 && scoreStart < sp.s1)
                             ? scoreStart
                             : sp.s0;
        const int scoreEnd = std::min(numSec - 1, sp.s1);
        double sumScore = 0.0;
        for (int k = scS0; k <= scoreEnd; ++k)
            sumScore += static_cast<double>(adProb[k]);
        const float avgScore = static_cast<float>(sumScore /
                                          std::max(1, scoreEnd - scS0 + 1));

        if (isFinal && sp.s1 >= numSec - 35)
            sp.s1 = numSec - 1;

        const double rawDur = sp.s1 - sp.s0;
        const bool isHead = (sp.s0 <= 5);
        const bool isTail = isFinal && (sp.s1 >= numSec - 5);

        // Head/tail breaks can be short (>=15s); mid-roll pods must be
        // 55s..440s (440s accommodates ~7-minute Hallmark pods while
        // rejecting full scripted acts).
        const double minDur = (isHead || isTail) ? 15.0 : 55.0;
        if (rawDur < minDur || rawDur > 440.0)
            continue;

        // Reject next-episode cold-opens at EOF (>=75s with zero ad
        // transitions & calm pacing)
        if (isTail && rawDur >= 75.0)
        {
            int eofDark = 0;
            int eofCuts = 0;
            for (int k = sp.s0 + 4; k < sp.s1; ++k)
            {
                if (isDarkSilenceSec(k)) ++eofDark;
                eofCuts += secCuts[k];
            }
            if (eofDark == 0 && (eofCuts / std::max(1.0, rawDur - 4.0)) < 0.25)
                continue;
        }

        // A 110..360s pod bookended by dark+silence on both ends is strong
        // structural evidence on its own, so it needs a much lower avgScore
        // (0.05/0.08) than an unbookended span (0.32/0.24).
        const bool bookendedDarkPod =
            !isHead && !isTail &&
            rawDur >= 110.0 && rawDur <= 360.0 &&
            (isDarkSilenceSec(sp.s0) ||
             isDarkSilenceSec(std::max(1, sp.s0 - 1))) &&
            (isDarkSilenceSec(sp.s1) ||
             isDarkSilenceSec(std::max(1, sp.s1 - 1)));

        const float bugMidMin   = bookendedDarkPod ? 0.05F : 0.32F;
        const float noBugMidMin = bookendedDarkPod ? 0.08F : 0.24F;
        const float midMinScore = m_hasLearnedBug ? bugMidMin : noBugMidMin;
        const float endMinScore = m_hasLearnedBug ? 0.18F : 0.14F;
        const float edgeOrMidMin = (isHead || isTail) ? endMinScore
                                                      : midMinScore;
        const float minAvgScore = confirmedPreRoll ? -0.50F : edgeOrMidMin;
        if (avgScore < minAvgScore)
            continue;

        const size_t sIdx = isHead
                            ? 0
                            : snapBoundary(secFirstSample[sp.s0],
                                           snapRad, true);
        const size_t eIdx = isTail
                            ? (N - 1)
                            : snapBoundary(secFirstSample[sp.s1],
                                           snapRad, false);

        if (eIdx <= sIdx)
            continue;

        CandidateBreak brk;
        brk.startFrame = isHead ? 0 : m_samples[sIdx].frameNumber;
        brk.endFrame   = (isTail && totalDecodedFrames > 0)
                         ? (totalDecodedFrames - 1)
                         : m_samples[eIdx].frameNumber;
        brk.startSecs  = isHead ? 0.0 : m_samples[sIdx].ptsSeconds;
        brk.endSecs    = m_samples[eIdx].ptsSeconds;

        // Map avgScore into [0..1] confidence (0.0 -> 0.50, 1.0 -> 1.00).
        // Cap unbookended bug-less/weak-bug pods at 0.82 so Stage2Verifier's
        // needsDeepScan() (which trusts bug-learned pods at >=0.88) verifies
        // them with Ollama instead of accepting them blindly.
        float conf = std::clamp(0.5F + (avgScore * 0.5F), 0.0F, 1.0F);
        if (!isHead && !isTail && !bookendedDarkPod &&
            (!m_hasLearnedBug || m_weakBug))
        {
            conf = std::min(conf, 0.82F);
        }
        brk.confidence = conf;
        brk.reason     = QString("dur=%1s,score=%2,bug=%3")
                         .arg(brk.endSecs - brk.startSecs, 0, 'f', 1)
                         .arg(avgScore, 0, 'f', 2)
                         .arg(m_hasLearnedBug ? "yes" : "no");

        if (!result.empty() && brk.startFrame <= result.back().endFrame + 90)
        {
            breakMap.remove(result.back().endFrame);
            result.back().endFrame = std::max(result.back().endFrame,
                                              brk.endFrame);
            result.back().endSecs  = std::max(result.back().endSecs,
                                              brk.endSecs);
            result.back().reason   = QString("dur=%1s,score=%2,bug=%3")
                .arg(result.back().endSecs - result.back().startSecs, 0, 'f', 1)
                .arg(avgScore, 0, 'f', 2)
                .arg(m_hasLearnedBug ? "yes" : "no");
            breakMap[result.back().endFrame] = MARK_COMM_END;
            continue;
        }

        result.push_back(brk);
        breakMap[brk.startFrame] = MARK_COMM_START;
        breakMap[brk.endFrame]   = MARK_COMM_END;
    }

    std::ranges::sort(result,
              [](const CandidateBreak &a, const CandidateBreak &b) {
                  return a.startFrame < b.startFrame;
              });
    if (isFinal)
    {
            int totalCuts = 0;
            for (int c : secCuts)
                totalCuts += c;
            LOG(VB_COMMFLAG, LOG_INFO, LOC +
                QString("Stage 1 diagnostic: totalSecs=%1, totalCuts=%2, "
                        "spans=%3, merged=%4")
                .arg(totalSecs, 0, 'f', 1)
                .arg(totalCuts)
                .arg(spans.size())
                .arg(merged.size()));

        LOG(VB_COMMFLAG, LOG_INFO, LOC +
            QString("Stage 1 complete (fps=%1, bugLearned=%2): %3 "
                    "candidate break(s)")
            .arg(fps, 0, 'f', 2)
            .arg(m_hasLearnedBug ? "yes" : "no")
            .arg(result.size()));

        for (size_t b = 0; b < result.size(); ++b)
        {
            const auto &brk = result[b];
            LOG(VB_COMMFLAG, LOG_INFO, LOC +
                QString("  Break #%1: %2s -> %3s (frames %4 -> %5, conf=%6, %7)")
                .arg(b + 1)
                .arg(brk.startSecs, 0, 'f', 2)
                .arg(brk.endSecs, 0, 'f', 2)
                .arg(brk.startFrame)
                .arg(brk.endFrame)
                .arg(brk.confidence, 0, 'f', 2)
                .arg(brk.reason));
        }
    }

    return result;
}

void Stage1Analyzer::dumpTelemetry(std::ostream &out,
                                   const frm_dir_map_t *breaks,
                                   [[maybe_unused]] bool verbose) const
{
    out << "frame\tpts_s\tcut_prob\tluma\tmad\taudio_db\tch\tlogo\trating\tmark\n";
    for (const auto &s : m_samples)
    {
        int mark = 0;
        if (breaks && breaks->contains(s.frameNumber))
            mark = breaks->value(s.frameNumber);
        out << s.frameNumber << '\t'
            << std::fixed << std::setprecision(3) << s.ptsSeconds << '\t'
            << std::setprecision(3) << s.cutProb << '\t'
            << std::setprecision(1) << s.lumaMean << '\t'
            << std::setprecision(2) << s.frameMad << '\t'
            << std::setprecision(1) << s.audioRmsDb << '\t'
            << s.audioChans << '\t'
            << std::setprecision(2) << s.logoScore << '\t'
            << std::setprecision(2) << s.ratingScore << '\t'
            << mark << '\n';
    }
    out << std::flush;
}

double Stage1Analyzer::inferredFps() const
{
    if (m_samples.size() < 2 || m_samples.back().ptsSeconds <= 1.0)
        return 29.97;
    return static_cast<double>(m_samples.back().frameNumber) /
        m_samples.back().ptsSeconds;
}

bool Stage1Analyzer::loadTelemetry(const QString &tsvPath)
{
    QFile f(tsvPath);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        LOG(VB_COMMFLAG, LOG_ERR, LOC +
            QString("Failed to open telemetry file '%1'").arg(tsvPath));
        return false;
    }

    m_samples.clear();
    m_ringRgb.clear();
    m_hasLearnedBug   = false;
    m_weakBug         = false;
    m_replayedFromTsv = true;

    QTextStream in(&f);
    double maxLogo = 0.0;
    size_t highLogoCount = 0;
    while (!in.atEnd())
    {
        const QString line = in.readLine().trimmed();
        if (line.isEmpty() || !line[0].isDigit())
            continue; // Skips mythcommflag header banners & column header row

        const QStringList cols = line.split('\t');
        if (cols.size() < 8)
            continue;

        SampleTelemetry t;
        t.frameNumber = cols[0].toULongLong();
        t.ptsSeconds  = cols[1].toDouble();
        t.cutProb     = cols[2].toFloat();
        t.lumaMean    = cols[3].toFloat();
        t.frameMad    = cols[4].toFloat();
        t.audioRmsDb  = cols[5].toFloat();
        t.audioChans  = cols[6].toInt();
        t.logoScore   = cols[7].toFloat();
        // Support both 9-column (older TSV) and 10-column (with
        // ratingScore) files
        if (cols.size() >= 10)
            t.ratingScore = cols[8].toFloat();

        maxLogo = std::max(maxLogo, static_cast<double>(t.logoScore));
        if (t.logoScore >= 0.55F)
            ++highLogoCount;

        // If --outputfile appended multiple runs, keep the latest run!
        if (!m_samples.empty() && t.frameNumber <= m_samples.back().frameNumber)
        {
            m_samples.clear();
            maxLogo = static_cast<double>(t.logoScore);
            highLogoCount = (t.logoScore >= 0.55F) ? 1 : 0;
        }

        m_samples.push_back(t);
    }

    // Match computeLogoScores(): require >=58% persistence so faint or
    // borderline bugs fall back cleanly to bug-less mode.
    m_hasLearnedBug = (maxLogo > 0.65) &&
                      (highLogoCount >= (m_samples.size() * 58) / 100);
    m_weakBug       = m_hasLearnedBug &&
                      (highLogoCount < (m_samples.size() * 58) / 100);

    if (!m_hasLearnedBug && maxLogo > 0.65)
    {
        for (auto &s : m_samples)
            s.logoScore = 0.5F;
    }
    LOG(VB_COMMFLAG, LOG_INFO, LOC +
        QString("Loaded %1 telemetry samples from '%2' (bug=%3)")
            .arg(m_samples.size())
            .arg(tsvPath, m_hasLearnedBug ? "yes" : "no"));
    return !m_samples.empty();
}
