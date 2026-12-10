// -*- Mode: c++ -*-
// Copyright (c) 2003-2004, Daniel Thor Kristjansson
#ifndef ATSC_DESCRIPTORS_H
#define ATSC_DESCRIPTORS_H

#include <array>
#include <cstddef>
#include <vector>

#include <QString>
#include <QMap>

#include "mpegdescriptors.h"

class MTV_PUBLIC MultipleStringStructure
{
  public:
    explicit MultipleStringStructure(const unsigned char *data) : m_data(data)
    {
        Parse();
    }

    uint StringCount(void) const { return m_data[0]; }
    //uimsbf for (i= 0;i< number_strings;i++) {
    //  ISO_639_language_code 24;
    int LanguageKey(uint i) const
    {
        const unsigned char *p = Offset(i,-1);
        return (p != nullptr) ? iso639_str3_to_key(p) : 0;
    }
    QString LanguageString(uint i) const
        { return iso639_key_to_str3(LanguageKey(i)); }
    int CanonicalLanguageKey(uint i) const
        { return iso639_key_to_canonical_key(LanguageKey(i)); }
    QString CanonicalLanguageString(uint i) const
        { return iso639_key_to_str3(CanonicalLanguageKey(i)); }
    //   uimsbf cc_type         1  3.0

    //  uimsbf number_segments 8;
    uint SegmentCount(uint i) const
    {
        const unsigned char *p = Offset(i,-1);
        return (p != nullptr) ? p[3] : 0;
    }

    //  uimsbf for (j=0;j<number_segments;j++) {
    //    compression_type 8;
    uint CompressionType(uint i, uint j) const
    {
        const unsigned char *p = Offset(i,j);
        return (p != nullptr) ? p[0] : 0;
    }
    QString CompressionTypeString(uint i, uint j) const;
    //    uimsbf mode 8;
    int Mode(int i, int j) const
    {
        const unsigned char *p = Offset(i,j);
        return (p != nullptr) ? p[1] : 0;
    }
    //    uimsbf number_bytes 8;
    int Bytes(int i, int j) const
    {
        const unsigned char *p = Offset(i,j);
        return (p != nullptr) ? p[2] : 0;
    }
    //    uimsbf for (k= 0;k<number_bytes;k++)
    //      compressed_string_byte [k] 8 bslbf;
    //  }
    //}

    uint GetIndexOfBestMatch(QMap<uint,uint> &langPrefs) const;
    QString GetBestMatch(QMap<uint,uint> &langPrefs) const;

    QString GetSegment(uint i, uint j) const;
    QString GetFullString(uint i) const;

    void Parse(void) const;

    QString toString() const;

  private:
    static QString Uncompressed(const unsigned char *buf, int len, int mode);
    static uint Index(int i, int j) { return (i<<8)|(j&0xff); }
    const unsigned char *Offset(int i, int j) const
        { return m_ptrs.value(Index(i,j)); }

  private:
    const unsigned char *m_data;
    mutable QMap<int, const unsigned char*> m_ptrs;
};

class CaptionServiceDescriptor : public MPEGDescriptor
{
  public:
    explicit CaptionServiceDescriptor(const unsigned char *data, int len = 300) :
        MPEGDescriptor(data, len, DescriptorID::caption_service)
    {
    }
    //       Name             bits  loc  expected value
    // descriptor_tag           8   0.0       0x86
    // descriptor_length        8   1.0
    // reserved                 3   2.0       0x07
    // number_of_services       5   2.3
    uint ServicesCount() const { return m_data[2]&0x1f; }
    //uimsbf for (i=0;i<number_of_services;i++) {
    //   language             8*3  0.0
    int LanguageKey(int i) const
        { return iso639_str3_to_key(Service(i)); }
    QString LanguageString(int i) const
        { return iso639_key_to_str3(LanguageKey(i)); }
    int CanonicalLanguageKey(int i) const
        { return iso639_key_to_canonical_key(LanguageKey(i)); }
    QString CanonicalLanguageString(int i) const
        { return iso639_key_to_str3(CanonicalLanguageKey(i)); }
    //   uimsbf cc_type         1  3.0
    bool Type(int i) const
        { return ((Service(i)[3]>>7) & 1) != 0; }
    //   bslbf reserved         1  3.1           1
    //   if (cc_type==line21) {
    //      reserved            5  3.2        0x1f
    //      line21_field        1  3.7
    bool Line21Field(int i) const
        { return bool(Service(i)[3] & 1); }
    //   } else
    //      cap_service_number  6  3.2
    int CaptionServiceNumber(int i) const
        { return Service(i)[3] & 0x3f; }
    //   easy_reader            1  4.0
    bool EasyReader(int i) const
        { return bool((Service(i)[4]>>7) & 1); }
    //   wide_aspect_ratio      1  4.1
    bool WideAspectRatio(int i) const
        { return bool((Service(i)[4]>>6) & 1); }
    //   reserved              14  4.2      0x3fff
    //}                            6.0
    QString toString() const override; // MPEGDescriptor

