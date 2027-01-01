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

#ifndef AV_PLUS_PLUS_INPUT_H
#define AV_PLUS_PLUS_INPUT_H

#include <QMap>
#include <QString>

#include "libavplusplusexport.h"
#include "demuxer.h"
#include "error.h"

namespace AVpp
{

/** @brief Demux and decode an input using FFmpeg.
*/
class AVPP_PUBLIC Input
{
  public:
    Input() = default;

    /**
    @param[in] url Pathname of file to open.
    @param[out] posMap Map with frame number as key and byte position in stream as value.
    @param[out] durMap Map with frame number as key and time from start in milliseconds
        as value.
    @return An AVERROR code if < 0 or the total number of frames.
    */
    static Error BuildKeyframeIndex(const QString& url,
                                    QMap<long long, long long>& posMap,
                                    QMap<long long, long long>& durMap);

  private:
    Demuxer m_demuxer;
};

} // namespace AVpp
#endif // AV_PLUS_PLUS_INPUT_H
