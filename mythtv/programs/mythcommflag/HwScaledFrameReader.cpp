#include "HwScaledFrameReader.h"

// C++ headers
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <thread>
#include <deque>
#include <sys/stat.h>

// MythTV headers
#include "libmythbase/mythlogging.h"
#include "libmythtv/io/mythmediabuffer.h"

extern "C" {
#include <libavfilter/buffersink.h>
#include <libavfilter/buffersrc.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
#include <libavutil/pixdesc.h>
}

#define LOC QString("HwScaledFrameReader: ")

namespace {
AVPixelFormat negotiatedHwFormat(AVCodecContext *ctx, const AVPixelFormat *pix_fmts)
{
    const auto desired = *static_cast<const AVPixelFormat *>(ctx->opaque);
    for (const AVPixelFormat *p = pix_fmts; *p != AV_PIX_FMT_NONE; ++p)
    {
        if (*p == desired)
            return *p;
    }
    for (const AVPixelFormat *p = pix_fmts; *p != AV_PIX_FMT_NONE; ++p)
    {
        const AVPixFmtDescriptor *desc = av_pix_fmt_desc_get(*p);
        if (desc && !(desc->flags & AV_PIX_FMT_FLAG_HWACCEL))
            return *p;
    }
    return pix_fmts[0];
}
} // namespace

HwScaledFrameReader::~HwScaledFrameReader()
{
    close();
}

int HwScaledFrameReader::avioReadPacket(void *opaque, uint8_t *buf, int bufSize)
{
    auto *mb = static_cast<MythMediaBuffer *>(opaque);
    if (!mb)
        return AVERROR_EOF;
    const int n = mb->Read(buf, bufSize);
    return (n > 0) ? n : AVERROR_EOF;
}

int64_t HwScaledFrameReader::avioSeek(void *opaque, int64_t offset, int whence)
{
    auto *mb = static_cast<MythMediaBuffer *>(opaque);
    if (!mb)
        return -1;
    if (whence == AVSEEK_SIZE)
        return mb->GetRealFileSize();
    return mb->Seek(offset, whence & ~AVSEEK_FORCE);
}

void HwScaledFrameReader::close()
{
    if (m_filterGraph)
        avfilter_graph_free(&m_filterGraph);
    if (m_vDecCtx)
        avcodec_free_context(&m_vDecCtx);
    if (m_aDecCtx)
        avcodec_free_context(&m_aDecCtx);
    if (m_hwDeviceCtx)
        av_buffer_unref(&m_hwDeviceCtx);
    if (m_fmtCtx)
        avformat_close_input(&m_fmtCtx);
    if (m_avioCtx)
    {
        av_freep(reinterpret_cast<void*>(&m_avioCtx->buffer));
        avio_context_free(&m_avioCtx);
        m_avioBuf = nullptr;
    }
    delete m_mediaBuf;
    m_mediaBuf = nullptr;

    m_videoStream   = -1;
    m_audioStream   = -1;
    m_hwPixFmt      = AV_PIX_FMT_NONE;
    m_filterInFmt   = AV_PIX_FMT_NONE;
    m_usingHw       = false;
}

