#include "Stage2Verifier.h"

// C++ headers
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <thread>

// Qt headers
#include <QBuffer>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLockFile>
#include <QMap>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QStringList>
#include <QTimer>
#include <QUrl>

// MythTV headers
#include "libmythbase/mythlogging.h"
#include "libmythtv/io/mythmediabuffer.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
}

#define LOC QString("Stage2Verifier: ")

namespace {
constexpr int kTileW  = 480;
constexpr int kTileH  = 270;
constexpr int kLabelH = 16;
constexpr int kCols   = 2;
constexpr int kRows   = 2;
constexpr int kTiles  = kCols * kRows; // 480x270 + 16px header = 960x572 jpg.
constexpr int kPlaneCount = 4;
constexpr int kGlyphCols  = 5;
} // namespace

class Stage2Verifier::RandomAccessGrabber
{
  public:
    RandomAccessGrabber() = default;
    ~RandomAccessGrabber() { close(); }

    RandomAccessGrabber(const RandomAccessGrabber&) = delete;
    RandomAccessGrabber& operator=(const RandomAccessGrabber&) = delete;

    bool open(const QString &filename)
    {
        close();
        if (filename.startsWith("myth://", Qt::CaseInsensitive))
        {
            m_mediaBuf = MythMediaBuffer::Create(filename, false, false);
            if (!m_mediaBuf || !m_mediaBuf->IsOpen())
            {
                close();
                return false;
            }
            constexpr int kAvioSize = 65536;

            m_avioBuf = static_cast<uint8_t *>(av_malloc(kAvioSize));
            if (!m_avioBuf)
            {
                close();
                return false;
            }

            m_avioCtx = avio_alloc_context(m_avioBuf, kAvioSize, 0, m_mediaBuf,
                                           &RandomAccessGrabber::readPacket,
                                           nullptr,
                                           &RandomAccessGrabber::seekPacket);
            if (!m_avioCtx)
            {
                av_freep(reinterpret_cast<void*>(&m_avioBuf));
                close();
                return false;
            }
            m_fmtCtx = avformat_alloc_context();
            if (!m_fmtCtx)
            {
                close();
                return false;
            }
            m_fmtCtx->pb     = m_avioCtx;
            m_fmtCtx->flags |= AVFMT_FLAG_CUSTOM_IO;
        }

        const QByteArray utf8 = filename.toUtf8();
        if (avformat_open_input(&m_fmtCtx, utf8.constData(),
                                nullptr, nullptr) < 0)
        {
            close();
            return false;
        }
        if (avformat_find_stream_info(m_fmtCtx, nullptr) < 0)
        {
            close();
            return false;
        }

        const AVCodec *vCodec = nullptr;
        m_videoStream = av_find_best_stream(m_fmtCtx, AVMEDIA_TYPE_VIDEO, -1,
                                            -1, &vCodec, 0);
        if (m_videoStream < 0 || !vCodec)
        {
            close();
            return false;
        }

        AVStream *vs = m_fmtCtx->streams[m_videoStream];
        m_vDecCtx = avcodec_alloc_context3(vCodec);
        avcodec_parameters_to_context(m_vDecCtx, vs->codecpar);
        m_vDecCtx->thread_count = 2;

        if (avcodec_open2(m_vDecCtx, vCodec, nullptr) < 0)
        {
            close();
            return false;
        }

        if (vs->start_time != AV_NOPTS_VALUE)
            m_startPts = vs->start_time;
        else if (m_fmtCtx->start_time != AV_NOPTS_VALUE)
            m_startPts = av_rescale_q(m_fmtCtx->start_time,
                                      AV_TIME_BASE_Q, vs->time_base);
        return true;
    }

    void close()
    {
        if (m_swsCtx)
        {
            sws_freeContext(m_swsCtx);
            m_swsCtx = nullptr;
        }
        if (m_vDecCtx)
            avcodec_free_context(&m_vDecCtx);
        if (m_fmtCtx)
            avformat_close_input(&m_fmtCtx);
        if (m_avioCtx)
        {
            av_freep(reinterpret_cast<void*>(&m_avioCtx->buffer));
            avio_context_free(&m_avioCtx);
            m_avioBuf = nullptr;
        }
        delete m_mediaBuf;
        m_mediaBuf    = nullptr;
        m_videoStream = -1;
        m_startPts    = 0;
    }

    QImage grabAtSeconds(double targetSecs,
                         int outW = kTileW,
                         int outH = kTileH)
    {
        if (!m_fmtCtx || !m_vDecCtx || m_videoStream < 0)
            return {};

        targetSecs = std::max(0.0, targetSecs);
        AVStream *vs = m_fmtCtx->streams[m_videoStream];
        const double tb = av_q2d(vs->time_base);
        const int64_t targetPts = m_startPts +
                                  static_cast<int64_t>(std::llround(targetSecs /
                                                    std::max(1e-6, tb)));

        av_seek_frame(m_fmtCtx, m_videoStream, targetPts, AVSEEK_FLAG_BACKWARD);
        avcodec_flush_buffers(m_vDecCtx);

        AVPacket *pkt   = av_packet_alloc();
        AVFrame  *frame = av_frame_alloc();
        AVFrame  *best  = av_frame_alloc();

        bool haveBest   = false;
        int  decoded    = 0;
        int64_t bestPts = AV_NOPTS_VALUE;

        const double estFps = (vs->avg_frame_rate.num > 0 &&
                               vs->avg_frame_rate.den > 0)
                              ? av_q2d(vs->avg_frame_rate)
                              : 30.0;
        const int maxDecode =
            std::clamp(static_cast<int>(std::llround(15.0 * estFps)),
                       360, 1800);

        while (decoded < maxDecode && av_read_frame(m_fmtCtx, pkt) >= 0)
        {
            if (pkt->stream_index == m_videoStream &&
                avcodec_send_packet(m_vDecCtx, pkt) >= 0)
            {
                while (avcodec_receive_frame(m_vDecCtx, frame) >= 0)
                {
                    ++decoded;
                    av_frame_unref(best);
                    av_frame_ref(best, frame);
                    haveBest = true;

                    const int64_t pts =
                        (frame->best_effort_timestamp != AV_NOPTS_VALUE)
                        ? frame->best_effort_timestamp
                        : targetPts;
                    bestPts = pts;
                    av_frame_unref(frame);
                    if (pts >= targetPts)
                    {
                        decoded = 9999;
                        break;
                    }
                }
            }
            av_packet_unref(pkt);
        }

        if (haveBest && bestPts != AV_NOPTS_VALUE)
        {
            const double errSec = (bestPts - targetPts) * tb;
            if (errSec < -1.5)
            {
                LOG(VB_COMMFLAG, LOG_WARNING, LOC +
                    QString("grabAtSeconds(%1s) undershot by %2s")
                    .arg(targetSecs, 0, 'f', 1)
                    .arg(-errSec, 0, 'f', 1));
            }
        }

        QImage img;
        if (haveBest && best->width > 0 && best->height > 0)
        {
            m_swsCtx = sws_getCachedContext(m_swsCtx, best->width, best->height,
                                      static_cast<AVPixelFormat>(best->format),
                                            outW, outH, AV_PIX_FMT_RGB24,
                                            SWS_BILINEAR, nullptr,
                                            nullptr, nullptr);

            if (m_swsCtx)
            {
                img = QImage(outW, outH, QImage::Format_RGB888);
                std::array<uint8_t *, kPlaneCount> dstData {
                    img.bits(), nullptr, nullptr, nullptr,};
                std::array<int, kPlaneCount> dstLines {
                    static_cast<int>(img.bytesPerLine()), 0, 0, 0,};
                sws_scale(m_swsCtx, best->data, best->linesize, 0,
                          best->height, dstData.data(), dstLines.data());
            }
        }

        av_frame_free(&best);
        av_frame_free(&frame);
        av_packet_free(&pkt);
        return img;
    }

  private:
    static int readPacket(void *opaque, uint8_t *buf, int bufSize)
    {
        auto *mb = static_cast<MythMediaBuffer *>(opaque);
        if (!mb)
            return AVERROR_EOF;
        const int n = mb->Read(buf, bufSize);
        return (n > 0) ? n : AVERROR_EOF;
    }

    static int64_t seekPacket(void *opaque, int64_t offset, int whence)
    {
        auto *mb = static_cast<MythMediaBuffer *>(opaque);
        if (!mb)
            return -1;
        if (whence == AVSEEK_SIZE)
            return mb->GetRealFileSize();
        return mb->Seek(offset, whence & ~AVSEEK_FORCE);
    }

    MythMediaBuffer *m_mediaBuf    {nullptr};
    AVIOContext     *m_avioCtx     {nullptr};
    uint8_t         *m_avioBuf     {nullptr};
    AVFormatContext *m_fmtCtx      {nullptr};
    AVCodecContext  *m_vDecCtx     {nullptr};
    SwsContext      *m_swsCtx      {nullptr};
    int              m_videoStream {-1};
    int64_t          m_startPts    {0};
};

