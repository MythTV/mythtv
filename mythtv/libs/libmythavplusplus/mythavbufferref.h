// SPDX-License-Identifier: Unlicense
// Created by Scott Theisen, 2022-2025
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
#ifndef AV_PLUS_PLUS_BUFFERREF_H
#define AV_PLUS_PLUS_BUFFERREF_H

#include <utility>

// FFmpeg
extern "C" {
#include "libavutil/buffer.h"
}

#include "libavplusplusexport.h"

/**
@brief C++ wrapper for AVBufferRef.

Using this avoids littering the code with manual memory management.

You must verify that the instance has_buffer() before calling any other function.
*/
class AVPP_PUBLIC MythAVBufferRef {
  public:
    /**
    @param buf The AVBufferRef* to reference, may be NULL.
    */
    explicit MythAVBufferRef(const AVBufferRef* buf = nullptr) : m_buffer(ref(buf)) {}
    ~MythAVBufferRef() { unref(); }

    // Copy constructor
    MythAVBufferRef(const MythAVBufferRef& other) : MythAVBufferRef(other.m_buffer) {}
    // Move constructor
    MythAVBufferRef(MythAVBufferRef&& other) noexcept : MythAVBufferRef() { swap(*this, other); }
    // Copy assignment operator
    MythAVBufferRef& operator=(MythAVBufferRef other)
    {
        swap(*this, other);
        return *this;
    }
    // Move assignment operator
    MythAVBufferRef& operator=(MythAVBufferRef&& other) noexcept
    {
        // release resources held by this, but prevent suicide on self-assignment
        MythAVBufferRef tmp {std::move(other)};
        swap(*this, tmp);
        return *this;
    }

    friend void swap(MythAVBufferRef& a, MythAVBufferRef& b) noexcept
    {
        std::swap(a.m_buffer, b.m_buffer);
    }

    bool has_buffer()       { return m_buffer != nullptr; }

    const uint8_t*  data()  { return m_buffer->data; }
    size_t          size()  { return m_buffer->size; }
  private:
    static AVBufferRef* ref(const AVBufferRef* buf);
    void unref() { av_buffer_unref(&m_buffer); }

    AVBufferRef* m_buffer {nullptr};
};

#endif // AV_PLUS_PLUS_BUFFERREF_H