bool HwScaledFrameReader::initHardwareDecoder(const AVCodec *codec,
                                              const QString &hwDevicePref)
{
    if (hwDevicePref.compare("none", Qt::CaseInsensitive) == 0 ||
        hwDevicePref.compare("cpu",  Qt::CaseInsensitive) == 0)
    {
        return false;
    }

    const std::array<AVHWDeviceType,6> candidates = {
        AV_HWDEVICE_TYPE_VAAPI,
        AV_HWDEVICE_TYPE_CUDA,
        AV_HWDEVICE_TYPE_QSV,
        AV_HWDEVICE_TYPE_VIDEOTOOLBOX,
        AV_HWDEVICE_TYPE_D3D11VA,
        AV_HWDEVICE_TYPE_DRM,
    };

    const bool explicitPath = hwDevicePref.startsWith('/');
    const QByteArray devUtf8 = hwDevicePref.toUtf8();

    for (AVHWDeviceType type : candidates)
    {
        AVPixelFormat matchedFmt = AV_PIX_FMT_NONE;
        for (int i = 0;; ++i)
        {
            const AVCodecHWConfig *cfg = avcodec_get_hw_config(codec, i);
            if (!cfg)
                break;
            if ((cfg->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX) &&
                cfg->device_type == type)
            {
                matchedFmt = cfg->pix_fmt;
                break;
            }
        }
        if (matchedFmt == AV_PIX_FMT_NONE)
            continue;

        const char *devArg = (type == AV_HWDEVICE_TYPE_VAAPI && explicitPath)
                                 ? devUtf8.constData()
                                 : nullptr;

        if (av_hwdevice_ctx_create(&m_hwDeviceCtx, type, devArg, nullptr, 0) >= 0)
        {
            m_hwPixFmt               = matchedFmt;
            m_vDecCtx->opaque        = &m_hwPixFmt;
            m_vDecCtx->get_format    = negotiatedHwFormat;
            m_vDecCtx->hw_device_ctx = av_buffer_ref(m_hwDeviceCtx);
            m_usingHw                = true;

            LOG(VB_COMMFLAG, LOG_INFO, LOC +
                QString("Enabled %1 hardware decode (%2)")
                    .arg(av_hwdevice_get_type_name(type),
                         devArg ? QString::fromUtf8(devArg) : "default"));
            return true;
        }
    }

    LOG(VB_COMMFLAG, LOG_INFO, LOC +
        "Hardware decode unavailable; falling back to multi-threaded CPU decode.");
    return false;
}

bool HwScaledFrameReader::open(const QString &filename,
                               const QString &hwDevicePref,
                               bool fullSpeed, int throttleMs)
{
    close();
    m_fullSpeed     = fullSpeed;
    m_throttleMs    = fullSpeed ? 0 : std::max(5, throttleMs);
    m_decodedFrames = 0;
    m_durationSecs  = 0.0;
    m_firstVideoPts = AV_NOPTS_VALUE;

    if (filename.startsWith("myth://", Qt::CaseInsensitive))
    {
        m_mediaBuf = MythMediaBuffer::Create(filename, false, false);
        if (!m_mediaBuf || !m_mediaBuf->IsOpen())
        {
            LOG(VB_COMMFLAG, LOG_ERR, LOC +
                QString("Failed to open MythMediaBuffer for '%1'").arg(filename));
            close();
            return false;
        }

        constexpr int kAvioBufSize = 65536;
        m_avioBuf = static_cast<uint8_t *>(av_malloc(kAvioBufSize));
        if (!m_avioBuf)
        {
            close();
            return false;
        }

        m_avioCtx = avio_alloc_context(
            m_avioBuf, kAvioBufSize, 0, m_mediaBuf,
            &HwScaledFrameReader::avioReadPacket,
            nullptr,
            &HwScaledFrameReader::avioSeek);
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

        const QByteArray urlUtf8 = filename.toUtf8();
        if (avformat_open_input(&m_fmtCtx, urlUtf8.constData(), nullptr, nullptr) < 0)
        {
            LOG(VB_COMMFLAG, LOG_ERR, LOC +
                QString("Failed to open custom-IO stream '%1'").arg(filename));
            close();
            return false;
        }
    }
    else
    {
        const QByteArray urlUtf8 = filename.toUtf8();
        if (avformat_open_input(&m_fmtCtx, urlUtf8.constData(), nullptr, nullptr) < 0)
        {
            LOG(VB_COMMFLAG, LOG_ERR, LOC + QString("Failed to open '%1'").arg(filename));
            return false;
        }
    }

    if (avformat_find_stream_info(m_fmtCtx, nullptr) < 0)
    {
        LOG(VB_COMMFLAG, LOG_ERR, LOC + "Failed to probe stream info.");
        close();
        return false;
    }

    const AVCodec *vCodec = nullptr;
    m_videoStream = av_find_best_stream(m_fmtCtx, AVMEDIA_TYPE_VIDEO, -1, -1, &vCodec, 0);
    if (m_videoStream < 0 || !vCodec)
    {
        LOG(VB_COMMFLAG, LOG_ERR, LOC + "No decodeable video stream found.");
        close();
        return false;
    }

    AVStream *vs = m_fmtCtx->streams[m_videoStream];
    AVRational fr = av_guess_frame_rate(m_fmtCtx, vs, nullptr);
    m_fps = (fr.num > 0 && fr.den > 0) ? av_q2d(fr) : 29.97;
    m_frameStride = (m_fps > 45.0) ? 2 : 1;

    if (m_fmtCtx->duration > 0)
        m_durationSecs = static_cast<double>(m_fmtCtx->duration) / AV_TIME_BASE;
    else if (vs->duration > 0)
        m_durationSecs = static_cast<double>(vs->duration) * av_q2d(vs->time_base);

    m_vDecCtx = avcodec_alloc_context3(vCodec);
    avcodec_parameters_to_context(m_vDecCtx, vs->codecpar);

    if (!initHardwareDecoder(vCodec, hwDevicePref))
    {
        m_vDecCtx->thread_count = fullSpeed
                                  ? 0
                                  : 2;
        m_vDecCtx->skip_loop_filter = AVDISCARD_NONREF;
        m_vDecCtx->thread_type  = FF_THREAD_FRAME;
    }
    else
    {
        m_vDecCtx->extra_hw_frames = 20;
    }

    if (avcodec_open2(m_vDecCtx, vCodec, nullptr) < 0)
    {
        LOG(VB_COMMFLAG, LOG_ERR, LOC + "Failed to open video decoder.");
        close();
        return false;
    }

    const AVCodec *aCodec = nullptr;
    m_audioStream = av_find_best_stream(m_fmtCtx, AVMEDIA_TYPE_AUDIO, -1, m_videoStream, &aCodec, 0);
    if (m_audioStream >= 0 && aCodec)
    {
        m_aDecCtx = avcodec_alloc_context3(aCodec);
        avcodec_parameters_to_context(m_aDecCtx, m_fmtCtx->streams[m_audioStream]->codecpar);
        if (avcodec_open2(m_aDecCtx, aCodec, nullptr) < 0)
        {
            avcodec_free_context(&m_aDecCtx);
            m_audioStream = -1;
        }
    }

    LOG(VB_COMMFLAG, LOG_INFO, LOC +
        QString("Opened %1x%2 %3 @ %4 fps (AI stride=%5, audioStream=%6)")
            .arg(m_vDecCtx->width)
            .arg(m_vDecCtx->height)
            .arg(vCodec->name)
            .arg(m_fps, 0, 'f', 2)
            .arg(m_frameStride)
            .arg(m_audioStream));
    return true;
}

