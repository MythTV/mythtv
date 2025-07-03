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

#include "input.h"

#include <chrono>
using namespace std::chrono_literals;
using std::chrono::duration_cast;
#include <string_view>
using namespace std::string_view_literals;

#include "libmythbase/mythlogging.h"

namespace AVpp
{

Error Input::BuildKeyframeIndex(const QString &file,
                                QMap<long long, long long> &posMap,
                                QMap<long long, long long> &durMap)
{
    LOG(VB_GENERAL, LOG_INFO, "Generating keyframe index");

    Demuxer input;
    Error ret = input.open(file.toLocal8Bit().constData());
    if (ret.isError())
    {
        return ret;
    }

    if (input.is_format("mkv"sv))
    {
        LOG(VB_GENERAL, LOG_INFO, "Seek tables are not required for MKV");
        return Error{AVERROR(EINVAL)};
    }

    Packet packet;
    if (!packet.has_packet())
    {
        return Error{AVERROR(ENOMEM)};
    }

    ret = input.find_best_stream(AVMEDIA_TYPE_VIDEO);
    if (ret.isError())
    {
        LOG(VB_PLAYBACK, LOG_INFO, "No video track found/selected.");
        return ret;
    }
    int stream_index = ret.value();
    int frame_number = 0;
    std::chrono::nanoseconds duration {0ns};
    while (!input.read_frame(packet).isError())
    {
        if (packet.is_stream_index(stream_index))
        {
            if (packet.has_flags(AV_PKT_FLAG_KEY))
            {
                posMap[frame_number] = packet.get_position();
                durMap[frame_number] =
                    duration_cast<std::chrono::milliseconds>(duration).count();
            }
            duration += packet.get_duration_ns(input.get_stream(stream_index));
            frame_number++;
        }
    }

    LOG(VB_GENERAL, LOG_NOTICE, "Keyframe index generated");

    return Error{frame_number};
}

} // namespace AVpp
