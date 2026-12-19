#ifndef HWSCALEDFRAMEREADER_H
#define HWSCALEDFRAMEREADER_H

// C++ headers
#include <cstdint>
#include <functional>
#include <vector>

// Qt headers
#include <QChar>
#include <QString>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavfilter/avfilter.h>
#include <libavformat/avformat.h>
#include <libavutil/hwcontext.h>
}

class MythMediaBuffer;

struct ScaledVideoSample
{
    uint64_t             frameNumber {0};
    double               ptsSeconds  {0.0};
    int                  audioChans  {0};
    float                audioRmsDb  {-90.0F};
    std::vector<uint8_t> rgb48x27;
    std::vector<uint8_t> luma192x108;
    std::vector<uint8_t> uv96x54;
};

class HwScaledFrameReader
{
  public:
    static constexpr int kScaleW = 192;
    static constexpr int kScaleH = 108;
    static constexpr int kModelW = 48;
    static constexpr int kModelH = 27;

    HwScaledFrameReader() = default;
    ~HwScaledFrameReader();

    HwScaledFrameReader(const HwScaledFrameReader&) = delete;
    HwScaledFrameReader& operator=(const HwScaledFrameReader&) = delete;

    bool open(const QString &filename, const QString &hwDevicePref,
              bool fullSpeed, int throttleMs = 0);
    void close();

    using SampleCallback = std::function<bool(const ScaledVideoSample&)>;
    bool scanStream(const SampleCallback &cb,
                    const std::function<bool()> &isLiveCallback = nullptr);

    uint64_t totalDecodedFrames() const { return m_decodedFrames; }
    double   frameRate()          const { return m_fps; }
    double   durationSeconds()    const { return m_durationSecs; }
    bool     usingHwAccel()       const { return m_usingHw; }

private:
    struct PendingSampleMeta
    {
        uint64_t frameNumber {0};
        double   ptsSeconds  {0.0};
        float    audioRmsDb  {-90.0F};
        int      audioChans  {0};
    };

    static int     avioReadPacket(void *opaque, uint8_t *buf, int bufSize);
    static int64_t avioSeek(void *opaque, int64_t offset, int whence);

    bool initHardwareDecoder(const AVCodec *codec, const QString &hwDevicePref);
    bool initFilterGraph(const AVFrame *srcFrame);
    void processAudioFrame(const AVFrame *aframe);
    static bool emitFilteredFrame(const AVFrame *filtFrame,
                           const PendingSampleMeta &meta,
                           const SampleCallback &onSample);

    MythMediaBuffer *m_mediaBuf     {nullptr};
    AVIOContext     *m_avioCtx      {nullptr};
    uint8_t         *m_avioBuf      {nullptr};
    AVFormatContext *m_fmtCtx       {nullptr};
    AVCodecContext  *m_vDecCtx      {nullptr};
    AVCodecContext  *m_aDecCtx      {nullptr};
    AVBufferRef     *m_hwDeviceCtx  {nullptr};
    AVFilterGraph   *m_filterGraph  {nullptr};
    AVFilterContext *m_bufferSrcCtx {nullptr};
    AVFilterContext *m_bufferSinkCtx{nullptr};

    int              m_videoStream  {-1};
    int              m_audioStream  {-1};
    AVPixelFormat    m_hwPixFmt     {AV_PIX_FMT_NONE};
    AVPixelFormat    m_filterInFmt  {AV_PIX_FMT_NONE};
    bool             m_usingHw      {false};
    bool             m_fullSpeed    {true};
    int              m_throttleMs   {0};

    double           m_fps          {29.97};
    double           m_durationSecs {0.0};
    int              m_frameStride  {1};
    int64_t          m_firstVideoPts{AV_NOPTS_VALUE};
    uint64_t         m_decodedFrames{0};

    int              m_lastAudioCh  {0};
    float            m_lastAudioDb  {-90.0F};
};

#endif // HWSCALEDFRAMEREADER_H