bool HwScaledFrameReader::initFilterGraph(const AVFrame *srcFrame)
{
    if (m_filterGraph)
        avfilter_graph_free(&m_filterGraph);

    m_filterGraph = avfilter_graph_alloc();
    if (!m_filterGraph)
        return false;

    const auto srcFormat = static_cast<AVPixelFormat>(srcFrame->format);
    AVStream *vs = m_fmtCtx->streams[m_videoStream];
    AVRational tb = vs->time_base;
    AVRational sar = vs->sample_aspect_ratio.num ? vs->sample_aspect_ratio : AVRational{1, 1};

    const AVFilter *buffersrc  = avfilter_get_by_name("buffer");
    const AVFilter *buffersink = avfilter_get_by_name("buffersink");

    // Allocate without initializing so hw_frames_ctx is set BEFORE avfilter_init_str()
    m_bufferSrcCtx = avfilter_graph_alloc_filter(m_filterGraph, buffersrc, "in");
    if (!m_bufferSrcCtx)
        return false;

    AVBufferRef *hwFrames = srcFrame->hw_frames_ctx ? srcFrame->hw_frames_ctx
                                                    : m_vDecCtx->hw_frames_ctx;

    AVBufferSrcParameters *par = av_buffersrc_parameters_alloc();
    if (!par)
        return false;

    par->format              = srcFormat;
    par->width               = srcFrame->width;
    par->height              = srcFrame->height;
    par->sample_aspect_ratio = sar;
    par->time_base           = tb;
    par->color_space         = srcFrame->colorspace;
    par->color_range         = srcFrame->color_range;
    if (hwFrames)
        par->hw_frames_ctx   = av_buffer_ref(hwFrames);

    int ret = av_buffersrc_parameters_set(m_bufferSrcCtx, par);
    av_free(par);

    if (ret < 0 || avfilter_init_str(m_bufferSrcCtx, nullptr) < 0)
    {
        LOG(VB_COMMFLAG, LOG_ERR, LOC + "Failed to init buffer source context.");
        return false;
    }

    if (avfilter_graph_create_filter(&m_bufferSinkCtx, buffersink, "out",
                                     nullptr, nullptr, m_filterGraph) < 0)
        return false;

    const AVPixFmtDescriptor *srcDesc = av_pix_fmt_desc_get(srcFormat);
    const bool isHwFmt = srcDesc && (srcDesc->flags & AV_PIX_FMT_FLAG_HWACCEL);

    QString filterDesc;
    if (srcFormat == AV_PIX_FMT_VAAPI && hwFrames)
    {
        filterDesc = QString("scale_vaapi=w=%1:h=%2:format=nv12,hwdownload,"
                             "format=nv12")
                     .arg(kScaleW).arg(kScaleH);
    }
    else if (srcFormat == AV_PIX_FMT_CUDA && hwFrames &&
             avfilter_get_by_name("scale_cuda"))
    {
        filterDesc = QString("scale_cuda=w=%1:h=%2:format=nv12,hwdownload,"
                             "format=nv12")
                     .arg(kScaleW).arg(kScaleH);
    }
    else if (isHwFmt && hwFrames)
    {
        const auto *framesCtx =
            reinterpret_cast<const AVHWFramesContext *>(hwFrames->data);
        const char *swFmtName = av_get_pix_fmt_name(framesCtx->sw_format);
        if (!swFmtName)
            swFmtName = "nv12";

        filterDesc = QString("hwdownload,format=%1,scale=w=%2:h=%3:"
                             "flags=fast_bilinear,format=nv12")
                     .arg(swFmtName).arg(kScaleW).arg(kScaleH);
    }
    else
    {
        filterDesc = QString("scale=w=%1:h=%2:flags=fast_bilinear,format=nv12")
                         .arg(kScaleW).arg(kScaleH);
    }

    AVFilterInOut *outputs = avfilter_inout_alloc();
    AVFilterInOut *inputs  = avfilter_inout_alloc();
    outputs->name       = av_strdup("in");
    outputs->filter_ctx = m_bufferSrcCtx;
    outputs->pad_idx    = 0;
    outputs->next       = nullptr;

    inputs->name        = av_strdup("out");
    inputs->filter_ctx  = m_bufferSinkCtx;
    inputs->pad_idx     = 0;
    inputs->next        = nullptr;

    const QByteArray descUtf8 = filterDesc.toUtf8();
    ret = avfilter_graph_parse_ptr(m_filterGraph, descUtf8.constData(),
                                   &inputs, &outputs, nullptr);
    avfilter_inout_free(&inputs);
    avfilter_inout_free(&outputs);

    if (ret < 0 || avfilter_graph_config(m_filterGraph, nullptr) < 0)
    {
        LOG(VB_COMMFLAG, LOG_ERR, LOC +
            QString("Failed to configure filter graph '%1'").arg(filterDesc));
        return false;
    }

    m_filterInFmt = srcFormat;
    LOG(VB_COMMFLAG, LOG_INFO, LOC + QString("Configured filter graph: %1").arg(filterDesc));
    return true;
}

