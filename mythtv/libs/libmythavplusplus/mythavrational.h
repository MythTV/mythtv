// SPDX-License-Identifier: Unlicense
// Created by Scott Theisen, 2024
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
#ifndef AV_PLUS_PLUS_RATIONAL_H
#define AV_PLUS_PLUS_RATIONAL_H

extern "C"
{
#include "libavutil/rational.h"
}

#include <QString>

#include "libavplusplusexport.h"

/**
C++ wrapper for FFmpeg libavutil AVRational.
*/
class AVPP_PUBLIC MythAVRational
{
  public:
    explicit MythAVRational(int n = 0, int d = 1) : m_q({.num=n, .den=d}) {}
    explicit MythAVRational(AVRational q) : m_q(q) {}
    /**
    @brief Convert a double to a MythAVRational.

    @note This is not an overload of the constructor since that would create
          calls to ambiguous overloads.
    */
    static MythAVRational fromDouble(double d, int64_t max)
    {
        return MythAVRational(av_d2q(d, max));
    }

    AVRational get_q() const { return m_q; }
    /// @brief Convert the rational number to fixed point.
    long long toFixed(long long base) const
    {
        return (base * m_q.num) / m_q.den;
    }
    double toDouble() const { return av_q2d(m_q); }
    QString toString() const
    {
        return QStringLiteral("%1/%2").arg(QString::number(m_q.num), QString::number(m_q.den));
    }

    bool isNonzero() const { return m_q.num != 0; }
    /// @return True, if the denominator is not zero; 0/0 is indeterminate and x/0 is undefined.
    bool isValid() const { return m_q.den != 0; }

    [[nodiscard]] MythAVRational reduce(int64_t max) const
    {
        bool ignore {false};
        return reduce(max, ignore);
    }
    [[nodiscard]] MythAVRational reduce(int64_t max, bool& exact) const
    {
        MythAVRational q;
        exact = av_reduce(&q.m_q.num, &q.m_q.den, m_q.num, m_q.den, max);
        return q;
    }
    [[nodiscard]] MythAVRational invert() const { return MythAVRational(av_inv_q(m_q)); }

    static int cmp(MythAVRational a, MythAVRational b) { return av_cmp_q(a.m_q, b.m_q); }

    MythAVRational& operator+=(MythAVRational rhs);
    MythAVRational& operator-=(MythAVRational rhs);
    MythAVRational& operator*=(MythAVRational rhs);
    MythAVRational& operator/=(MythAVRational rhs);
  private:
    AVRational m_q {.num = 0, .den = 1};
};

inline bool operator==(MythAVRational lhs, MythAVRational rhs) { return MythAVRational::cmp(lhs, rhs) == 0; }
inline bool operator!=(MythAVRational lhs, MythAVRational rhs) { return MythAVRational::cmp(lhs, rhs) != 0; }
inline bool operator< (MythAVRational lhs, MythAVRational rhs) { return MythAVRational::cmp(lhs, rhs) <  0; }
inline bool operator> (MythAVRational lhs, MythAVRational rhs) { return MythAVRational::cmp(lhs, rhs) >  0; }
inline bool operator<=(MythAVRational lhs, MythAVRational rhs) { return MythAVRational::cmp(lhs, rhs) <= 0; }
inline bool operator>=(MythAVRational lhs, MythAVRational rhs) { return MythAVRational::cmp(lhs, rhs) >= 0; }

inline MythAVRational operator+(MythAVRational lhs, MythAVRational rhs)
{
    return MythAVRational(av_add_q(lhs.get_q(), rhs.get_q()));
}

inline MythAVRational operator-(MythAVRational lhs, MythAVRational rhs)
{
    return MythAVRational(av_sub_q(lhs.get_q(), rhs.get_q()));
}

inline MythAVRational operator*(MythAVRational lhs, MythAVRational rhs)
{
    return MythAVRational(av_mul_q(lhs.get_q(), rhs.get_q()));
}

inline MythAVRational operator/(MythAVRational lhs, MythAVRational rhs)
{
    return MythAVRational(av_div_q(lhs.get_q(), rhs.get_q()));
}

inline MythAVRational& MythAVRational::operator+=(MythAVRational rhs) { return *this = operator+(*this, rhs); }
inline MythAVRational& MythAVRational::operator-=(MythAVRational rhs) { return *this = operator-(*this, rhs); }
inline MythAVRational& MythAVRational::operator*=(MythAVRational rhs) { return *this = operator*(*this, rhs); }
inline MythAVRational& MythAVRational::operator/=(MythAVRational rhs) { return *this = operator/(*this, rhs); }
#endif // AV_PLUS_PLUS_RATIONAL_H