  private:
    const unsigned char *Service(int i) const
    {
        return m_data + 3 + (static_cast<ptrdiff_t>(6 * i));
    }

};

class ContentAdvisoryDescriptor : public MPEGDescriptor
{
  public:
    explicit ContentAdvisoryDescriptor(const unsigned char *data, int len = 300) :
        MPEGDescriptor(data, len, DescriptorID::content_advisory)
    {
    }
    //       Name             bits  loc  expected value
    // descriptor_tag           8   0.0       0x87
    // descriptor_length        8   1.0
    // reserved                 2   2.0       0x03
    // rating_region_count      6   2.2
    uint RatingRegionCount(void) const { return m_data[2] & 0x3f; }
    // for (i=0; i<rating_region_count; i++) {
    //   rating_region          8 x+0.0
    uint RatingRegion(uint i) const
        { return region(i)[0]; }
    //   rated_dimensions       8 x+1.0
    uint RatedDimensions(uint i) const
        { return region(i)[1]; }
    //   for (j=0;j<rated_dimensions;j++) {
    //     rating_dimension_j   8 y+0.0
    uint RatingDimension(uint i, uint j) const
        { return region(i)[2 + (2 * j)]; }
    //     reserved             4 y+1.0       0x0f
    //     rating_value         4 y+1.4
    uint RatingValue(uint i, uint j) const
        { return region(i)[2 + (2 * j) + 1] & 0xf; }
    //   }
    //   rating_desc_length     8 x+2+(rated_dimensions*2)+0.0
    uint RatingDescriptionLength(uint i) const
    {
        const unsigned char *ret = region(i);
        ret += 2 + (ret[1] * 2);
        return *ret;
    }
    //   rating_desc_text         x+2+(rated_dimensions*2)+1.0
    MultipleStringStructure RatingDescription(uint i) const
    {
        const unsigned char *data = region(i);
        data += 2 + (data[1] * 2) + 1;
        return MultipleStringStructure(data);
    }
    // }

    QString toString() const override; // MPEGDescriptor
  protected:
    const unsigned char *region(int n) const
    {
        const unsigned char *ret = m_data + 2;
        for (int i = 0; i < n; i++)
        {
            ret += 2 + (ret[1] * 2); // rating_region + rated_dimensions and values
            ret += 1 + ret[1]; // rating_description_length + rating_description_text()
        }
        return ret;
    }
};

class ComponentNameDescriptor : public MPEGDescriptor
{
  public:
    explicit ComponentNameDescriptor(const unsigned char *data, int len = 300) :
        MPEGDescriptor(data, len, DescriptorID::component_name)
    {
    }
    MultipleStringStructure ComponentNameStrings() const
    {
        return MultipleStringStructure(m_data+2);
    }
    QString toString() const override // MPEGDescriptor
    {
        return QString("Component Name Descriptor %1")
            .arg(ComponentNameStrings().toString());
    }
};


// a_52a.pdf p120, Table A2
class AC3AudioStreamDescriptor : public MPEGDescriptor
{
  public:
    explicit AC3AudioStreamDescriptor(const unsigned char *data, int len = 300) :
        MPEGDescriptor(data, len, DescriptorID::ac3_audio_stream) { }
    // descriptor_tag                        8   0.0   0x81
    // sample_rate_code                      3   2.0
    uint SampleRateCode(void) const { return (m_data[2]>>5)&7; }
    QString SampleRateCodeString(void) const;
    // bsid                                  5   2.3
    uint bsid(void) const { return m_data[2]&0x1f; }
    // bit_rate_code                         6   3.0
    uint BitRateCode(void) const { return (m_data[3]>>2)&0x3f; }
    QString BitRateCodeString(void) const;
    // surround_mode                         2   3.6
    uint SurroundMode(void) const { return m_data[3]&3; }
    QString SurroundModeString(void) const;
    /*
      000 Major ?
      001 Major ?
      010-111 Minor
      111 Karaoke Mode if acmod >= 0x2. a_52a.pdf p130
    */
    // bsmod                                 3   4.0
    uint BasicServiceMode(void) const { return (m_data[4]>>5)&7; }
    // num_channels                          4   4.3
    uint Channels(void) const { return (m_data[4]>>1)&0xf; }
    QString ChannelsString(void) const;