void HwScaledFrameReader::processAudioFrame(const AVFrame *aframe)
{
    const int channels = aframe->ch_layout.nb_channels;
    const int samples  = aframe->nb_samples;
    if (channels <= 0 || samples <= 0)
        return;

    m_lastAudioCh = channels;
    double sumSq  = 0.0;
    int    count  = 0;
    const auto fmt = static_cast<AVSampleFormat>(aframe->format);

    if (fmt == AV_SAMPLE_FMT_FLTP)
    {
        for (int c = 0; c < channels; ++c)
        {
            const auto *plane =
                reinterpret_cast<const float *>(aframe->extended_data[c]);
            if (!plane)
                continue;
            for (int i = 0; i < samples; i += 4)
            {
                const auto v = static_cast<double>(plane[i]);
                sumSq += v * v;
                ++count;
            }
        }
    }
    else if (fmt == AV_SAMPLE_FMT_FLT)
    {
        const auto *data = reinterpret_cast<const float *>(aframe->data[0]);
        for (int i = 0; i < samples * channels; i += 4)
        {
            const auto v = static_cast<double>(data[i]);
            sumSq += v * v;
            ++count;
        }
    }
    else if (fmt == AV_SAMPLE_FMT_S16P || fmt == AV_SAMPLE_FMT_S16)
    {
        const int planes = av_sample_fmt_is_planar(fmt) ? channels : 1;
        const int total  = av_sample_fmt_is_planar(fmt) ? samples  : samples * channels;
        for (int p = 0; p < planes; ++p)
        {
            const auto *s16 = reinterpret_cast<const int16_t *>(aframe->extended_data[p]);
            if (!s16) continue;
            for (int i = 0; i < total; i += 4)
            {
                const double norm = s16[i] / 32768.0;
                sumSq += norm * norm;
                ++count;
            }
        }
    }

    if (count > 0)
    {
        const double rms = std::sqrt(sumSq / count);
        m_lastAudioDb = (rms > 1e-5) ? static_cast<float>(20.0 * std::log10(rms)) : -90.0F;
    }
}

