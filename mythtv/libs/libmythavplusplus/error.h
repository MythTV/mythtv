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

#ifndef AV_PLUS_PLUS_ERROR_H
#define AV_PLUS_PLUS_ERROR_H

#include <string>

extern "C" {
#include "libavutil/error.h"
}

#include "libavplusplusexport.h"

namespace AVpp
{

/** @brief AVpp::Error wraps the `int` return values of FFmpeg's functions.
AVpp::Error wraps the `int` return values of FFmpeg's functions, which provides
greater context for the meaning of the `int` and allows creating methods to
conviniently interact with an AVERROR.
*/
class AVPP_PUBLIC Error
{
  public:
    explicit Error(int error) : m_error(error) {}

    int  value()    const { return m_error; }
    bool isError()  const { return m_error <  0; }
    bool isEAGAIN() const { return m_error == AVERROR(EAGAIN); }
    bool isEOF()    const { return m_error == AVERROR_EOF; }
    /**
    A C++ equivalent to av_make_error_string() which does not need an input
    buffer, similar to FFmpeg's av_err2str() macro.
    */
    std::string toString() const
    {
        // must use () to select correct constructor
        auto errbuf = std::string(AV_ERROR_MAX_STRING_SIZE, '\0');
        av_strerror(m_error, errbuf.data(), errbuf.size());
        errbuf.resize(errbuf.find('\0'));
        return errbuf;
    }
  private:
    int m_error {0};
};

} // namespace AVpp
#endif // AV_PLUS_PLUS_ERROR_H
