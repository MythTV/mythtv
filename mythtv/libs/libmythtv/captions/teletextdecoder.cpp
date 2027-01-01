/* =============================================================
 * File  : vbidecoder.cpp
 * Author: Frank Muenchow <beebof@gmx.de>
 *         Martin Barnasconi
 * Date  : 2005-10-25
 *
 * This program is free software; you can redistribute it
 * and/or modify it under the terms of the GNU General
 * Public License as published by the Free Software Foundation;
 * either version 2, or (at your option)
 * any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * ============================================================= */
#include <cctype>
#include <cstdint>
#include <cstring>

extern "C" {
#include <cinttypes>
}

#include "captions/teletextdecoder.h"
#include "captions/teletextreader.h"
#include "vbilut.h"

/** \fn TeletextDecoder::Decode(const unsigned char*, int)
 *  \brief Decodes teletext data
 *
 *  \param buf Points to the teletext data
 *  \param vbimode VBI-Mode (as defined in vbilut.h)
 */
void TeletextDecoder::Decode(const unsigned char *buf, int vbimode)
{
    int err = 0;
    int latin1 = -1;
    int pagenum = 0;
    int subpagenum = 0;
    int lang = 0;
    int flags = 0;
    uint magazine = 0;
    uint packet = 0;
    uint header = 0;

    if (!m_teletextReader)
        return;

    m_decoderType = vbimode;

    switch (vbimode)
    {
        case VBI_IVTV:
            header = hamm16(buf, &err);

            if (err & 0xf000)
                return; // error in data header

            magazine = header & 7;
            packet = (header >> 3) & 0x1f;

            buf += 2;
            break;

        case VBI_DVB:
        case VBI_DVB_SUBTITLE:
            // zahl1 = hamm84(buf,&err) * 16 + hamm84(buf+1,&err);

            magazine = 0;
            if (buf[0] & 0x40)
                magazine += 1;
            if (buf[0] & 0x10)
                magazine += 2;
            if (buf[0] & 0x04)
                magazine += 4;

            packet = 0;
            if (buf[0] & 0x01)
                packet += 1;
            if (buf[1] & 0x40)
                packet += 2;
            if (buf[1] & 0x10)
                packet += 4;
            if (buf[1] & 0x04)
                packet += 8;
            if (buf[1] & 0x01)
                packet += 16;

            if (err == 1)
                return;  // error in data header

            buf += 2;
            break;

        default:
            return; // error in vbimode
    }

    int b1=0;
    int b2=0;
    int b3=0;
    int b4=0;
    if (packet == 0) // Page Header
    {
        switch (vbimode)
        {
            case VBI_IVTV:
                b1 = hamm16(buf, &err);// page number
                b2 = hamm16(buf+2, &err);// subpage number + flags
                b3 = hamm16(buf+4, &err);// subpage number + flags
                b4 = hamm16(buf+6, &err);// language code + more flags
                if (err & 0xf000)
                    return;

                break;

            case VBI_DVB:
            case VBI_DVB_SUBTITLE:
                b1 = (hamm84(buf+1, &err)*16)+hamm84(buf, &err);
                b2 = (hamm84(buf+3, &err)*16)+hamm84(buf+2, &err);
                b3 = (hamm84(buf+5, &err)*16)+hamm84(buf+4, &err);
                b4 = (hamm84(buf+7, &err)*16)+hamm84(buf+6, &err);
                if (err == 1)
                    return;

                break;

            default:
                return; // error in vbimode
        }

        // Skip all pages with page number digits not in range 0 to 9.
        // Note that page numbers are hexadecimal values, but only decimal digits are valid.
        // See also ETSI EN 300 706 V1.2.1 (2003-04) paragraph 7.2.2.
        if ((b1 & 0x0F) > 0x9 || (b1 >> 4) > 0x9)
            return;

        subpagenum= (b2 + (b3 * 256)) & 0x3f7f;
        pagenum = ((magazine ? magazine : 8)*256) + b1;

        lang = "\0\4\2\6\1\5\3\7"[b4 >> 5] + (latin1 ? 0 : 8);
        flags = b4 & 0x1F;
        flags |= b3 & 0xC0;
        flags |= (b2 & 0x80) >> 2;
        m_teletextReader->AddPageHeader(pagenum, subpagenum, buf,
                                        vbimode, lang, flags);
    }
    else // Page Data
    {
        m_teletextReader->AddTeletextData((magazine ? magazine : 8), packet,
                                          buf, vbimode);
    }
}