bool HwScaledFrameReader::emitFilteredFrame(const AVFrame *filtFrame,
                                            const PendingSampleMeta &meta,
                                            const SampleCallback &onSample)
{
    ScaledVideoSample sample;
    sample.frameNumber = meta.frameNumber;
    sample.ptsSeconds  = meta.ptsSeconds;
    sample.audioRmsDb  = meta.audioRmsDb;
    sample.audioChans  = meta.audioChans;

    sample.luma192x108.resize(static_cast<size_t>(kScaleW) * kScaleH);
    for (ptrdiff_t y = 0; y < kScaleH; ++y)
    {
        std::memcpy(sample.luma192x108.data() + (static_cast<size_t>(y) * kScaleW),
                    filtFrame->data[0] + (y * filtFrame->linesize[0]),
                    kScaleW);
    }

    sample.uv96x54.resize(static_cast<size_t>(kScaleW) * (kScaleH / 2));
    for (ptrdiff_t y = 0; y < kScaleH / 2; ++y)
    {
        std::memcpy(sample.uv96x54.data() + (static_cast<size_t>(y) * kScaleW),
                    filtFrame->data[1] + (y * filtFrame->linesize[1]),
                    kScaleW);
    }

    // Fast 4x4 box-average NV12 (192x108) -> RGB24 (48x27) using integer BT.709
    sample.rgb48x27.resize(static_cast<size_t>(kModelW) * kModelH * 3);
    uint8_t *dst = sample.rgb48x27.data();
    const int yStride  = filtFrame->linesize[0];
    const int uvStride = filtFrame->linesize[1];

    for (ptrdiff_t my = 0; my < kModelH; ++my)
    {
        const ptrdiff_t sy = my * 4;
        const uint8_t *yRow0 = filtFrame->data[0] + ((sy + 0) * yStride);
        const uint8_t *yRow1 = filtFrame->data[0] + ((sy + 1) * yStride);
        const uint8_t *yRow2 = filtFrame->data[0] + ((sy + 2) * yStride);
        const uint8_t *yRow3 = filtFrame->data[0] + ((sy + 3) * yStride);

        const ptrdiff_t uvy = my * 2;
        const uint8_t *uvRow0 = filtFrame->data[1] + ((uvy + 0) * uvStride);
        const uint8_t *uvRow1 = filtFrame->data[1] + ((uvy + 1) * uvStride);

        for (int mx = 0; mx < kModelW; ++mx)
        {
            const int sx = mx * 4;
            const int sumY =
                yRow0[sx] + yRow0[sx + 1] + yRow0[sx + 2] + yRow0[sx + 3] +
                yRow1[sx] + yRow1[sx + 1] + yRow1[sx + 2] + yRow1[sx + 3] +
                yRow2[sx] + yRow2[sx + 1] + yRow2[sx + 2] + yRow2[sx + 3] +
                yRow3[sx] + yRow3[sx + 1] + yRow3[sx + 2] + yRow3[sx + 3];
            const int Y = (sumY + 8) >> 4;

            const int uvx = mx * 4; // 2 interleaved UV pairs = 4 bytes
            const int U = ((uvRow0[uvx] + uvRow0[uvx + 2] +
                            uvRow1[uvx] + uvRow1[uvx + 2] + 2) >> 2) - 128;
            const int V = ((uvRow0[uvx + 1] + uvRow0[uvx + 3] +
                            uvRow1[uvx + 1] + uvRow1[uvx + 3] + 2) >> 2) - 128;

            // Limited-range BT.709 integer conversion
            const int c = std::max(0, Y - 16) * 298;
            const int r = (c + (459 * V) + 128) >> 8;
            const int g = (c - (55 * U) - (136 * V) + 128) >> 8;
            const int b = (c + (541 * U) + 128) >> 8;

            dst[0] = static_cast<uint8_t>(std::clamp(r, 0, 255));
            dst[1] = static_cast<uint8_t>(std::clamp(g, 0, 255));
            dst[2] = static_cast<uint8_t>(std::clamp(b, 0, 255));
            dst += 3;
        }
    }

    return onSample ? onSample(sample) : true;
}