namespace {
void drawTinyLabel(QImage &img, int x0, int y0,
                   const QString &text, int tileW = kTileW)
{
    struct Glyph { char ch; std::array<uint8_t, kGlyphCols> cols; };
    static constexpr std::array<Glyph, 18> kFont = {{
        {'0', {0x3E, 0x51, 0x49, 0x45, 0x3E}},
        {'1', {0x00, 0x42, 0x7F, 0x40, 0x00}},
        {'2', {0x42, 0x61, 0x51, 0x49, 0x46}},
        {'3', {0x21, 0x41, 0x45, 0x4B, 0x31}},
        {'4', {0x18, 0x14, 0x12, 0x7F, 0x10}},
        {'5', {0x27, 0x45, 0x45, 0x45, 0x39}},
        {'6', {0x3C, 0x4A, 0x49, 0x49, 0x30}},
        {'7', {0x01, 0x71, 0x09, 0x05, 0x03}},
        {'8', {0x36, 0x49, 0x49, 0x49, 0x36}},
        {'9', {0x06, 0x49, 0x49, 0x29, 0x1E}},
        {'#', {0x14, 0x7F, 0x14, 0x7F, 0x14}},
        {'+', {0x08, 0x08, 0x3E, 0x08, 0x08}},
        {'-', {0x08, 0x08, 0x08, 0x08, 0x08}},
        {':', {0x00, 0x36, 0x36, 0x00, 0x00}},
        {'s', {0x48, 0x54, 0x54, 0x54, 0x20}},
        {'(', {0x00, 0x1C, 0x22, 0x41, 0x00}},
        {')', {0x00, 0x41, 0x22, 0x1C, 0x00}},
        {' ', {0x00, 0x00, 0x00, 0x00, 0x00}},
    },};

    const QByteArray ascii = text.toLatin1();
    const int labelW = (static_cast<int>(ascii.size()) * 6) + 8;
    const int boxW   = std::min(tileW - 8, labelW);
    for (int y = y0; y < y0 + 13 && y < img.height(); ++y)
    {
        uint8_t *row = img.scanLine(y);
        for (ptrdiff_t x = x0; x < x0 + boxW && x < img.width(); ++x)
        {
            uint8_t *dst = row + (x * 3);
            std::fill_n(dst, 3, uint8_t{0});
        }
    }

    ptrdiff_t cx = x0 + 4;
    for (char ch : ascii)
    {
        if (cx + 5 >= x0 + boxW)
            break;
        for (const auto &g : kFont)
        {
            if (g.ch != ch)
                continue;
            for (int col = 0; col < kGlyphCols; ++col)
            {
                const uint8_t bits = g.cols.at(static_cast<size_t>(col));
                for (int r = 0; r < 7; ++r)
                {
                    if ((bits >> r) & 1U)
                    {
                        uint8_t *px = img.scanLine(y0 + 3 + r) +
                                      ((cx + col) * 3);
                        std::fill_n(px, 3, uint8_t{255});
                    }
                }
            }
            break;
        }
        cx += 6;
    }
}
} // namespace

// Check +/-1.5s around a boundary for a true black+silence fade.
// Limited-range YUV black sits near 16 (<19.5 allows slight compression
// lift); <-62 dB filters out quiet room tone while catching digital mute.
bool Stage2Verifier::isDeepBlackSilence(double sec,
                                        const std::vector<SampleTelemetry> &tel)
{
    if (tel.empty())
        return false;
    auto it = std::ranges::lower_bound(tel, sec - 1.5, {},
                                       &SampleTelemetry::ptsSeconds);

    float minLuma = 255.0F;
    float minDb   = 0.0F;
    while (it != tel.end() && it->ptsSeconds <= sec + 1.5)
    {
        minLuma = std::min(minLuma, it->lumaMean);
        minDb   = std::min(minDb,   it->audioRmsDb);
        ++it;
    }
    return (minLuma < 19.5F && minDb < -62.0F);
}

bool Stage2Verifier::needsDeepScan(const CandidateBreak &brk,
                                   double totalSecs,
                                   bool hasLearnedBug,
                                   const std::vector<SampleTelemetry> &tel,
                                   float confNoLogo,
                                   float confBookended,
                                   float confUnbookended)
{
    const double dur  = brk.endSecs - brk.startSecs;
    const bool isHead = (brk.startSecs <= 5.0);
    const bool isTail = (totalSecs > 60.0) && (brk.endSecs >= totalSecs - 10.0);
    const bool crispBoth = isDeepBlackSilence(brk.startSecs, tel) &&
                           isDeepBlackSilence(brk.endSecs, tel);

    // Without a learned bug, trust Stage 1 only when BOTH edges have
    // crisp black+silence fades, confidence >=confNoLogo, and normal
    // pod length (60..340s).
    if (!hasLearnedBug)
    {
        return !crispBoth || brk.confidence < confNoLogo ||
            dur < 60.0 || dur > 340.0;
    }

    // With a learned bug, strongly confirmed pods (conf
    // >=confUnbookended, up to 7-min Hallmark breaks) skip Stage 2
    // even without black+silence bookends.
    if (brk.confidence >= confUnbookended && dur <= 420.0 &&
        (dur >= 60.0 || isHead || isTail))
    {
        return false;
    }

    // Moderate bug-learned pods (confBookended..confUnbookended) still skip
    // Stage 2 if bookended by black+silence (or anchored at file start/end);
    // anything below confBookended or outside 60..420s gets scanned.
    if (brk.confidence < confBookended || dur > 420.0 ||
        (dur < 60.0 && !isHead && !isTail))
    {
        return true;
    }

    const bool startOk = isHead || isDeepBlackSilence(brk.startSecs, tel);
    const bool endOk   = isTail || isDeepBlackSilence(brk.endSecs, tel);
    if (!startOk || !endOk)
        return true;

    return false;
}

QByteArray
  Stage2Verifier::buildContactSheetJpeg(const std::vector<QImage> &tiles,
                                        const std::vector<QString> &labels,
                                        int cols,
                                        int rows)
{
    const int nTiles  = std::max(1, static_cast<int>(tiles.size()));
    const int useCols = std::max(1, cols);
    const int useRows = std::clamp((nTiles + useCols - 1) / useCols,
                                   1, std::max(1, rows));

    int tileW = kTileW;
    int tileH = kTileH;
    for (const auto &t : tiles)
    {
        if (!t.isNull() && t.width() > 0 && t.height() > 0)
        {
            tileW = t.width();
            tileH = t.height();
            break;
        }
    }
    const int cellH = kLabelH + tileH;

    QImage sheet(useCols * tileW, useRows * cellH, QImage::Format_RGB888);
    sheet.fill(Qt::black);

    const int maxCells = useRows * useCols;
    QPainter painter(&sheet);
    for (int i = 0; i < maxCells && i < nTiles; ++i)
    {
        const int x0 = (i % useCols) * tileW;
        const int y0 = (i / useCols) * cellH;
        const QImage &tile = tiles.at(static_cast<size_t>(i));
        if (!tile.isNull())
            painter.drawImage(x0, y0 + kLabelH, tile);

        painter.setPen(QColor(65, 65, 65));
        painter.drawRect(x0, y0, tileW - 1, cellH - 1);
    }
    painter.end();

    const int nLabels = static_cast<int>(labels.size());
    for (int i = 0; i < maxCells && i < nLabels; ++i)
    {
        const int x0 = (i % useCols) * tileW;
        const int y0 = (i / useCols) * cellH;
        drawTinyLabel(sheet, x0 + 4, y0 + 2,
                      labels.at(static_cast<size_t>(i)), tileW);
    }

    QByteArray jpegBytes;
    QBuffer buf(&jpegBytes);
    buf.open(QIODevice::WriteOnly);
    sheet.save(&buf, "JPG", 84);
    return jpegBytes;
}

size_t Stage2Verifier::snapSecondsToTelemetry(double targetSecs,
                                              double maxRadiusSecs,
                                              bool isStart,
                                 const std::vector<SampleTelemetry> &telemetry)
{
    const size_t N = telemetry.size();
    auto centerIt = std::ranges::lower_bound(telemetry, targetSecs, {},
                                             &SampleTelemetry::ptsSeconds);
    const size_t centerIdx = (centerIt == telemetry.end())
                         ? (N - 1)
                         : static_cast<size_t>(std::distance(telemetry.begin(),
                                                             centerIt));

    size_t bestIdx   = centerIdx;
    float bestWeight = -10.0F;

    for (size_t i = 0; i < N; ++i)
    {
        const double dt = std::abs(telemetry[i].ptsSeconds - targetSecs);
        if (dt > maxRadiusSecs)
            continue;

        // Match Stage1Analyzer::snapBoundary(): strongly prefer true black
        // (<18.5 luma, +1.50) and digital silence (<-65 dB, +0.85), with
        // smaller bonuses for near-black (<25.0) and audio dips (<-50 dB).
        // Distance penalty (0.08/s) keeps snaps local; on break ends, ties
        // within 0.02 prefer the later frame so playback resumes cleanly.
        const auto &s = telemetry[i];
        float w = s.cutProb;

        if (s.lumaMean < 18.5F)      w += 1.50F;
        else if (s.lumaMean < 25.0F) w += 0.65F;

        if (s.audioRmsDb < -65.0F)      w += 0.85F;
        else if (s.audioRmsDb < -50.0F) w += 0.35F;

        w -= static_cast<float>(0.08 * dt);
        if (w > bestWeight ||
            (std::abs(w - bestWeight) < 0.02F && !isStart && i > bestIdx))
        {
            bestWeight = w;
            bestIdx    = i;
        }
    }
    return bestIdx;
}

