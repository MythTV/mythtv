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
#include "packet.h"

#include <chrono>
using namespace std::chrono_literals;

extern "C" {
#include "libavformat/avformat.h"
}

#include "libmythbase/mythlogging.h"

#include "rational.h"

namespace AVpp
{

AVPacket* Packet::alloc()
{
    AVPacket* packet = av_packet_alloc();
    if (packet == nullptr)
    {
        LOG(VB_LIBAV, LOG_ERR, "av_packet_alloc() failed to allocate memory.");
        return nullptr;
    }
    return packet;
}

Error Packet::ref(const AVPacket* packet)
{
    unref();
    if (packet == nullptr)
    {
        return Error{0};
    }
    Error ret {av_packet_ref(m_packet, packet)};
    if (ret.isError())
    {
        LOG(VB_LIBAV, LOG_ERR, QString("av_packet_ref() failed: %1").
            arg(QString::fromStdString(ret.toString()))
            );
    }
    return ret;
}

std::chrono::nanoseconds Packet::get_duration_ns(const AVStream* st) const
{
    // The ffmpeg libraries represent a frame interval of a
    // 59.94fps video as 1501/90000 seconds, when it should
    // actually be 1501.5/90000 seconds.
    Rational pkt_dur {static_cast<int>(m_packet->duration)};
    pkt_dur *= Rational(st->time_base);
    if (pkt_dur == Rational(1501, 90000))
        pkt_dur = Rational(1001, 60000); // 1501.5/90000
    constexpr std::chrono::nanoseconds k_s_in_ns {1s};
    return std::chrono::nanoseconds{pkt_dur.toFixed(k_s_in_ns.count())};
}

} // namespace AVpp