bool HwScaledFrameReader::scanStream(const SampleCallback &cb,
                                     const std::function<bool()> &isLiveCallback)
{
    if (!m_fmtCtx || !m_vDecCtx)
        return false;

    AVPacket *pkt       = av_packet_alloc();
    AVFrame  *decFrame  = av_frame_alloc();
    AVFrame  *filtFrame = av_frame_alloc();
    AVStream *vs        = m_fmtCtx->streams[m_videoStream];

    std::deque<PendingSampleMeta> pendingMeta;
    constexpr size_t kAsyncDepth = 2;

    auto calcRelPts = [&](const AVFrame *frm, uint64_t idx) -> double
    {
        if (frm->best_effort_timestamp != AV_NOPTS_VALUE)
        {
            if (m_firstVideoPts == AV_NOPTS_VALUE)
                m_firstVideoPts = frm->best_effort_timestamp;
            return static_cast<double>(frm->best_effort_timestamp - m_firstVideoPts) *
                   av_q2d(vs->time_base);
        }
        return static_cast<double>(idx) / m_fps;
    };

    bool hadError = false;
    int consecutiveSinkErrs = 0;
    int totalSinkErrs = 0;
    auto drainSink = [&](bool drainAll) -> bool
    {
        while (pendingMeta.size() > (drainAll ? 0 : kAsyncDepth))
        {
            const int ret = av_buffersink_get_frame(m_bufferSinkCtx, filtFrame);
            if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF)
                break;
            if (ret < 0)
            {
                std::array<char,AV_ERROR_MAX_STRING_SIZE> errBuf {};
                av_strerror(ret, errBuf.data(), errBuf.size());
                LOG(VB_COMMFLAG, LOG_WARNING, LOC +
                    QString("buffersink error: %1 (%2); resetting filter graph")
                    .arg(errBuf.data()).arg(ret));

                if (m_usingHw && ++totalSinkErrs == 3)
                {
                    LOG(VB_COMMFLAG, LOG_WARNING, LOC +
                        "Repeated hardware filter errors detected. The GPU "
                        "may be overloaded; consider scheduling fewer "
                        "concurrent jobs or using a more powerful/dedicated "
                        "GPU (AICommDetectDevice | AICommDetectHwDevice).");
                }

                pendingMeta.clear();
                if (m_filterGraph)
                    avfilter_graph_free(&m_filterGraph);
                m_bufferSrcCtx  = nullptr;
                m_bufferSinkCtx = nullptr;
                m_filterInFmt   = AV_PIX_FMT_NONE;
                if (m_vDecCtx)
                    avcodec_flush_buffers(m_vDecCtx);

                if (++consecutiveSinkErrs >= 5)
                    return false;

                return true;
            }

            consecutiveSinkErrs = 0;
            const PendingSampleMeta meta = pendingMeta.front();
            pendingMeta.pop_front();
            const bool cont = emitFilteredFrame(filtFrame, meta, cb);
            av_frame_unref(filtFrame);
            if (!cont)
                return false;
        }
        return true;
    };

    constexpr int64_t kLiveReadMargin = int64_t{2} * 1024 * 1024;
    int64_t cachedFileSize = 0;

    bool keepGoing = true;
    while (keepGoing)
    {
        if (m_fmtCtx->pb && isLiveCallback)
        {
            const int64_t pos = avio_tell(m_fmtCtx->pb);
            if (pos >= 0 && (cachedFileSize - pos) < kLiveReadMargin)
            {
                if (m_mediaBuf)
                {
                    cachedFileSize = m_mediaBuf->GetRealFileSize();
                }
                else if (m_fmtCtx->url)
                {
                    struct stat st {};
                    if (::stat(m_fmtCtx->url, &st) == 0)
                        cachedFileSize = st.st_size;
                }

                if ((cachedFileSize - pos) < kLiveReadMargin && isLiveCallback())
                {
                    std::this_thread::sleep_for(std::chrono::seconds(1));
                    continue;
                }
            }
        }

        int ret = av_read_frame(m_fmtCtx, pkt);
        if (ret == AVERROR_EOF || ret == AVERROR(EAGAIN))
        {
            if (isLiveCallback && isLiveCallback())
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(250));
                if (m_fmtCtx->pb)
                {
                    m_fmtCtx->pb->eof_reached = 0;
                    m_fmtCtx->pb->error       = 0;
                }
                continue;
            }
            break;
        }
        if (ret < 0)
        {
            std::array<char,AV_ERROR_MAX_STRING_SIZE> errBuf {};
            av_strerror(ret, errBuf.data(), errBuf.size());
            LOG(VB_COMMFLAG, LOG_WARNING, LOC +
                QString("av_read_frame stopped early: %1 (%2)")
                    .arg(errBuf.data()).arg(ret));
            break;
        }

        if (pkt->stream_index == m_videoStream)
        {
            if (avcodec_send_packet(m_vDecCtx, pkt) >= 0)
            {
                while (keepGoing &&
                       avcodec_receive_frame(m_vDecCtx, decFrame) >= 0)
                {
                    const uint64_t curIdx = m_decodedFrames++;
                    const double relSec   = calcRelPts(decFrame, curIdx);

                    if ((curIdx % static_cast<uint64_t>(m_frameStride)) == 0)
                    {
                        const auto fmt = static_cast<AVPixelFormat>(decFrame->format);
                        if ((!m_filterGraph || fmt != m_filterInFmt) &&
                            (!initFilterGraph(decFrame)))
                        {
                            hadError  = true;
                            keepGoing = false;
                            av_frame_unref(decFrame);
                            break;
                        }

                        if (av_buffersrc_add_frame_flags(
                                m_bufferSrcCtx, decFrame,
                                AV_BUFFERSRC_FLAG_KEEP_REF) >= 0)
                        {
                            pendingMeta.push_back({curIdx, relSec,
                                                   m_lastAudioDb,
                                                   m_lastAudioCh,});
                            if (!drainSink(false))
                                keepGoing = false;
                        }
                    }

                    if (!m_fullSpeed && m_throttleMs > 0 && (curIdx % 30 == 0))
                        std::this_thread::sleep_for(std::chrono::milliseconds(m_throttleMs));

                    av_frame_unref(decFrame);
                }
            }
        }
        else if ((pkt->stream_index == m_audioStream && m_aDecCtx) &&
                 (avcodec_send_packet(m_aDecCtx, pkt) >= 0))
        {
            while (avcodec_receive_frame(m_aDecCtx, decFrame) >= 0)
            {
                processAudioFrame(decFrame);
                av_frame_unref(decFrame);
            }
        }
        av_packet_unref(pkt);
    }

    if (keepGoing && m_vDecCtx)
    {
        avcodec_send_packet(m_vDecCtx, nullptr);
        while (keepGoing && avcodec_receive_frame(m_vDecCtx, decFrame) >= 0)
        {
            const uint64_t curIdx = m_decodedFrames++;
            const double relSec   = calcRelPts(decFrame, curIdx);

            if ((m_filterGraph &&
                 (curIdx % static_cast<uint64_t>(m_frameStride)) == 0) &&
                (av_buffersrc_add_frame_flags(m_bufferSrcCtx, decFrame,
                                              AV_BUFFERSRC_FLAG_KEEP_REF) >= 0))

                {
                    pendingMeta.push_back({curIdx, relSec,
                                           m_lastAudioDb, m_lastAudioCh,});
                }

            av_frame_unref(decFrame);
        }

        if (m_bufferSrcCtx)
        {
            if (av_buffersrc_add_frame_flags(m_bufferSrcCtx, nullptr, 0) < 0)
                LOG(VB_COMMFLAG, LOG_DEBUG, LOC +
                    "Filter EOF flush returned error.");
            drainSink(true);
        }
    }

    av_frame_free(&filtFrame);
    av_frame_free(&decFrame);
    av_packet_free(&pkt);
    return !hadError;
}