bool Stage2Verifier::queryOllamaJson(const Config &cfg, const QString &prompt,
                                     const QByteArray &jpegBytes,
                                     const QJsonObject &schema,
                                     QJsonObject &outResult,
                                     const std::function<bool()> &shouldStop,
                                     bool think)
{
    QLockFile hostLock(QDir::tempPath() + "/mythcommflag-ollama.lock");
    hostLock.setStaleLockTime(cfg.requestTimeout + 60000);

    while (!hostLock.tryLock(500))
    {
        if (shouldStop && shouldStop())
            return false;
    }

    QString base = cfg.endpointUrl.trimmed();
    while (base.endsWith('/'))
        base.chop(1);
    const QUrl url(base + "/api/chat");

    QJsonObject msg;
    msg["role"]    = QStringLiteral("user");
    msg["content"] = prompt;
    msg["images"]  = QJsonArray{QString::fromLatin1(jpegBytes.toBase64())};

    QJsonObject opts;
    opts["num_ctx"]     = think ? 8192 : 4096;
    opts["num_predict"] = think ? 4096 : 1024;
    opts["temperature"] = 0.0;

    QJsonObject payload;
    payload["model"]    = cfg.modelName.trimmed();
    payload["stream"]   = false;
    payload["think"]    = think;
    payload["options"]  = opts;
    payload["format"]   = schema;
    payload["messages"] = QJsonArray{msg};

    QNetworkAccessManager nam;
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader,
                  QStringLiteral("application/json"));
    req.setTransferTimeout(cfg.requestTimeout);

    QEventLoop loop;
    QTimer pollTimer;
    QElapsedTimer reqTimer;

    pollTimer.setInterval(250ms);
    reqTimer.start();

    QNetworkReply *reply = nam.post(req,
                                    QJsonDocument(payload)
                                    .toJson(QJsonDocument::Compact));

    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QObject::connect(&pollTimer, &QTimer::timeout, &loop, [&] {
        if (shouldStop && shouldStop())
            reply->abort();
    });
    pollTimer.start();
    loop.exec();
    pollTimer.stop();

    bool ok = false;
    if (reply->error() == QNetworkReply::NoError)
    {
        const QByteArray raw = reply->readAll();
        const QJsonDocument outer = QJsonDocument::fromJson(raw);
        const QString content = outer.object()
                                     .value("message").toObject()
                                     .value("content").toString().trimmed();
        const QJsonDocument inner = QJsonDocument::fromJson(content.toUtf8());
        if (inner.isObject())
        {
            outResult = inner.object();
            LOG(VB_COMMFLAG, LOG_DEBUG, LOC +
                QString("Ollama (%1) replied in %2 ms")
                .arg(cfg.modelName.trimmed())
                .arg(reqTimer.elapsed()));
            ok = true;
        }
        else
        {
            LOG(VB_COMMFLAG, LOG_WARNING, LOC +
                QString("Ollama returned non-JSON: %1").arg(content.left(160)));
        }
    }
    else
    {
        LOG(VB_COMMFLAG, LOG_WARNING, LOC +
            QString("Ollama request to '%1' failed: %2")
            .arg(url.toString(), reply->errorString()));
    }

    reply->deleteLater();
    if (cfg.interCallMs > 0 && !(shouldStop && shouldStop()))
        std::this_thread::sleep_for(std::chrono::milliseconds(cfg.interCallMs));

    hostLock.unlock();
    return ok;
}

