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
#ifndef AV_PLUS_PLUS_PACKET_H
#define AV_PLUS_PLUS_PACKET_H

#include <chrono>
#include <utility>

// FFmpeg
extern "C" {
#include "libavformat/avformat.h"
#include "libavcodec/packet.h"
}

#include "libavplusplusexport.h"
#include "error.h"

namespace AVpp
{

/**
@brief C++ wrapper for AVPacket.

Using this avoids littering the code with manual memory management.

You must verify that the instance has_packet() before calling any other function.

@sa https://ffmpeg.org/doxygen/trunk/group__lavc__packet.html
@sa https://ffmpeg.org/doxygen/trunk/structAVPacket.html
*/
class AVPP_PUBLIC Packet {
  public:
    /**
    @param packet The AVPacket* to reference, may be NULL.
    */
    explicit Packet(const AVPacket* packet = nullptr) :
        m_packet(alloc())
    {
        if (has_packet())
        {
            ref(packet);
        }
    }
    ~Packet() { av_packet_free(&m_packet); }

    // Copy constructor
    Packet(const Packet& other) : Packet(other.m_packet) {}
    // Move constructor
    Packet(Packet&& other) noexcept : Packet() { swap(*this, other); }
    // Copy assignment operator
    Packet& operator=(Packet other)
    {
        swap(*this, other);
        return *this;
    }
    // Move assignment operator
    Packet& operator=(Packet&& other) noexcept
    {
        // release resources held by this, but prevent suicide on self-assignment
        Packet tmp {std::move(other)};
        swap(*this, tmp);
        return *this;
    }

    friend void swap(Packet& a, Packet& b) noexcept
    {
        using std::swap;
        swap(a.m_packet, b.m_packet);
    }

    bool      has_packet() const { return m_packet != nullptr; }
    AVPacket* get_packet() const { return m_packet; }

    Error ref(const AVPacket* packet);
    void  unref() { av_packet_unref(m_packet); }

    /** @brief Calculate packet duration in nanoseconds.
    @param[in] st AVStream which this packet is part of.
    */
    std::chrono::nanoseconds get_duration_ns(const AVStream* st) const;
    /// Test the wrapped packets flags against the given combination of `AV_PKT_FLAG`s.
    bool has_flags(int flags) const
    {
        return (m_packet->flags & flags) == flags;
    }
    /// Get byte position in stream, -1 if unknown.
    int64_t get_position() const { return m_packet->pos; }
    int get_stream_index() const { return m_packet->stream_index; }
    bool is_stream_index(int stream_index) const
    {
        return get_stream_index() == stream_index;
    }

    AVPacketSideData get_side_data(enum AVPacketSideDataType type) const
    {
        AVPacketSideData ret {.data = nullptr, .size = 0, .type = type};
        ret.data = av_packet_get_side_data(m_packet, type, &ret.size);
        return ret;
    }

  private:
    static AVPacket* alloc();

    AVPacket* m_packet {nullptr};
};

} // namespace AVpp
#endif // AV_PLUS_PLUS_PACKET_H
