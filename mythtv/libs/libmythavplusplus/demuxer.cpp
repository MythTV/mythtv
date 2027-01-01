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

#include "demuxer.h"

#include <string_view>
using namespace std::string_view_literals;

#include "libmythbase/mythlogging.h"

namespace AVpp
{

Error Demuxer::open(const char* url, const AVInputFormat* fmt, AVDictionary** options)
{
    LOG(VB_LIBAV, LOG_INFO, QString("Opening %1").arg(url));

    close();

    Error ret {avformat_open_input(&m_demuxer, url, fmt, options)};
    if (ret.isError())
    {
        LOG(VB_LIBAV, LOG_ERR,
            QString("Couldn't open input file for %1, error: %2")
            .arg(QString(url), QString::fromStdString(ret.toString()))
            );
        return ret;
    }

    // Get stream information
    ret = find_stream_info();
    if (ret.isError())
    {
        close();
        return ret;
    }

    // Dump stream information
    dump_format();

    return ret;
}

Error Demuxer::find_stream_info(int64_t seconds, AVDictionary** options)
{
    m_demuxer->max_analyze_duration = seconds * AV_TIME_BASE;
    Error ret {avformat_find_stream_info(m_demuxer, options)};
    if (ret.isError())
    {
        LOG(VB_LIBAV, LOG_ERR,
            QString("Couldn't get stream info for %1, error: %2")
            .arg(QString(get_url()), QString::fromStdString(ret.toString()))
            );
    }
    return ret;
}

} // namespace AVpp