namespace {
struct SubBlock
{
    double s0      {0.0};
    double s1      {0.0};
    double midSec  {0.0};
    float  meanLogo{0.5F};
    bool   isAd    {false};
};

QString fmtClock(double sec)
{
    const int tot = std::max(0, static_cast<int>(std::round(sec)));
    return QString("%1:%2")
        .arg(tot / 60)
        .arg(tot % 60, 2, 10, QChar('0'));
}

// Slice a suspicious window [w0..w1] at Stage 1's natural shot/fade boundaries
// into ~15s..35s atomic sub-blocks so Ollama can classify each block cleanly.
std::vector<SubBlock> buildSubBlocks(double w0, double w1,
                                     const std::vector<SampleTelemetry> &tel)
{
    std::vector<double> cuts {w0};
    double lastCut = w0;

    auto it = std::ranges::lower_bound(tel, w0 + 8.0, {},
                                       &SampleTelemetry::ptsSeconds);

    for (; it != tel.end() && it->ptsSeconds <= w1 - 8.0; ++it)
    {
        // Enforce a 10s minimum block length so rapid ad cuts don't flood
        // Ollama with tiny tiles; force a split at 20s max so long calm
        // shots still get sampled regularly.
        const double gap = it->ptsSeconds - lastCut;
        if (gap < 10.0)
            continue;

        const bool darkDip = (it->lumaMean < 21.0F && it->audioRmsDb < -56.0F);
        const bool hardCut = (it->cutProb >= 0.65F && it->audioRmsDb < -46.0F);
        const bool longCut = (gap >= 15.0 && it->cutProb >= 0.50F);
        const bool maxCap  = (gap >= 20.0);

        if (darkDip || hardCut || longCut || maxCap)
        {
            cuts.push_back(it->ptsSeconds);
            lastCut = it->ptsSeconds;
        }
    }
    cuts.push_back(w1);

    std::vector<SubBlock> blocks;
    blocks.reserve(cuts.size() - 1);
    for (size_t i = 0; i + 1 < cuts.size(); ++i)
    {
        const double a = cuts[i];
        const double b = cuts[i + 1];

        // Drop slivers (<6s) left over at the tail of a scan window.
        if (b - a < 6.0)
            continue;

        // Pick the brightest non-cut (cutProb < 0.35) frame in the middle
        // 50% of [a..b] so the VLM sees clear scene content, not a fade.
        const double m0 = a + (0.25 * (b - a));
        const double m1 = a + (0.75 * (b - a));
        double bestSec  = 0.5 * (a + b);
        float  bestLuma = -1.0F;
        double logoSum  = 0.0;
        int    logoCnt  = 0;

        auto sit = std::ranges::lower_bound(tel, a, {},
                                            &SampleTelemetry::ptsSeconds);
        for (; sit != tel.end() && sit->ptsSeconds <= b; ++sit)
        {
            logoSum += static_cast<double>(sit->logoScore);
            ++logoCnt;
            if (sit->ptsSeconds >= m0 && sit->ptsSeconds <= m1 &&
                sit->cutProb < 0.35F && sit->lumaMean > bestLuma)
            {
                bestLuma = sit->lumaMean;
                bestSec  = sit->ptsSeconds;
            }
        }

        SubBlock blk;
        blk.s0       = a;
        blk.s1       = b;
        blk.midSec   = bestSec;
        blk.meanLogo = (logoCnt > 0)
                       ? static_cast<float>(logoSum / logoCnt)
                       : 0.5F;
        blocks.push_back(blk);
    }
    return blocks;
}

QJsonObject makeTileSchema(int maxTiles)
{
    return QJsonDocument::fromJson(QString(R"({
        "type": "object",
        "properties": {
            "tiles": {
                "type": "array",
                "items": {
                    "type": "object",
                    "properties": {
                        "frame": {
                            "type": "integer",
                            "minimum": 1,
                            "maximum": %1
                        },
                        "observation": { "type": "string" },
                        "type": {
                            "type": "string",
                            "enum": ["ad", "program"]
                        }
                    },
                    "required": ["frame", "observation", "type"]
                }
            }
        },
        "required": ["tiles"]
    })").arg(std::max(1, maxTiles)).toUtf8()).object();
}

// Parse per-tile classifications: +1 = ad, -1 = program, 0 = unknown.
std::vector<int> parseTileTypes(const QJsonObject &resp, size_t count)
{
    std::vector<int> result(count, 0);
    const QJsonArray arr = resp.value("tiles").toArray();
    for (const auto &v : arr)
    {
        const QJsonObject obj = v.toObject();
        const int fIdx = obj.value("frame").toInt(0);
        if (fIdx < 1 || static_cast<size_t>(fIdx) > count)
            continue;
        const QString typ = obj.value("type").toString().trimmed();
        if (typ.compare(QLatin1String("ad"), Qt::CaseInsensitive) == 0)
            result[static_cast<size_t>(fIdx - 1)] = 1;
        else if (typ.compare(QLatin1String("program"),
                             Qt::CaseInsensitive) == 0)
            result[static_cast<size_t>(fIdx - 1)] = -1;
    }
    return result;
}

// Find the 1-based tile index of the first post-transition tile
// (program->ad when isStart=true, ad->program when isStart=false),
// or 0 if no clear transition exists.
int findTransitionTile(const std::vector<int> &tileClass,
                       bool isStart,
                       int edgeMargin)
{
    const int n = static_cast<int>(tileClass.size());
    const int leftWant  = isStart ? -1 :  1;
    const int rightWant = isStart ?  1 : -1;

    int classified = 0;
    for (int c : tileClass)
    {
        if (c != 0)
            ++classified;
    }

    // Require at least 4 classified tiles (and edgeMargin per side) so a
    // single misclassified frame on a zoom sheet cannot invent a transition.
    if (classified < std::max(4, edgeMargin * 2))
        return 0;

    int bestSplit   = 0;
    int bestScore   = -1;
    double bestDist = 1e9;
    const double mid = 0.5 * static_cast<double>(n);

    for (int split = edgeMargin; split <= n - edgeMargin; ++split)
    {
        int leftOk  = 0;
        int rightOk = 0;
        for (int i = 0; i < split; ++i)
        {
            if (tileClass[static_cast<size_t>(i)] == leftWant)
                ++leftOk;
        }
        for (int i = split; i < n; ++i)
        {
            if (tileClass[static_cast<size_t>(i)] == rightWant)
                ++rightOk;
        }
        if (leftOk < edgeMargin || rightOk < edgeMargin)
            continue;

        const int score = leftOk + rightOk;
        const double dist = std::abs(static_cast<double>(split) - mid);
        if (score > bestScore || (score == bestScore && dist < bestDist))
        {
            bestScore = score;
            bestSplit = split;
            bestDist  = dist;
        }
    }

    // Require >=75% agreement (3/4 of classified tiles) with the step
    // function; ties prefer the split closest to the sheet midpoint.
    if (bestSplit > 0 && (bestScore * 4) >= (classified * 3))
        return bestSplit + 1;

    // Unanimous 1-tile edge fallback: when edgeMargin > 1 and all tiles are
    // classified with zero contradictions (e.g. [ad, program x 7] on a break
    // end), accept the clean 1-tile boundary.
    if (edgeMargin > 1 && n >= 6 && classified == n)
    {
        auto allMatch = [&](int from, int to, int want) {
            for (int i = from; i < to; ++i)
            {
                if (tileClass[static_cast<size_t>(i)] != want)
                    return false;
            }
            return true;
        };

        if (tileClass[0] == leftWant && allMatch(1, n, rightWant))
            return 2; // transition between tile #1 and tile #2

        // For break ends, skip pushing the boundary later on a single tile.
        if (isStart && allMatch(0, n - 1, leftWant) &&
            tileClass[static_cast<size_t>(n - 1)] == rightWant)
        {
            return n; // transition between tile #(n-1) and tile #n
        }
    }

    return 0;
}

struct PromptTemplates
{
    int     tileCount       {kTiles}; // max grid tiles per sheet (1..25)
    int     zoomTileCount   {8};      // zoom tiles per edge sheet (4..25)
    double  stepSecs        {5.0};    // seconds between zoom tiles (0.5..30.0)
    bool    think           {false};  // enable native thinking for reasoning VLMs
    float   confNoLogo      {0.72F};  // bug-less confidence threshold (0..1.01)
    float   confBookended   {0.67F};  // bug-learned bookended threshold (0..1.01)
    float   confUnbookended {0.88F};  // bug-learned unbookended threshold (0..1.01)
    QString gridPrompt;
    QString breakStartPrompt;
    QString breakEndPrompt;
};

PromptTemplates loadPromptTemplates(const QString &iniPath)
{
    PromptTemplates tpl;
    tpl.gridPrompt =
        QStringLiteral(
            "This {grid_layout} contact sheet shows {tile_count} chronological "
            "TV frames (#1 to #{tile_count}). Inspect EACH tile "
            "(#1..#{tile_count}) in order, checking all corners for overlays. "
            "Output an entry in tiles with frame (1..{tile_count}), a brief "
            "observation (under 10 words noting corner overlays), and type "
            "('ad' or 'program'):\n"
            "- ad: commercials, product/drug/service ads, brand logos, "
            "QR codes, price/phone/URL overlays, full-screen promos/trailers "
            "for other shows (day/time text, premiere dates, promo title "
            "cards), station IDs, or sponsorship bumpers.\n"
            "- program: ONLY the main TV program itself (typically carrying "
            "the channel's translucent corner network bug) and black "
            "transition frames carrying that network bug. In-show teases and "
            "banners -- including top \"COMING UP\" banners, lower-third "
            "tickers, or bottom title overlays on a live news/program scene "
            "-- are still 'program' (only full-screen promos/title cards are "
            "'ad').");
    tpl.breakStartPrompt =
        QStringLiteral(
            "This {zoom_layout} contact sheet shows {zoom_tile_count} "
            "sequential TV frames (#1 to #{zoom_tile_count}, {step_secs}s "
            "apart) around a commercial break START. Earlier tiles show the "
            "main TV program; later tiles show commercials, promos, or "
            "bumpers. Inspect EACH tile (#1..#{zoom_tile_count}) in order and "
            "output an entry in tiles with frame, a brief observation (under "
            "10 words noting corner overlays), and type ('ad' or 'program'):\n"
            "- ad: commercials, product/brand ads, QR codes, station IDs, "
            "sponsorship bumpers, or full-screen promos/trailers for other "
            "shows.\n"
            "- program: the main TV program itself (typically with the "
            "channel's translucent corner network bug). In-show teases and "
            "banners -- including top \"COMING UP\" banners, lower-third "
            "tickers, or bottom title overlays on a live news/program scene "
            "-- are still 'program' (only full-screen promos/title cards are "
            "'ad').");
    tpl.breakEndPrompt =
        QStringLiteral(
            "This {zoom_layout} contact sheet shows {zoom_tile_count} "
            "sequential TV frames (#1 to #{zoom_tile_count}, {step_secs}s "
            "apart) around a commercial break END. Earlier tiles show "
            "commercials, promos, or bumpers; later tiles resume the main TV "
            "program. Inspect EACH tile (#1..#{zoom_tile_count}) in order and "
            "output an entry in tiles with frame, a brief observation (under "
            "10 words noting corner overlays), and type ('ad' or 'program'):\n"
            "- ad: commercials, product/brand ads, QR codes, station IDs, "
            "sponsorship bumpers, or full-screen promos/trailers for other "
            "shows.\n"
            "- program: the resumed main TV program (typically with the "
            "channel's translucent corner network bug). In-show teases and "
            "banners -- including top \"COMING UP\" banners, lower-third "
            "tickers, or bottom title overlays on a live news/program scene "
            "-- are still 'program' (only full-screen promos/title cards are "
            "'ad').");

    const QString path = iniPath.trimmed();
    if (path.isEmpty())
        return tpl;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        LOG(VB_COMMFLAG, LOG_WARNING, LOC +
            QString("Unable to open Ollama prompt INI '%1'; "
                    "using built-in prompts.").arg(path));
        return tpl;
    }

    QMap<QString, QString> entries;
    QString section;
    QString curKey;
    QStringList curLines;
    bool inMultiline = false;