    // full service that can be presented alone to listener?
    // full_svc                              1   4.7
    bool FullService(void) const { return bool(m_data[4]&1); }

    // langcod                               8   5.0
    // ignore for language specification
    uint LanguageCode(void) const { return m_data[5]; }
    // if(num_channels==0) /* 1+1 mode */
    //   langcod2                            8   6.0
    // ignore for language specification
    uint LanguageCode2(void) const { return m_data[6]; }

    // if(bsmod<2) {
    //  mainid                               3   7.0/6.0
    uint MainID(void) const
    {
        return m_data[(Channels()==0)?7:6]>>5;
    }
    //  reserved                             5   7.3/6.3
    //uint reserved(void) const { return _data[7]&0x1f; }
    // } else asvcflags                      8   7.0/6.0
    uint AServiceFlags(void) const
    {
        return m_data[(Channels()==0)?7:6];
    }

    // textlen                               7   8.0/7.0
    uint TextLength(void) const
    {
        return m_data[(Channels()==0)?8:7]>>1;
    }

    /* If this bit is a  1 , the text is encoded as 1-byte characters
       using the ISO Latin-1 alphabet (ISO 8859-1). If this bit is a 0,
       the text is encoded with 2-byte unicode characters. */
    // text_code 1 bslbf
    bool IsTextLatin1(void) const
    {
        return bool(m_data[(Channels()==0)?8:7]&1);
    }
    // for(i=0; i<M; i++) {
    //        text[i] 8 bslbf
    // }

    // NOLINTNEXTLINE(readability-convert-member-functions-to-static)
    QString Text(void) const
    { // TODO
#if 0
        char *tmp = new char[TextLength()+2];
        if (IsTextLatin1())
        {
            memcpy(tmp, &m_data[(Channels()==0)?9:8], TextLength());
            tmp[TextLength()]=0;
            for (uint i=0; i<TextLength(); i++)
                if (!tmp[i]) tmp[i]='H';
            QString str(tmp);
            delete[] tmp;
            return str;
        }
        else
        {
            QString str; int len = TextLength();
            const unsigned char *buf = (&m_data[(Channels()==0)?9:8]);
            const unsigned short* ustr =
                reinterpret_cast<const unsigned short*>(buf);
            for (int j=0; j<(len>>1); j++)
                str.append( QChar( (ustr[j]<<8) | (ustr[j]>>8) ) );
            return str;
        }
#endif
        return {"TODO"};
    }
    // for(i=0; i<N; i++) {
    //   additional_info[i] Nx8 bslbf
    // }

    QString toString() const override; // MPEGDescriptor
};

/** \class ContentIdentifierDescriptor
 *   This is something like an ISBN for %TV shows.
 *   See also: a_57a.pdf page6 Tables 6.1, 6.2, and 7.1
 */
class ContentIdentifierDescriptor : public MPEGDescriptor
{
    explicit ContentIdentifierDescriptor(const unsigned char *data, int len = 300) :
        MPEGDescriptor(data, len, DescriptorID::atsc_content_identifier) { }
    // descriptor_tag                        8   0.0  0xB6
    // descriptor_length                     8   1.0
    // content_ID_structure
    //   ID_system                           8   2.0
    //        0x00 ISAN (ISO 15706[1])
    //        0x01 V-ISAN (ISO 20925-1[2])
    //        0x02-0xFF ATSC Reserved
    //   ID_length                           8   3.0
    //   content_identifier                  v   4.0
};

/**
 *  \brief Provides the long channel name for the virtual channel containing
 *         this descriptor.
 *
 *   See ATSC A/65B section 6.9.5.
 *   When used, this descriptor must be in the Virtual Channel Table.
 */
class ExtendedChannelNameDescriptor : public MPEGDescriptor
{
  public:
    explicit ExtendedChannelNameDescriptor(const unsigned char *data, int len = 300) :
        MPEGDescriptor(data, len, DescriptorID::extended_channel_name) { }
    MultipleStringStructure LongChannelName(void) const;
    QString LongChannelNameString(void) const;
    QString toString() const override; // MPEGDescriptor
};

#endif // ATSC_DESCRIPTORS_H
