// SPDX-License-Identifier: Unlicense
// Created by Scott Theisen, 2026
/* The Unlicense
This is free and unencumbered software released into the public domain.

Anyone is free to copy, modify, publish, use, compile, sell, or
distribute this software, either in source code form or as a compiled
binary, for any purpose, commercial or non-commercial, and by any
means.

In jurisdictions that recognize copyright laws, the author or authors
of this software dedicate any and all copyright interest in the
software to the public domain. We make this dedication for the benefit
of the public at large and to the detriment of our heirs and
successors. We intend this dedication to be an overt act of
relinquishment in perpetuity of all present and future rights to this
software under copyright law.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
IN NO EVENT SHALL THE AUTHORS BE LIABLE FOR ANY CLAIM, DAMAGES OR
OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE,
ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR
OTHER DEALINGS IN THE SOFTWARE.

For more information, please refer to <https://unlicense.org>
*/

#ifndef AV_PLUS_PLUS_DEMUXER_H
#define AV_PLUS_PLUS_DEMUXER_H

extern "C"
{
#include "libavformat/avformat.h"
}

#include <string_view>
#include <utility>

#include "libavplusplusexport.h"
#include "error.h"
#include "packet.h"

namespace AVpp
{

/** @brief C++ smart pointer wrapper of AVFormatContext for demuxing.
You must verify is_open() before calling any member function other than open()
or close().

@sa https://ffmpeg.org/doxygen/trunk/group__lavf__decoding.html
@sa https://ffmpeg.org/doxygen/trunk/structAVFormatContext.html
*/
class AVPP_PUBLIC Demuxer
{
  public:
    Demuxer() = default;
    ~Demuxer() { close(); }
    // not reference counted so delete copy
    // Copy constructor
    Demuxer(const Demuxer& other) = delete;
    // Move constructor
    Demuxer(Demuxer&& other) noexcept : Demuxer() { swap(*this, other); }
    // Copy assignment operator
    Demuxer& operator=(Demuxer other) = delete;
    // Move assignment operator
    Demuxer& operator=(Demuxer&& other) noexcept
    {
        // release resources held by this, but prevent suicide on self-assignment
        Demuxer tmp {std::move(other)};
        swap(*this, tmp);
        return *this;
    }

    friend void swap(Demuxer& a, Demuxer& b) noexcept
    {
        using std::swap;
        swap(a.m_demuxer, b.m_demuxer);
    }

    bool is_open() const { return m_demuxer != nullptr; }
    /**
    Call avformat_open_input() with a nullptr AVFormatContext*, letting libavformat
    allocate the AVFormatContext.  Then call avformat_find_stream_info() on it.
    */
    Error open(const char* url,
               const AVInputFormat* fmt = nullptr,
               AVDictionary** options = nullptr);
    void close() { avformat_close_input(&m_demuxer); }

    Error read_frame(Packet& packet)
    {
        // TODO: Recheck if this is necessary after FF_API_INIT_PACKET is removed
        packet.unref();
        return Error{av_read_frame(m_demuxer, packet.get_packet())};
    }
    Error seek_frame(int stream_index, int64_t timestamp, int flags)
    {
        return Error{av_seek_frame(m_demuxer, stream_index, timestamp, flags)};
    }

    Error flush() { return Error{avformat_flush(m_demuxer)}; }

    /// @note This has a different parameter order than FFmpeg.
    AVProgram* find_program_from_stream(int stream_index, AVProgram* last = nullptr) const
    {
        return av_find_program_from_stream(m_demuxer, last, stream_index);
    }

    /// @note This has a different parameter order than FFmpeg.
    Error find_best_stream(enum AVMediaType type,
                         const struct AVCodec** decoder_ret = nullptr,
                         int wanted_stream_nb = -1,
                         int related_stream = -1,
                         int flags = 0) const
    {
        return Error{av_find_best_stream(m_demuxer, type, wanted_stream_nb,
                                    related_stream, decoder_ret, flags)};
    }

    /**
    @brief Determine if the wrapped AVFormatContext's AVInputFormat matches the given type.
    This tests whether the given string is in the AVFormatContext's AVInputFormat::name
    which is a comma separated list of short names for the format,
    so assume the given string does not contain any commas.
    @param name The short name to test, which cannot contain commas.
    @return True if the wrapped AVFormatContext's AVInputFormat matches the given type.
    */
    bool is_format(std::string_view name) const
    {
        return m_demuxer->iformat != nullptr
#if defined(__cpp_lib_string_contains) && __cpp_lib_string_contains >= 202011L
               && std::string_view{m_demuxer->iformat->name}.contains(name);
#else
               && (std::string_view{m_demuxer->iformat->name}.find(name)
                   != std::string_view::npos);
#endif
    }

    const char* get_url() const { return m_demuxer->url; }
    void dump_format() const { av_dump_format(m_demuxer, 0, get_url(), 0); }

    AVStream* get_stream(int stream_index) const { return m_demuxer->streams[stream_index]; }

  private:
    /** @brief Call avformat_find_stream_info().
    With certain streams, we don't get a complete stream analysis and the video
    codec/frame format is not fully detected. This can have various consequences - from
    failed playback to not enabling hardware decoding (as the frame format is not valid).
    Using a default of 60 seconds should not impact performance as in the vast
    majority of cases the scan is completed within one or two seconds of stream duration.
    @note This can only be called once per AVFormatContext since this frees an
          internal structure.
    @param seconds Maximum number of seconds of the input that will be analyzed.
                   0 will use FFmpeg's heuristics: 5 seconds (7 for mpeg and mpegts,
                   90 for flv) for streams and 30 seconds for subtitles.
    */
    Error find_stream_info(int64_t seconds = 60, AVDictionary** options = nullptr);

    AVFormatContext* m_demuxer {nullptr};
};

} // namespace AVpp
#endif // AV_PLUS_PLUS_DEMUXER_H