    while (!file.atEnd())
    {
        const QString rawLine = QString::fromUtf8(file.readLine());
        if (inMultiline)
        {
            if (rawLine.trimmed().endsWith(QLatin1String(R"(""")")))
            {
                const int endPos = rawLine.lastIndexOf(QLatin1String(R"(""")"));
                if (endPos > 0)
                    curLines.append(rawLine.left(endPos));
                entries[curKey] = curLines.join('\n').trimmed();
                inMultiline = false;
                curKey.clear();
                curLines.clear();
            }
            else
            {
                QString lineNoCr = rawLine;
                if (lineNoCr.endsWith('\n'))
                    lineNoCr.chop(1);
                if (lineNoCr.endsWith('\r'))
                    lineNoCr.chop(1);
                curLines.append(lineNoCr);
            }
            continue;
        }

        const QString line = rawLine.trimmed();
        if (line.isEmpty() || line.startsWith(';') || line.startsWith('#'))
            continue;

        if (line.startsWith('[') && line.endsWith(']'))
        {
            section = line.mid(1, line.size() - 2).trimmed().toLower();
            continue;
        }

        const int eq = line.indexOf('=');
        if (eq <= 0)
            continue;

        const QString key = line.left(eq).trimmed().toLower();
        const QString fullKey =
            section.isEmpty() ? key : (section + "." + key);
        QString val = line.mid(eq + 1).trimmed();

        if (val.startsWith(QLatin1String(R"(""")")))
        {
            val = val.mid(3);
            if (val.endsWith(QLatin1String(R"(""")")) && val.size() >= 3)
            {
                entries[fullKey] = val.left(val.size() - 3).trimmed();
            }
            else
            {
                curKey = fullKey;
                curLines.clear();
                if (!val.isEmpty())
                    curLines.append(val);
                inMultiline = true;
            }
        }
        else
        {
            if ((val.startsWith('"') && val.endsWith('"')) ||
                (val.startsWith('\'') && val.endsWith('\'')))
            {
                val = val.mid(1, val.size() - 2);
            }
            val.replace(QLatin1String("\\n"), QLatin1String("\n"));
            entries[fullKey] = val;
        }
    }

    auto pick = [&](const QString &k, QString &target) {
        const QString v =
            entries.value("stage2." + k, entries.value(k)).trimmed();
        if (!v.isEmpty())
            target = v;
    };

    auto parseScalarStr = [&](const QString &k) -> QString {
        QString v = entries.value("stage2." + k, entries.value(k));
        const int semi = v.indexOf(';');
        if (semi >= 0)
            v = v.left(semi);
        const int hash = v.indexOf('#');
        if (hash >= 0)
            v = v.left(hash);
        return v.trimmed();
    };

    const QString tcStr = parseScalarStr("tile_count");
    if (!tcStr.isEmpty())
    {
        bool ok = false;
        const int val = tcStr.toInt(&ok);
        if (ok && val >= 1 && val <= 25)
        {
            tpl.tileCount = val;
        }
        else
        {
            LOG(VB_COMMFLAG, LOG_WARNING, LOC +
                QString("Ignoring invalid tile_count='%1' in '%2' "
                        "(expected integer 1..25)")
                .arg(tcStr, path));
        }
    }

    const QString zcStr = parseScalarStr("zoom_tile_count");
    if (!zcStr.isEmpty())
    {
        bool ok = false;
        const int val = zcStr.toInt(&ok);
        if (ok && val >= 4 && val <= 25)
        {
            tpl.zoomTileCount = val;
        }
        else
        {
            LOG(VB_COMMFLAG, LOG_WARNING, LOC +
                QString("Ignoring invalid zoom_tile_count='%1' in '%2' "
                        "(expected integer 4..25)")
                .arg(zcStr, path));
        }
    }

    const QString ssStr = parseScalarStr("step_secs");
    if (!ssStr.isEmpty())
    {
        bool ok = false;
        const double val = ssStr.toDouble(&ok);
        if (ok && val >= 0.5 && val <= 30.0)
        {
            tpl.stepSecs = val;
        }
        else
        {
            LOG(VB_COMMFLAG, LOG_WARNING, LOC +
                QString("Ignoring invalid step_secs='%1' in '%2' "
                        "(expected 0.5..30.0)")
                .arg(ssStr, path));
        }
    }

    const QString thStr = parseScalarStr("think").toLower();
    if (!thStr.isEmpty())
    {
        if (thStr == "true" || thStr == "1" || thStr == "yes")
        {
            tpl.think = true;
        }
        else if (thStr == "false" || thStr == "0" || thStr == "no")
        {
            tpl.think = false;
        }
        else
        {
            LOG(VB_COMMFLAG, LOG_WARNING, LOC +
                QString("Ignoring invalid think='%1' in '%2' "
                        "(expected true/false)")
                .arg(thStr, path));
        }
    }

    auto parseConfPct = [&](const QString &k, float &target) -> bool {
        const QString s = parseScalarStr(k);
        if (s.isEmpty())
            return false;
        bool ok = false;
        const double val = s.toDouble(&ok);
        if (ok && val >= 0.0 && val <= 100.0)
        {
            target = (val >= 100.0) ? 1.01F
                                    : static_cast<float>(val / 100.0);
            return true;
        }
        LOG(VB_COMMFLAG, LOG_WARNING, LOC +
            QString("Ignoring invalid %1='%2' in '%3' (expected 0..100)")
            .arg(k, s, path));
        return false;
    };

    float maxConf = -1.0F;
    if (parseConfPct("stage1_max_confidence", maxConf))
    {
        tpl.confNoLogo      = maxConf;
        tpl.confBookended   = maxConf;
        tpl.confUnbookended = maxConf;
    }
    parseConfPct("stage1_conf_nologo",      tpl.confNoLogo);
    parseConfPct("stage1_conf_bookended",   tpl.confBookended);
    parseConfPct("stage1_conf_unbookended", tpl.confUnbookended);

    pick("grid_prompt", tpl.gridPrompt);
    pick("break_start_prompt", tpl.breakStartPrompt);
    pick("break_end_prompt", tpl.breakEndPrompt);

    auto pctDisp = [](float f) {
        return std::min(100, static_cast<int>(std::lround(f * 100.0F)));
    };
    LOG(VB_COMMFLAG, LOG_INFO, LOC +
        QString("Loaded Stage 2 config from '%1' "
                "(tile_count=%2, zoom_tile_count=%3, step_secs=%4, think=%5, "
                "conf=%6/%7/%8%)")
        .arg(path)
        .arg(tpl.tileCount)
        .arg(tpl.zoomTileCount)
        .arg(tpl.stepSecs, 0, 'g', 4)
        .arg(tpl.think ? "on" : "off")
        .arg(pctDisp(tpl.confNoLogo))
        .arg(pctDisp(tpl.confBookended))
        .arg(pctDisp(tpl.confUnbookended)));
    return tpl;
}
} // namespace

bool Stage2Verifier::verify(const QString &inputUrl,
                            const Config &cfg,
                            [[maybe_unused]]double fps,
                            uint64_t totalDecodedFrames,
                            bool hasLearnedBug,
                            const std::vector<SampleTelemetry> &telemetry,
                            std::vector<CandidateBreak> &candidates,
                            frm_dir_map_t &breakMap,
                            const std::function<bool()> &shouldStop,
                            const std::function<void(const QString&)> &statusCb)
{
    if (telemetry.empty())
        return true;

    const PromptTemplates prompts =
        loadPromptTemplates(cfg.promptConfigFile);
    const double totalSecs = telemetry.back().ptsSeconds;

    const int gridTiles = prompts.tileCount;
    const int gridCols =
        std::max(1, static_cast<int>(std::ceil(std::sqrt(gridTiles))));
    const int gridRows = (gridTiles + gridCols - 1) / gridCols;
    const int gridTileW = (gridCols <= 2) ? 480 : 320;
    const int gridTileH = (gridCols <= 2) ? 270 : 180;

    RandomAccessGrabber grabber;
    bool grabberOpen = false;
    auto ensureGrabberOpen = [&]() -> bool {
        if (grabberOpen)
            return true;
        if (!grabber.open(inputUrl))
        {
            LOG(VB_COMMFLAG, LOG_WARNING, LOC +
                "Unable to reopen stream for Stage 2; keeping Stage 1 breaks.");
            return false;
        }
        grabberOpen = true;
        return true;
    };

    int netFailures = 0;
    int sheetSeq    = 0;

    // Stage 1.5 safety-net: probe long uncovered stretches (>= 15
    // min) where Stage 1 may have been blinded by a full-width
    // overlay or banner. Batch probes using prompts.tileCount (4
    // tiles) so the VLM stays accurate.
    constexpr double kMinGapSecs     = 900.0; // 15 min without a break
    constexpr double kGapMarginSecs  = 120.0; // stay clear of adjacent breaks
    constexpr double kProbeStepSecs  = 150.0; // hits any >=2.5 min pod

    std::vector<double> probeSecs;
    auto collectGapProbes = [&](double g0, double g1) {
        if ((g1 - g0) < kMinGapSecs)
            return;
        const double inner0 = g0 + kGapMarginSecs;
        const double inner1 = g1 - kGapMarginSecs;
        // The kMinGapSecs check above guarantees inner1 > inner0.
        const int numProbes =
            static_cast<int>((inner1 - inner0) / kProbeStepSecs) + 1;
        probeSecs.reserve(probeSecs.size() + static_cast<size_t>(numProbes));
        for (int i = 0; i < numProbes; ++i)
        {
            const double t = inner0 + (i * kProbeStepSecs);
            // Pick the brightest non-cut frame within +/-10s of t so the VLM
            // sees clear scene content rather than a fade-to-black.
            double bestSec  = t;
            float  bestLuma = -1.0F;
            auto it = std::ranges::lower_bound(telemetry, t - 10.0, {},
                                               &SampleTelemetry::ptsSeconds);
            for (; it != telemetry.end() && it->ptsSeconds <= t + 10.0; ++it)
            {
                if (it->cutProb < 0.35F && it->lumaMean > bestLuma)
                {
                    bestLuma = it->lumaMean;
                    bestSec  = it->ptsSeconds;
                }
            }
            probeSecs.push_back(bestSec);
        }
    };

    if (totalSecs >= kMinGapSecs)
    {
        double prevEnd = 0.0;
        for (const auto &brk : candidates)
        {
            collectGapProbes(prevEnd, brk.startSecs);
            prevEnd = std::max(prevEnd, brk.endSecs);
        }
        collectGapProbes(prevEnd, totalSecs);
    }

    // Stage 1.5 tail/head-plateau probes: catch long, low-cut commercials or
    // channel promos sitting immediately before/after a partial Stage 1 break
    // that are bounded by another deep black+silence fade.
    if (hasLearnedBug)
    {
        auto pickBrightSec = [&](double center) {
            double bestSec  = center;
            float  bestLuma = -1.0F;
            auto mit = std::ranges::lower_bound(
                telemetry, center - 10.0, {}, &SampleTelemetry::ptsSeconds);
            for (; mit != telemetry.end() && mit->ptsSeconds <= center + 10.0;
                 ++mit)
            {
                if (mit->cutProb < 0.35F && mit->lumaMean > bestLuma)
                {
                    bestLuma = mit->lumaMean;
                    bestSec  = mit->ptsSeconds;
                }
            }
            return bestSec;
        };

        for (size_t i = 0; i < candidates.size(); ++i)
        {
            const auto &brk = candidates[i];
            const double podDur = brk.endSecs - brk.startSecs;
            if (brk.startSecs <= 5.0 || brk.endSecs >= totalSecs - 60.0 ||
                podDur >= 240.0)
            {
                continue;
            }

            // --- Tail-plateau / rating-fade probe ---
            const double nextLimit =
                (i + 1 < candidates.size())
                    ? std::min(candidates[i + 1].startSecs - 10.0,
                               brk.endSecs + 180.0)
                    : std::min(totalSecs - 10.0, brk.endSecs + 180.0);
            const double scanStart = brk.endSecs + 45.0;
            if (nextLimit > scanStart)
            {
                // Find the last deep black+silence fade in [end+45s .. nextLimit]
                // that keeps total pod length <= 360s.
                double nextFade = -1.0;
                auto it = std::ranges::lower_bound(telemetry, scanStart, {},
                                                   &SampleTelemetry::ptsSeconds);
                for (; it != telemetry.end() && it->ptsSeconds <= nextLimit; ++it)
                {
                    if (it->lumaMean < 19.5F && it->audioRmsDb < -62.0F &&
                        (it->ptsSeconds - brk.startSecs) <= 360.0)
                    {
                        nextFade = it->ptsSeconds;
                    }
                }

                if (nextFade >= 0.0)
                {
                    const double p0 = brk.endSecs + 3.0;
                    const double p1 = nextFade - 3.0;
                    double logoSum  = 0.0;
                    int    samples  = 0;
                    int    cuts     = 0;
                    bool   prevCut  = false;
                    auto pit = std::ranges::lower_bound(
                        telemetry, p0, {}, &SampleTelemetry::ptsSeconds);
                    for (; pit != telemetry.end() && pit->ptsSeconds <= p1;
                         ++pit)
                    {
                        logoSum += static_cast<double>(pit->logoScore);
                        ++samples;
                        const bool isCut = (pit->cutProb >= 0.40F);
                        if (isCut && !prevCut)
                            ++cuts;
                        prevCut = isCut;
                    }

                    if (samples >= 30)
                    {
                        const double meanLogo = logoSum / samples;
                        const double cutRate  = cuts / std::max(1.0, p1 - p0);
                        const double tailGap  = nextFade - brk.endSecs;

                        // Also probe short 45..95s tails ending in a deep
                        // black+silence fade that carries a TV-* rating badge
                        // burst right at nextFade.
                        float fadeMaxRating = 0.0F;
                        if (tailGap >= 45.0 && tailGap <= 95.0)
                        {
                            auto rit = std::ranges::lower_bound(
                                telemetry, nextFade - 2.0, {},
                                &SampleTelemetry::ptsSeconds);
                            for (; rit != telemetry.end() &&
                                   rit->ptsSeconds <= nextFade + 2.0; ++rit)
                            {
                                fadeMaxRating =
                                    std::max(fadeMaxRating, rit->ratingScore);
                            }
                        }

                        const bool isPlateau =
                            (meanLogo < 0.52 && cutRate < 0.15);
                        const bool isRatingFadeTail =
                            (tailGap >= 45.0 && tailGap <= 95.0 &&
                             fadeMaxRating >= 0.65F);

                        if (isPlateau || isRatingFadeTail)
                        {
                            probeSecs.push_back(
                                pickBrightSec(0.5 * (brk.endSecs + nextFade)));
                        }
                    }
                }
            }

            // --- Symmetric head-plateau probe ---
            // Catch promo/ad runs (45..185s) immediately before a short/partial
            // Stage 1 break where an earlier deep black+silence fade marks the
            // real act-out and the station bug averages < 0.52 across the gap.
            const double prevLimit =
                (i > 0)
                    ? std::max(candidates[i - 1].endSecs + 10.0,
                               brk.startSecs - 185.0)
                    : std::max(10.0, brk.startSecs - 185.0);
            const double headScanEnd = brk.startSecs - 45.0;
            if (headScanEnd > prevLimit)
            {
                // Find the earliest deep black+silence fade in
                // [prevLimit .. start-45s] that keeps total pod <= 360s.
                double prevFade = -1.0;
                auto hit = std::ranges::lower_bound(
                    telemetry, prevLimit, {}, &SampleTelemetry::ptsSeconds);
                for (; hit != telemetry.end() &&
                       hit->ptsSeconds <= headScanEnd; ++hit)
                {
                    if (hit->lumaMean < 19.5F && hit->audioRmsDb < -62.0F &&
                        (brk.endSecs - hit->ptsSeconds) <= 360.0)
                    {
                        prevFade = hit->ptsSeconds;
                        break;
                    }
                }

                if (prevFade >= 0.0)
                {
                    const double h0 = prevFade + 3.0;
                    const double h1 = brk.startSecs - 3.0;
                    double hLogoSum = 0.0;
                    int    hSamples = 0;
                    auto hpit = std::ranges::lower_bound(
                        telemetry, h0, {}, &SampleTelemetry::ptsSeconds);
                    for (; hpit != telemetry.end() &&
                           hpit->ptsSeconds <= h1; ++hpit)
                    {
                        hLogoSum += static_cast<double>(hpit->logoScore);
                        ++hSamples;
                    }
                    if (hSamples >= 30 && (hLogoSum / hSamples) < 0.52)
                    {
                        probeSecs.push_back(
                            pickBrightSec(0.5 * (prevFade + brk.startSecs)));
                    }
                }
            }
        }
        if (!probeSecs.empty())
            std::ranges::sort(probeSecs);
    }

    if (!probeSecs.empty() && ensureGrabberOpen())
    {
        std::vector<double> hitSecs;
        const auto probeStep = static_cast<size_t>(gridTiles);
        for (size_t p0 = 0; p0 < probeSecs.size() && netFailures < 2;
             p0 += probeStep)
        {
            if (shouldStop && shouldStop())
                return false;

            const size_t cnt = std::min<size_t>(probeStep,
                                                probeSecs.size() - p0);
            const QString probeMsg =
                QString("AI Stage 1.5: probing gap frames %1..%2 (%3/%4)")
                .arg(fmtClock(probeSecs[p0]),
                     fmtClock(probeSecs[p0 + cnt - 1]))
                .arg(p0 + cnt)
                .arg(probeSecs.size());
            LOG(VB_COMMFLAG, LOG_INFO, LOC + probeMsg);
            if (statusCb)
                statusCb(probeMsg);

            std::vector<QImage>  tiles;
            std::vector<QString> labels;
            for (size_t k = 0; k < cnt; ++k)
            {
                const double sec = probeSecs[p0 + k];
                tiles.push_back(grabber.grabAtSeconds(sec, gridTileW,
                                                      gridTileH));
                labels.push_back(QString("#%1 %2")
                                 .arg(k + 1)
                                 .arg(fmtClock(sec)));
            }

            const int actualRows = std::clamp((static_cast<int>(cnt) +
                                               gridCols - 1) / gridCols,
                                              1, gridRows);
            const QByteArray jpeg =
                buildContactSheetJpeg(tiles, labels, gridCols, actualRows);
            QString prompt = prompts.gridPrompt;
            prompt.replace(QLatin1String("{grid_layout}"),
                           QString("%1x%2").arg(gridCols).arg(actualRows));
            prompt.replace(QLatin1String("{tile_count}"),
                           QString::number(cnt));

            const QJsonObject probeSchema =
                makeTileSchema(static_cast<int>(cnt));
            QJsonObject resp;
            if (!queryOllamaJson(cfg, prompt, jpeg, probeSchema,
                                 resp, shouldStop, prompts.think))
            {
                if (shouldStop && shouldStop())
                    return false;
                ++netFailures;
                continue;
            }
            netFailures = 0;
            ++sheetSeq;
            dumpSheetDebug(QString("s15_%1_probe")
                           .arg(sheetSeq, 2, 10, QChar('0')),
                           jpeg, prompt, resp,
                           probeSecs[p0], probeSecs[p0 + cnt - 1]);

            const std::vector<int> tileClass = parseTileTypes(resp, cnt);
            for (size_t k = 0; k < cnt; ++k)
            {
                if (tileClass[k] > 0)
                    hitSecs.push_back(probeSecs[p0 + k]);
            }
        }

        // Convert ad hits into low-confidence Stage 2 seeds (merging adjacent
        // hits within 200s so one pod becomes one seed).
        for (size_t i = 0; i < hitSecs.size(); )
        {
            size_t j = i;
            while (j + 1 < hitSecs.size() &&
                   (hitSecs[j + 1] - hitSecs[j]) <= 200.0)
            {
                ++j;
            }
            CandidateBreak seed;
            seed.startSecs  = std::max(0.0, hitSecs[i] - 30.0);
            seed.endSecs    = std::min(totalSecs, hitSecs[j] + 30.0);
            seed.confidence = 0.50F;
            seed.reason     = QStringLiteral("stage1.5-probe");
            LOG(VB_COMMFLAG, LOG_INFO, LOC +
                QString("Stage 1.5 hit: seeding candidate %1..%2 for Stage 2")
                .arg(fmtClock(seed.startSecs), fmtClock(seed.endSecs)));
            candidates.push_back(seed);
            i = j + 1;
        }

        if (!hitSecs.empty())
        {
            std::ranges::sort(candidates, {}, &CandidateBreak::startSecs);
        }
    }

    if (candidates.empty())
        return true;

    struct ScanRegion
    {
        double w0 {0.0};
        double w1 {0.0};
        std::vector<CandidateBreak> origBreaks;
        bool deep {false};
    };

    // Group candidates into inspection windows; expand +/-135s shoulders
    // around bug-less or wide/uncertain candidates so adjacent missed pods
    // and merged hammock acts are resolved in one continuous timeline pass.
    std::vector<ScanRegion> regions;
    regions.reserve(candidates.size());
    for (const auto &brk : candidates)
    {
        const bool isProbeSeed =
            (brk.reason == QLatin1String("stage1.5-probe"));
        const bool deep = isProbeSeed ||
                          needsDeepScan(brk, totalSecs,
                                        hasLearnedBug, telemetry,
                                        prompts.confNoLogo,
                                        prompts.confBookended,
                                        prompts.confUnbookended);

        // Bug-less scans pad +/-135s; Stage 1.5 probe seeds pad +/-150s so
        // a hit anywhere inside a missed pod captures both edges. Bug-learned
        // Stage 1 scans pad asymmetrically (-75s / +15s).
        double padStart {0.0};
        double padEnd   {0.0};
        if (isProbeSeed)
        {
            padStart = 150.0;
            padEnd   = 150.0;
        }
        else if (!hasLearnedBug)
        {
            padStart = 135.0;
            padEnd   = 135.0;
        }
        else if (deep)
        {
            padStart = 75.0;
            padEnd   = 15.0;
        }
        const double r0  = (brk.startSecs <= 15.0)
                           ? 0.0
                           : std::max(0.0, brk.startSecs - padStart);
        const double r1  = (brk.endSecs >= totalSecs - 20.0)
                           ? totalSecs
                           : std::min(totalSecs, brk.endSecs + padEnd);

        // Merge nearby deep-scan regions (gap <=40s) into one continuous pass
        // to avoid scanning the same shoulder twice.
        if (!regions.empty() && deep && regions.back().deep &&
            r0 <= regions.back().w1 + 40.0)
        {
            regions.back().w1 = std::max(regions.back().w1, r1);
            regions.back().origBreaks.push_back(brk);
        }
        else
        {
            regions.push_back({r0, r1, {brk}, deep});
        }
    }

    bool anyDeep = false;
    for (const auto &reg : regions)
        anyDeep = anyDeep || reg.deep;
    if (!anyDeep)
    {
        LOG(VB_COMMFLAG, LOG_INFO, LOC +
            "All Stage 1 breaks are high-confidence bookended pods; skipping.");
        return true;
    }

    if (!ensureGrabberOpen())
        return true;

    const int zoomTiles = prompts.zoomTileCount;
    const int zoomCols =
        std::max(1, static_cast<int>(std::ceil(std::sqrt(zoomTiles))));
    const int zoomRows = (zoomTiles + zoomCols - 1) / zoomCols;
    const int zoomTileW = (zoomCols <= 3) ? 480 : 320;
    const int zoomTileH = (zoomCols <= 3) ? 270 : 180;

    const QJsonObject zoomSchema = makeTileSchema(zoomTiles);

    std::vector<CandidateBreak> rebuilt;

    for (size_t rIdx = 0; rIdx < regions.size(); ++rIdx)
    {
        if (shouldStop && shouldStop())
            return false;

        const auto &reg = regions[rIdx];
        if (!reg.deep || netFailures >= 2)
        {
            for (const auto &b : reg.origBreaks)
                rebuilt.push_back(b);
            continue;
        }

        auto blocks = buildSubBlocks(reg.w0, reg.w1, telemetry);
        if (blocks.empty())
        {
            for (const auto &b : reg.origBreaks)
                rebuilt.push_back(b);
            continue;
        }

        bool regionFailed = false;
        const auto gridStep = static_cast<size_t>(gridTiles);
        for (size_t b0 = 0; b0 < blocks.size(); b0 += gridStep)
        {
            if (shouldStop && shouldStop())
                return false;

            const size_t cnt = std::min<size_t>(gridStep, blocks.size() - b0);

            const QString stepMsg =
                QString("AI Stage 2: region %1/%2 scanning %3..%4")
                .arg(rIdx + 1)
                .arg(regions.size())
                .arg(fmtClock(blocks[b0].s0),
                     fmtClock(blocks[b0 + cnt - 1].s1));
            LOG(VB_COMMFLAG, LOG_INFO, LOC + stepMsg);
            if (statusCb)
                statusCb(stepMsg);

            std::vector<QImage>  tiles;
            std::vector<QString> labels;
            for (size_t k = 0; k < cnt; ++k)
            {
                const auto &blk = blocks[b0 + k];
                tiles.push_back(grabber.grabAtSeconds(blk.midSec, gridTileW,
                                                      gridTileH));
                labels.push_back(QString("#%1 %2")
                                 .arg(k + 1)
                                 .arg(fmtClock(blk.midSec)));
            }

            const int actualRows = std::clamp((static_cast<int>(cnt) +
                                               gridCols - 1) / gridCols,
                                              1, gridRows);
            const QByteArray jpeg =
                buildContactSheetJpeg(tiles, labels, gridCols, actualRows);
            QString prompt = prompts.gridPrompt;
            prompt.replace(QLatin1String("{grid_layout}"),
                           QString("%1x%2").arg(gridCols).arg(actualRows));
            prompt.replace(QLatin1String("{tile_count}"),
                           QString::number(cnt));

            const QJsonObject gridSchema =
                makeTileSchema(static_cast<int>(cnt));
            QJsonObject resp;
            if (!queryOllamaJson(cfg, prompt, jpeg, gridSchema,
                                 resp, shouldStop, prompts.think))
            {
                if (shouldStop && shouldStop())
                    return false;
                ++netFailures;
                regionFailed = true;
                break;
            }
            netFailures = 0;
            ++sheetSeq;
            dumpSheetDebug(QString("s2_%1_grid")
                           .arg(sheetSeq, 2, 10, QChar('0')),
                           jpeg, prompt, resp,
                           blocks[b0].s0, blocks[b0 + cnt - 1].s1);

            const std::vector<int> tileClass = parseTileTypes(resp, cnt);
            for (size_t k = 0; k < cnt; ++k)
            {
                if (tileClass[k] > 0)
                    blocks[b0 + k].isAd = true;
            }
        }

        if (regionFailed)
        {
            for (const auto &b : reg.origBreaks)
                rebuilt.push_back(b);
            continue;
        }

        // Bridge short non-ad islands sandwiched between confirmed ad runs
        // (require >=2 ad blocks after the island so a single stray post-break
        // banner tile cannot drag the break end into the resumed program).
        // For multi-block islands (e.g. 2-3 overlay-free broadcast ad frames
        // before DAI kicks in), require a learned bug to stay OFF (< 0.35)
        // across every block in the gap.
        for (size_t i = 1; i + 2 < blocks.size(); )
        {
            if (blocks[i].isAd || !blocks[i - 1].isAd)
            {
                ++i;
                continue;
            }

            size_t j = i;
            while (j < blocks.size() && !blocks[j].isAd)
                ++j;

            if (j + 1 < blocks.size() && blocks[j].isAd && blocks[j + 1].isAd)
            {
                const double gapDur = blocks[j - 1].s1 - blocks[i].s0;
                const size_t gapCnt = j - i;

                bool allBugOff = hasLearnedBug;
                const float logoLimit = (gapCnt == 1) ? 0.45F : 0.35F;
                for (size_t k = i; k < j && allBugOff; ++k)
                {
                    if (blocks[k].meanLogo >= logoLimit)
                        allBugOff = false;
                }

                const bool bridgeSingle =
                    (gapCnt == 1) && (gapDur <= 32.0 ||
                                      (allBugOff && gapDur <= 45.0));
                const bool bridgeMulti =
                    (gapCnt >= 2) && allBugOff && (gapDur <= 65.0);

                if (bridgeSingle || bridgeMulti)
                {
                    for (size_t k = i; k < j; ++k)
                        blocks[k].isAd = true;
                }
            }
            i = j;
        }

        size_t i = 0;
        while (i < blocks.size())
        {
            if (!blocks[i].isAd)
            {
                ++i;
                continue;
            }
            size_t j = i;
            while (j + 1 < blocks.size() && blocks[j + 1].isAd)
                ++j;

            // Snap within 8s of file start/end to the file boundary. Require
            // >=60s for mid-roll pods (>=15s for pre/post-roll) so isolated
            // 15-30s false-positive tiles cannot create bogus mid-show breaks.
            const double rawS0 = (blocks[i].s0 <= 8.0) ? 0.0 : blocks[i].s0;
            const double rawS1 = (blocks[j].s1 >= totalSecs - 8.0)
                                 ? totalSecs
                                 : blocks[j].s1;
            const double dur  = rawS1 - rawS0;
            const double minD = (rawS0 <= 5.0 || rawS1 >= totalSecs - 5.0)
                                ? 15.0
                                : 60.0;

            if (dur >= minD)
            {
                const size_t sSnap = (rawS0 <= 0.5)
                                     ? 0
                                     : snapSecondsToTelemetry(rawS0,
                                                              12.0, true,
                                                              telemetry);
                const size_t eSnap = (rawS1 >= totalSecs - 1.0)
                                     ? (telemetry.size() - 1)
                                     : snapSecondsToTelemetry(rawS1, 12.0,
                                                              false, telemetry);

                if (eSnap > sSnap)
                {
                    CandidateBreak cb;
                    cb.startFrame = (rawS0 <= 0.5)
                                    ? 0
                                    : telemetry[sSnap].frameNumber;
                    cb.endFrame   = (rawS1 >= totalSecs - 1.0 &&
                                     totalDecodedFrames > 0)
                                    ? (totalDecodedFrames - 1)
                                    : telemetry[eSnap].frameNumber;
                    cb.startSecs  = (rawS0 <= 0.5)
                                    ? 0.0
                                    : telemetry[sSnap].ptsSeconds;
                    cb.endSecs    = telemetry[eSnap].ptsSeconds;
                    cb.confidence = 0.85F;
                    cb.validated  = true;
                    cb.reason     = QStringLiteral("stage2-grid");
                    rebuilt.push_back(cb);
                }
            }
            i = j + 1;
        }
    }

    const double  stepSecs     = prompts.stepSecs;
    const QString stepStr      = QString::number(stepSecs, 'g', 4);
    const QString zoomLayout   = QString("%1x%2").arg(zoomCols).arg(zoomRows);
    const QString zoomCountStr = QString::number(zoomTiles);

    // Require 2 agreeing tiles per side on >=8-tile zoom sheets (1 on
    // smaller sheets). Snap within 0.7*stepSecs (min 1.5s) and ignore
    // sub-threshold nudges (<0.4*stepSecs, capped at 1.5s).
    const int     edgeMargin   = (zoomTiles >= 8) ? 2 : 1;
    const double  snapRadius   = std::max(1.5, 0.7 * stepSecs);
    const double  minDelta     = std::min(1.5, 0.4 * stepSecs);

    std::vector<double> fineOffsets(static_cast<size_t>(zoomTiles), 0.0);
    for (int t = 0; t < zoomTiles; ++t)
    {
        fineOffsets[static_cast<size_t>(t)] =
            (static_cast<double>(t) - (0.5 * (zoomTiles - 1))) * stepSecs;
    }

    for (size_t idx = 0; idx < rebuilt.size() && netFailures < 2; ++idx)
    {
        auto &brk = rebuilt.at(idx);
        for (bool isStart : {true, false})
        {
            if (shouldStop && shouldStop())
                return false;

            const double centerSec = isStart ? brk.startSecs : brk.endSecs;

            if (isStart && brk.startFrame == 0)
                continue;
            if (!isStart && centerSec >= totalSecs - 3.0)
                continue;
            if (isDeepBlackSilence(centerSec, telemetry))
                continue;
            if (hasLearnedBug && brk.confidence >= prompts.confUnbookended)
                continue;

            const QString zoomMsg =
                QString("AI Stage 2: refining break %1/%2 %3 (%4)")
                .arg(idx + 1)
                .arg(rebuilt.size())
                .arg(isStart ? "start" : "end", fmtClock(centerSec));
            LOG(VB_COMMFLAG, LOG_INFO, LOC + zoomMsg);
            if (statusCb)
                statusCb(zoomMsg);

            std::vector<QImage>  tiles;
            std::vector<QString> labels;
            std::vector<double>  tileSecs;
            tiles.reserve(zoomTiles);
            labels.reserve(zoomTiles);
            tileSecs.reserve(zoomTiles);
            for (int t = 0; t < zoomTiles; ++t)
            {
                const double off = fineOffsets.at(static_cast<size_t>(t));
                const double sec = std::clamp(centerSec + off, 0.0, totalSecs);
                tileSecs.push_back(sec);
                tiles.push_back(grabber.grabAtSeconds(sec, zoomTileW,
                                                      zoomTileH));
                labels.push_back(QString("#%1 %2")
                                 .arg(t + 1)
                                 .arg(fmtClock(sec)));
            }

            const QByteArray jpeg =
                buildContactSheetJpeg(tiles, labels, zoomCols, zoomRows);
            QString prompt = isStart ? prompts.breakStartPrompt
                             : prompts.breakEndPrompt;
            prompt.replace(QLatin1String("{zoom_layout}"), zoomLayout);
            prompt.replace(QLatin1String("{zoom_tile_count}"), zoomCountStr);
            prompt.replace(QLatin1String("{step_secs}"), stepStr);

            QJsonObject resp;
            if (!queryOllamaJson(cfg, prompt, jpeg, zoomSchema,
                                 resp, shouldStop, prompts.think))
            {
                if (shouldStop && shouldStop())
                    return false;
                ++netFailures;
                break;
            }
            netFailures = 0;

            const std::vector<int> tileClass =
                parseTileTypes(resp, static_cast<size_t>(zoomTiles));
            const int tileIdx =
                findTransitionTile(tileClass, isStart, edgeMargin);
            const bool hasTrans = (tileIdx > 0);
            double finalEdgeSec = centerSec;

            if (hasTrans)
            {
                const auto tPos = static_cast<size_t>(tileIdx - 1);
                const double midTarget =
                    0.5 * (tileSecs.at(tPos - 1) + tileSecs.at(tPos));
                const size_t snapped = snapSecondsToTelemetry(midTarget,
                                                              snapRadius,
                                                              isStart,
                                                              telemetry);

                const double newSec   = telemetry.at(snapped).ptsSeconds;
                const uint64_t newFrm = telemetry.at(snapped).frameNumber;

                // Keep at least 20s of break remaining after refinement so a
                // noisy zoom sheet cannot collapse a valid pod.
                if (isStart && newSec + 20.0 < brk.endSecs &&
                    std::abs(newSec - brk.startSecs) >= minDelta)
                {
                    LOG(VB_COMMFLAG, LOG_INFO, LOC +
                        QString("Refined Break #%1 start: %2s -> %3s "
                                "(tile #%4)")
                        .arg(idx + 1)
                        .arg(brk.startSecs, 0, 'f', 1)
                        .arg(newSec, 0, 'f', 1)
                        .arg(tileIdx));
                    finalEdgeSec   = newSec;
                    brk.startSecs  = newSec;
                    brk.startFrame = newFrm;
                }
                else if (!isStart && newSec > brk.startSecs + 20.0 &&
                         std::abs(newSec - brk.endSecs) >= minDelta)
                {
                    LOG(VB_COMMFLAG, LOG_INFO, LOC +
                        QString("Refined Break #%1 end: %2s -> %3s (tile #%4)")
                        .arg(idx + 1)
                        .arg(brk.endSecs, 0, 'f', 1)
                        .arg(newSec, 0, 'f', 1)
                        .arg(tileIdx));
                    finalEdgeSec = newSec;
                    brk.endSecs  = newSec;
                    brk.endFrame = newFrm;
                }
            }

            resp["derived_has_transition"]  = hasTrans;
            resp["derived_transition_tile"] = tileIdx;

            ++sheetSeq;
            dumpSheetDebug(QString("s2_%1_brk%2_%3")
                           .arg(sheetSeq, 2, 10, QChar('0'))
                           .arg(idx + 1, 2, 10, QChar('0'))
                           .arg(isStart ? "start" : "end"),
                           jpeg, prompt, resp, centerSec, finalEdgeSec);
        }
    }

    std::ranges::sort(rebuilt, {}, &CandidateBreak::startFrame);

    candidates.clear();
    for (const auto &brk : rebuilt)
    {
        // Merge adjacent verified breaks separated by <=15s (e.g. a brief
        // station bumper between two ad runs).
        if (!candidates.empty() &&
            brk.startSecs <= candidates.back().endSecs + 18.0)
        {
            if (brk.endFrame > candidates.back().endFrame)
            {
                candidates.back().endFrame = brk.endFrame;
                candidates.back().endSecs  = brk.endSecs;
            }
        }
        else
        {
            candidates.push_back(brk);
        }
    }

    breakMap.clear();
    for (const auto &brk : candidates)
    {
        breakMap[brk.startFrame] = MARK_COMM_START;
        breakMap[brk.endFrame]   = MARK_COMM_END;
        LOG(VB_COMMFLAG, LOG_INFO, LOC +
            QString("  Final Break: %1s -> %2s (frames %3 -> %4)")
            .arg(brk.startSecs, 0, 'f', 2)
            .arg(brk.endSecs, 0, 'f', 2)
            .arg(brk.startFrame)
            .arg(brk.endFrame));
    }

    LOG(VB_COMMFLAG, LOG_INFO, LOC +
        QString("Stage 2 complete: %1 verified break(s) (%2 sheets).")
        .arg(candidates.size()).arg(sheetSeq));
    return true;
}

void Stage2Verifier::dumpSheetDebug(const QString &tag,
                                    const QByteArray &jpegBytes,
                                    const QString &prompt,
                                    const QJsonObject &response,
                                    double origSec,
                                    double newSec)
{
    const QString dumpDir =
        qEnvironmentVariable("AICOMMFLAG_DUMP_SHEETS").trimmed();
    if (dumpDir.isEmpty())
        return;

    QDir dir(dumpDir);
    if (!dir.exists() && !dir.mkpath("."))
        return;

    const int tot = std::max(0, static_cast<int>(std::llround(origSec)));
    const int h   = tot / 3600;
    const int m   = (tot / 60) % 60;
    const int s   = tot % 60;
    const QString ts = (h > 0)
        ? QString("%1h%2m%3s")
              .arg(h)
              .arg(m, 2, 10, QChar('0'))
              .arg(s, 2, 10, QChar('0'))
        : QString("%1m%2s")
              .arg(m, 2, 10, QChar('0'))
              .arg(s, 2, 10, QChar('0'));

    const QString base = dir.filePath(QString("%1_%2").arg(tag, ts));

    QFile imgFile(base + ".jpg");
    if (imgFile.open(QIODevice::WriteOnly))
        imgFile.write(jpegBytes);

    QJsonObject meta;
    meta["tag"]          = tag;
    meta["orig_seconds"] = origSec;
    meta["new_seconds"]  = newSec;
    meta["delta_sec"]    = newSec - origSec;
    meta["prompt"]       = prompt;
    meta["ollama_reply"] = response;

    QFile jsonFile(base + ".json");
    if (jsonFile.open(QIODevice::WriteOnly | QIODevice::Truncate))
        jsonFile.write(QJsonDocument(meta).toJson(QJsonDocument::Indented));
}
