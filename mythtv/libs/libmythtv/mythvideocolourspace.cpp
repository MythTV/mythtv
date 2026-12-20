// MythTV
#include "libmythbase/mythcorecontext.h"
#include "libmythbase/mythlogging.h"
#include "libmythui/mythdisplay.h"
#include "mythavutil.h"
#include "libmythui/mythmainwindow.h"
#include "mythvideocolourspace.h"

// libavutil
extern "C" {
#include "libavutil/pixfmt.h"
#include "libavutil/pixdesc.h"
}

// Std
#include <algorithm>
#include <cmath>
#include <cstring>

#define LOC QString("ColourSpace: ")

/*! \class MythVideoColourSpace
 *  \brief MythVideoColourSpace contains a QMatrix4x4 that can convert
 *  YCbCr data to RGB.
 *
 * A 4x4 matrix is created that is customised for the source
 * colourspace and user defined adjustments for brightness, contrast,
 * hue, saturation (colour) and 'levels'.
 *
 * An alpha value is also added for rendering purposes. This assumes
 * the raw data is in the form YCbCrA.
 *
 * Levels are expanded to the full RGB colourspace range by default
 * but enabling studio levels will ensure there is no adjustment. In
 * both cases it is assumed the display device is setup appropriately.
 *
 * \note This class is not complete and will have limitations for
 * certain source material and displays. It currently assumes an 8bit
 * display (and GPU framebuffer) with a 'traditional' gamma of 2.2
 * (most colourspace standards have a reference gamma of 2.2). Hence
 * colour rendition may not be optimal for material that specificies a
 * colourspace that has a different reference gamma (e.g. Rec 2020) or
 * when using an HDR display. Futher work is required.
*/

MythVideoColourSpace::MythVideoColourSpace()
  : ReferenceCounter("Colour")
  , m_updatesDisabled(false)
{
    m_dbSettings[kPictureAttribute_Brightness] =
        gCoreContext->GetNumSetting("PlaybackBrightness", 50);
    m_dbSettings[kPictureAttribute_Contrast]   =
        gCoreContext->GetNumSetting("PlaybackContrast",   50);
    m_dbSettings[kPictureAttribute_Colour]     =
        gCoreContext->GetNumSetting("PlaybackColour",     50);
    m_dbSettings[kPictureAttribute_Hue]
        = gCoreContext->GetNumSetting("PlaybackHue",        0);
    m_dbSettings[kPictureAttribute_Range]
        = static_cast<int>(gCoreContext->GetBoolSetting("GUIRGBLevels", true));
    m_primariesMode =
        toPrimariesMode(gCoreContext->GetSetting("ColourPrimariesMode", "auto"));

    SetBrightness(m_dbSettings[kPictureAttribute_Brightness]);
    SetContrast(m_dbSettings[kPictureAttribute_Contrast]);
    SetSaturation(m_dbSettings[kPictureAttribute_Colour]);
    SetHue(m_dbSettings[kPictureAttribute_Hue]);
    SetFullRange(m_dbSettings[kPictureAttribute_Range] != 0);

#if 0
    // This isn't working as intended (most notable on OSX internal display).
    // Presumably the driver is expecting sRGB/Rec709 and handles any final
    // conversion to the display's colourspace.
    if (HasMythMainWindow())
    {
        MythDisplay* display = MythDisplay::AcquireRelease();
        MythEDID& edid = display->GetEDID();
        // We assume sRGB/Rec709 by default
        bool custom   = edid.Valid() && !edid.IsSRGB();
        bool likesrgb = custom && edid.IsLikeSRGB() && m_primariesMode != PrimariesExact;
        if (custom)
        {
            // Use sRGB if we don't want exact matching (i.e. close is good enough)
            // and the display primaries are similar to sRGB.
            if (likesrgb && qFuzzyCompare(edid.Gamma() + 1.0F, 2.2F + 1.0F))
            {
                LOG(VB_PLAYBACK, LOG_INFO, LOC + "sRGB primaries preferred as close match to display primaries");
            }
            else
            {
                m_customDisplayGamma = edid.Gamma();
                m_customDisplayPrimaries = new ColourPrimaries;
                MythEDID::Primaries displayprimaries = edid.ColourPrimaries();
                memcpy(m_customDisplayPrimaries, &displayprimaries, sizeof(ColourPrimaries));
            }
        }
        MythDisplay::AcquireRelease(false);
    }
#endif

    Update();
}

MythVideoColourSpace::~MythVideoColourSpace()
{
    delete m_customDisplayPrimaries;
}

void MythVideoColourSpace::RefreshState()
{
    emit SupportedAttributesChanged(m_supportedAttributes);
    emit PictureAttributesUpdated(m_dbSettings);
}

PictureAttributeSupported MythVideoColourSpace::SupportedAttributes(void) const
{
    return m_supportedAttributes;
}

/*! \brief Enable the given set of picture attributes.
 *
 * This is determined by the video rendering classes and is usually
 * dependant upon the rendering method in use and type of video frame
 * (e.g. hardware decoded or not).
*/
void MythVideoColourSpace::SetSupportedAttributes(PictureAttributeSupported Supported)
{
    if (Supported == m_supportedAttributes)
        return;
    m_supportedAttributes = Supported;
    LOG(VB_PLAYBACK, LOG_INFO, LOC +
        QString("PictureAttributes: %1").arg(toString(m_supportedAttributes)));
    emit SupportedAttributesChanged(m_supportedAttributes);
}

int MythVideoColourSpace::GetPictureAttribute(PictureAttribute Attribute)
{
    if (auto found = m_dbSettings.find(Attribute); found != m_dbSettings.end())
        return found->second;
    return -1;
}

/*! \brief Update the matrix for the current settings and colourspace.
 *
 * This implementation properly handles High Dynamic Range (Rec. 2020)
 * coefficients and high bit-depth (10/12-bit) quantization. It
 * corrects for specific decoder behaviors (MSB vs LSB alignment) to
 * prevent color crushing or black screens.
 */
void MythVideoColourSpace::Update(void)
{
    if (m_updatesDisabled)
        return;

    // Build the matrix for column-vector math first (RGB = M * YUV),
    // then transpose once at the very end so GLSL row-vector math
    // (YUV * M_transposed) computes the exact same result.

    QMatrix4x4 yuv2rgb;
    yuv2rgb.setToIdentity();

    switch (static_cast<AVColorSpace>(m_colourSpace))
    {
        case AVCOL_SPC_BT2020_CL:
        case AVCOL_SPC_BT2020_NCL:
            yuv2rgb.setRow(0, QVector4D(1.00000F,  0.00000F,  1.47460F, 0.0F));
            yuv2rgb.setRow(1, QVector4D(1.00000F, -0.16455F, -0.57135F, 0.0F));
            yuv2rgb.setRow(2, QVector4D(1.00000F,  1.88140F,  0.00000F, 0.0F));
            break;

        case AVCOL_SPC_BT709:
        default:
            yuv2rgb.setRow(0, QVector4D(1.00000F,  0.00000F,  1.57480F, 0.0F));
            yuv2rgb.setRow(1, QVector4D(1.00000F, -0.18732F, -0.46812F, 0.0F));
            yuv2rgb.setRow(2, QVector4D(1.00000F,  1.85560F,  0.00000F, 0.0F));
            break;

        case AVCOL_SPC_FCC:
        case AVCOL_SPC_BT470BG:
        case AVCOL_SPC_SMPTE170M:
        case AVCOL_SPC_SMPTE240M:
            yuv2rgb.setRow(0, QVector4D(1.00000F,  0.00000F,  1.40200F, 0.0F));
            yuv2rgb.setRow(1, QVector4D(1.00000F, -0.34414F, -0.71414F, 0.0F));
            yuv2rgb.setRow(2, QVector4D(1.00000F,  1.77200F,  0.00000F, 0.0F));
            break;

        case AVCOL_SPC_YCOCG:
            yuv2rgb.setRow(0, QVector4D(1.00000F, -1.00000F,  1.00000F, 0.0F));
            yuv2rgb.setRow(1, QVector4D(1.00000F,  1.00000F,  0.00000F, 0.0F));
            yuv2rgb.setRow(2, QVector4D(1.00000F, -1.00000F, -1.00000F, 0.0F));
            break;
    }
    yuv2rgb.setRow(3, QVector4D(0.0F, 0.0F, 0.0F, m_alpha));

    // Quantization bounds in [0.0 .. 1.0] for the current bit depth
    bool is_full_range = (m_range == AVCOL_RANGE_JPEG) ||
                         (m_range == AVCOL_RANGE_UNSPECIFIED &&
                          m_colourSpace == AVCOL_SPC_RGB);

    float max_levels = static_cast<float>((1 << m_colourSpaceDepth) - 1);
    float bit_scalar = static_cast<float>(1 << (m_colourSpaceDepth - 8));

float luma_scale   = 1.0F;
    float chroma_scale = 1.0F;
    float luma_offset  = 0.0F;

    if (!is_full_range && m_fullRange)
    {
        float y_min = (16.0F  * bit_scalar) / max_levels;
        float y_max = (235.0F * bit_scalar) / max_levels;
        float c_min = (16.0F  * bit_scalar) / max_levels;
        float c_max = (240.0F * bit_scalar) / max_levels;

        luma_scale   = 1.0F / (y_max - y_min);
        chroma_scale = 1.0F / (c_max - c_min);
        luma_offset  = -y_min;
    }
    else if (is_full_range && !m_fullRange)
    {
        float y_min = (16.0F  * bit_scalar) / max_levels;
        float y_max = (235.0F * bit_scalar) / max_levels;
        float c_min = (16.0F  * bit_scalar) / max_levels;
        float c_max = (240.0F * bit_scalar) / max_levels;

        luma_scale   = (y_max - y_min);
        chroma_scale = (c_max - c_min);
        luma_offset  = y_min / luma_scale;
    }

    // For >8-bit software frames (!m_colourShifted), the 10/12-bit
    // integer data is LSB-aligned inside a 16-bit R16_UNorm texture
    // (which divides by 65535.0).  Scale the normalized texture
    // sample by (65535.0 / max_levels) first to bring it into the
    // [0.0 .. 1.0] range before applying offsets and scales.
    float depth_scale = 1.0F;
    if (!m_colourShifted && (m_colourSpaceDepth > 8))
        depth_scale = 65535.0F / max_levels;


    // Step A: Input normalization (applied first to raw YUV texture vector)
    // 1. Scale raw texture sample by depth_scale (brings LSB 10-bit
    //    in R16_UNorm to 0..1)
    // 2. Translate Y by luma_offset (-16/255) and U, V by -0.5
    //    (centers chroma at 0.0)
    // 3. Scale Y by luma_scale and U, V by chroma_scale

    QMatrix4x4 norm;
    norm.setToIdentity();
    norm.scale(luma_scale, chroma_scale, chroma_scale);
    norm.translate(luma_offset, -0.5F, -0.5F);
    norm.scale(depth_scale, depth_scale, depth_scale);

    // Step B: Saturation and Hue in centered YUV space
    QMatrix4x4 sat_hue;
    sat_hue.setToIdentity();
    sat_hue.scale(1.0F, m_saturation, m_saturation);
    sat_hue.rotate(m_hue, 1.0F, 0.0F, 0.0F);

    // Step C: User Contrast and Brightness in RGB space
    QMatrix4x4 user_adj;
    user_adj.setToIdentity();
    user_adj.translate(m_brightness, m_brightness, m_brightness);
    user_adj.scale(m_contrast, m_contrast, m_contrast);

    // Combine right-to-left (norm happens first, then sat_hue, then
    // yuv2rgb, then user_adj)
    QMatrix4x4 final_matrix = user_adj * yuv2rgb * sat_hue * norm;
    final_matrix.setRow(3, QVector4D(0.0F, 0.0F, 0.0F, m_alpha));

    float tmpsrcgamma    = m_colourGamma;
    float tmpdspgamma    = m_displayGamma;
    QMatrix4x4 tmpmatrix = m_primaryMatrix;

    // Transpose once so GLSL row-vector multiplication (yuv *
    // m_colourMatrix) works properly
    static_cast<QMatrix4x4*>(this)->operator=(final_matrix.transposed());

    m_primaryMatrix = GetPrimaryConversion(m_colourPrimaries,
                                           m_displayPrimaries);

    bool primchanged = !qFuzzyCompare(tmpsrcgamma, m_colourGamma) ||
                       !qFuzzyCompare(tmpdspgamma, m_displayGamma) ||
                       !qFuzzyCompare(tmpmatrix,   m_primaryMatrix);

    if (VERBOSE_LEVEL_CHECK(VB_PLAYBACK, LOG_DEBUG))
    {
        QVector4D r0 = this->row(0);
        QVector4D r1 = this->row(1);
        QVector4D r2 = this->row(2);
        QVector4D r3 = this->row(3);
        LOG(VB_PLAYBACK, LOG_INFO, LOC +
            QString("DIAG [Params] Depth:%1 Range:%2 Shifted:%3 DepthScale:%4")
            .arg(m_colourSpaceDepth).arg(m_range).arg(m_colourShifted)
            .arg(static_cast<double>(depth_scale)));
        LOG(VB_PLAYBACK, LOG_INFO, LOC +
            QString("DIAG [Matrix Row 0] %1, %2, %3, %4")
            .arg(static_cast<double>(r0.x())).arg(static_cast<double>(r0.y()))
            .arg(static_cast<double>(r0.z())).arg(static_cast<double>(r0.w())));
        LOG(VB_PLAYBACK, LOG_INFO, LOC +
            QString("DIAG [Matrix Row 1] %1, %2, %3, %4")
            .arg(static_cast<double>(r1.x())).arg(static_cast<double>(r1.y()))
            .arg(static_cast<double>(r1.z())).arg(static_cast<double>(r1.w())));
        LOG(VB_PLAYBACK, LOG_INFO, LOC +
            QString("DIAG [Matrix Row 2] %1, %2, %3, %4")
            .arg(static_cast<double>(r2.x())).arg(static_cast<double>(r2.y()))
            .arg(static_cast<double>(r2.z())).arg(static_cast<double>(r2.w())));
        LOG(VB_PLAYBACK, LOG_INFO, LOC +
            QString("DIAG [Matrix Row 3] %1, %2, %3, %4")
            .arg(static_cast<double>(r3.x())).arg(static_cast<double>(r3.y()))
            .arg(static_cast<double>(r3.z())).arg(static_cast<double>(r3.w())));
    }

    Debug();
    emit Updated(primchanged);
}

void MythVideoColourSpace::Debug(void)
{
    bool primary = !m_primaryMatrix.isIdentity();

    LOG(VB_PLAYBACK, LOG_DEBUG, LOC +
        QString("Brightness: %1 Contrast: %2 Saturation: %3 Hue: %4 Alpha: %5 Range: %6 Primary: %7")
        .arg(static_cast<qreal>(m_brightness), 2, 'f', 4, QLatin1Char('0'))
        .arg(static_cast<qreal>(m_contrast)  , 2, 'f', 4, QLatin1Char('0'))
        .arg(static_cast<qreal>(m_saturation), 2, 'f', 4, QLatin1Char('0'))
        .arg(static_cast<qreal>(m_hue)       , 2, 'f', 4, QLatin1Char('0'))
        .arg(static_cast<qreal>(m_alpha)     , 2, 'f', 4, QLatin1Char('0'))
        .arg(m_fullRange ? "Full" : "Limited")
        .arg(primary));

    if (VERBOSE_LEVEL_CHECK(VB_PLAYBACK, LOG_DEBUG))
    {
        QString stream;
        QDebug debug(&stream);
        debug << *this;
        if (primary)
            debug << m_primaryMatrix;
        LOG(VB_PLAYBACK, LOG_DEBUG, stream);
    }
}

int MythVideoColourSpace::ChangePictureAttribute(PictureAttribute Attribute,
                                                 bool Direction, int Value)
{
    if (!(m_supportedAttributes & toMask(Attribute)))
        return -1;

    int current = GetPictureAttribute(Attribute);
    if (current < 0)
        return -1;

    int newvalue = Value;
    if (Value < 0)
    {
        newvalue = current + (Direction ? +1 : -1);
        if (kPictureAttribute_Hue == Attribute)
            newvalue = newvalue % 100;
        if ((kPictureAttribute_Range == Attribute) && newvalue > 1)
            newvalue = 1;
    }

    newvalue = std::clamp(newvalue, 0, 100);
    if (newvalue != current)
    {
        switch (Attribute)
        {
            case kPictureAttribute_Brightness:
              SetBrightness(newvalue);
              break;
            case kPictureAttribute_Contrast:
              SetContrast(newvalue);
              break;
            case kPictureAttribute_Colour:
              SetSaturation(newvalue);
              break;
            case kPictureAttribute_Hue:
              SetHue(newvalue);
              break;
            default: newvalue = -1;
        }

        emit PictureAttributeChanged(Attribute, newvalue);
        if (newvalue >= 0)
            SaveValue(Attribute, newvalue);
    }

    return newvalue;
}

/*! \brief Set the current colourspace to use.
 *
 * We rely on FFmpeg to detect and report the correct colourspace. In
 * the event that no colourspace is found we use sensible defaults for
 * standard and high definition content (BT470BG/BT601 and BT709
 * respectively).
*/
bool MythVideoColourSpace::UpdateColourSpace(const MythVideoFrame *Frame)
{
    if (!Frame)
        return false;

    if (VERBOSE_LEVEL_CHECK(VB_PLAYBACK, LOG_DEBUG))
    {
        LOG(VB_PLAYBACK, LOG_INFO, LOC +
            QString("FLOW [UpdateColourSpace] Called: Width:%1 Height:%2 Type:%3 FormatDesc:%4")
            .arg(Frame->m_width).arg(Frame->m_height).arg(Frame->m_type)
            .arg(MythVideoFrame::FormatDescription(Frame->m_type)));

        LOG(VB_PLAYBACK, LOG_INFO, LOC +
            QString("FLOW [UpdateColourSpace] FFmpeg Props: swPixFmt:%1 Colorspace:%2 ColorRange:%3")
            .arg(Frame->m_swPixFmt).arg(Frame->m_colorspace).arg(Frame->m_colorrange));

        const AVPixFmtDescriptor *test_desc = av_pix_fmt_desc_get(static_cast<AVPixelFormat>(Frame->m_swPixFmt));
        if (test_desc && test_desc->nb_components > 0)
        {
            LOG(VB_PLAYBACK, LOG_INFO, LOC +
                QString("FLOW [UpdateColourSpace] Descriptor Match: Name:%1 Components:%2 Depth:%3")
                .arg(test_desc->name).arg(test_desc->nb_components).arg((*(test_desc->comp + 0)).depth));
        }
        else
        {
            LOG(VB_PLAYBACK, LOG_INFO, LOC +
                "FLOW [UpdateColourSpace] Descriptor Match: FAILED (Null Descriptor pointer)");
        }
    }

    int csp       = Frame->m_colorspace;
    int primary   = Frame->m_colorprimaries;
    int transfer  = Frame->m_colortransfer;
    int chroma    = Frame->m_chromalocation;
    int raw       = csp;
    int rawchroma = chroma;
    VideoFrameType frametype = Frame->m_type;
    VideoFrameType softwaretype = MythAVUtil::PixelFormatToFrameType(static_cast<AVPixelFormat>(Frame->m_swPixFmt));

    // workaround for NVDEC. NVDEC defaults to a colorspace of 0 -
    // which happens to equate to RGB. In testing, NVDEC reports the
    // same colourspace as FFmpeg software decode for MPEG2, MPEG4,
    // H.264, HEVC and VP8. VP9 seems to go wrong (with limited
    // samples)

    bool forced = false;
    if (csp == AVCOL_SPC_RGB && (MythVideoFrame::YUVFormat(frametype) ||
                                 frametype == FMT_NVDEC))
    {
        forced = true;
        csp = AVCOL_SPC_UNSPECIFIED;
    }
    int range = Frame->m_colorrange;
    if (range == AVCOL_RANGE_UNSPECIFIED)
        range = AVCOL_RANGE_MPEG;

    // Profile-aware high-precision depth tracking
    // If FFmpeg hasn't fully populated swPixFmt yet during the
    // initial buffer handshake, we inspect the container properties
    // directly. Any stream utilizing Rec. 2020 or an HDR10 transfer
    // function (SMPTE 2084) mathematically requires a deep-color
    // container, allowing us to safely promote Depth to 10.

    int depth = 8; // Default fallback baseline
    auto activeFormat = static_cast<AVPixelFormat>(Frame->m_swPixFmt);
    const AVPixFmtDescriptor *desc = av_pix_fmt_desc_get(activeFormat);

    if (desc && desc->nb_components > 0)
    {
        depth = (*(desc->comp + 0)).depth;
    }
    else if (csp == AVCOL_SPC_BT2020_CL || csp == AVCOL_SPC_BT2020_NCL ||
             transfer == AVCOL_TRC_SMPTE2084 ||
             transfer == AVCOL_TRC_ARIB_STD_B67)
    {
        // Force Depth:10 for wide-gamut and HDR transfer function streams
        // to ensure matrix math does not truncate coordinates to 8-bit.
        depth = 10;
    }
    else
    {
        depth = MythVideoFrame::ColorDepth(MythVideoFrame::HardwareFormat(frametype)
                                           ? softwaretype
                                           : frametype);
    }

    if (csp == AVCOL_SPC_UNSPECIFIED)
        csp = (Frame->m_width < 1280)
              ? AVCOL_SPC_BT470BG
              : AVCOL_SPC_BT709;
    if (primary == AVCOL_PRI_UNSPECIFIED)
        primary = (Frame->m_width < 1280)
                  ? AVCOL_PRI_BT470BG
                  : AVCOL_PRI_BT709;
    if (transfer == AVCOL_TRC_UNSPECIFIED)
        transfer = (Frame->m_width < 1280)
                   ? AVCOL_TRC_GAMMA28
                   : AVCOL_TRC_BT709;
    if (chroma == AVCHROMA_LOC_UNSPECIFIED)
        chroma = AVCHROMA_LOC_LEFT;

    int dispPrimaries = AVCOL_PRI_BT709;
    if (HasMythMainWindow())
    {
        if (MythDisplay* disp = GetMythMainWindow()->GetDisplay())
        {
            if (auto hdr = disp->GetHDRState();
                hdr && hdr->m_currentType != MythHDR::SDR)
            {
                dispPrimaries = AVCOL_PRI_BT2020;
            }
        }
    }

    if ((csp == m_colourSpace) && (m_colourSpaceDepth == depth) &&
        (m_range == range) && (m_colourShifted == Frame->m_colorshifted) &&
        (primary == m_colourPrimaries) && (transfer == m_colourTransfer) &&
        (dispPrimaries == m_displayPrimaries) &&
        (chroma == m_chromaLocation))
    {
        return false;
    }

    m_colourSpace      = csp;
    m_colourSpaceDepth = depth;
    m_range            = range;
    m_colourShifted    = Frame->m_colorshifted;
    m_colourPrimaries  = primary;
    m_colourTransfer   = transfer;
    m_displayPrimaries = dispPrimaries;
    m_chromaLocation   = chroma;

    if (forced)
        LOG(VB_GENERAL, LOG_WARNING, LOC +
            QString("Forcing inconsistent colourspace - frame format %1")
            .arg(MythVideoFrame::FormatDescription(Frame->m_type)));

    LOG(VB_PLAYBACK, LOG_INFO, LOC +
        QString("Input : %1(%2) Depth:%3 %4Range:%5")
        .arg(av_color_space_name(static_cast<AVColorSpace>(m_colourSpace)),
             m_colourSpace == raw ? "Detected" : "Guessed",
             QString::number(m_colourSpaceDepth),
             (m_colourSpaceDepth > 8)
             ? (m_colourShifted
                ? "(Pre-scaled) "
                : "(Fixed point) ")
             : "",
             (AVCOL_RANGE_JPEG == m_range)
             ? "Full"
             : "Limited"));
    LOG(VB_PLAYBACK, LOG_INFO, LOC +
        QString("Input : Primaries:%1 Transfer: %2")
        .arg(av_color_primaries_name(static_cast<AVColorPrimaries>(m_colourPrimaries)),
             av_color_transfer_name(static_cast<AVColorTransferCharacteristic>(m_colourTransfer))));
    LOG(VB_PLAYBACK, LOG_INFO, LOC +
        QString("Output: Range:%1 Primaries: %2")
        .arg((m_fullRange
              ? "Full"
              : "Limited"
              ),
             (m_customDisplayPrimaries
              ? "Custom (screen)"
              : av_color_primaries_name(static_cast<AVColorPrimaries>(m_displayPrimaries)))
             )
        );
    LOG(VB_PLAYBACK, LOG_INFO, LOC + QString("Chroma location: %1 %2")
        .arg(av_chroma_location_name(static_cast<AVChromaLocation>(m_chromaLocation)),
             rawchroma == m_chromaLocation ? "(Detected)" : "(Guessed)"));

    Update();

    if (!m_primaryMatrix.isIdentity())
    {
        LOG(VB_GENERAL, LOG_INFO, LOC +
            QString("Enabled colourspace primaries conversion from %1 to %2")
            .arg(av_color_primaries_name(static_cast<AVColorPrimaries>(m_colourPrimaries)),
                 m_customDisplayPrimaries
                 ? "Custom (screen)"
                 : av_color_primaries_name(static_cast<AVColorPrimaries>(m_displayPrimaries))));
    }
    return true;
}

void MythVideoColourSpace::SetFullRange(bool FullRange)
{
    m_fullRange = FullRange;
    Update();
}

void MythVideoColourSpace::SetBrightness(int Value)
{
    m_brightness = (Value * 0.02F) - 1.0F;
    Update();
}

void MythVideoColourSpace::SetContrast(int Value)
{
    m_contrast = Value * 0.02F;
    Update();
}

void MythVideoColourSpace::SetHue(int Value)
{
    m_hue = Value * -3.6F;
    Update();
}

void MythVideoColourSpace::SetSaturation(int Value)
{
    m_saturation = Value * 0.02F;
    Update();
}

void MythVideoColourSpace::SetAlpha(int Value)
{
    m_alpha = 100.0F / Value;
    Update();
}

QStringList MythVideoColourSpace::GetColourMappingDefines(void)
{
    QStringList result;

    // TODO extend this to handle all non-co-sited chroma
    // locations. Left is the most common by far - otherwise topleft
    // seems to be used by some 422 content (but subjectively looks
    // better without adjusting vertically!)
    if (m_chromaLocation == AVCHROMA_LOC_LEFT ||
        m_chromaLocation == AVCHROMA_LOC_TOPLEFT ||
        m_chromaLocation == AVCHROMA_LOC_BOTTOMLEFT)
    {
        result.append("CHROMALEFT");
    }

    if (!m_primaryMatrix.isIdentity())
    {
        result.append("COLOURMAPPING");
    }

    return result;
}

QMatrix4x4 MythVideoColourSpace::GetPrimaryMatrix(void)
{
    return m_primaryMatrix;
}

float MythVideoColourSpace::GetColourGamma(void) const
{
    return m_colourGamma;
}

float MythVideoColourSpace::GetDisplayGamma(void) const
{
    return m_displayGamma;
}

PrimariesMode MythVideoColourSpace::GetPrimariesMode(void)
{
    return m_primariesMode;
}

int MythVideoColourSpace::GetRange() const
{
    return m_range;
}

int MythVideoColourSpace::GetColourSpace() const
{
    return m_colourSpace;
}

void MythVideoColourSpace::SetPrimariesMode(PrimariesMode Mode)
{
    m_primariesMode = Mode;
    Update();
}

/// \brief Save the PictureAttribute value to the database.
void MythVideoColourSpace::SaveValue(PictureAttribute AttributeType, int Value)
{
    QString dbName;
    if (kPictureAttribute_Brightness == AttributeType)
        dbName = "PlaybackBrightness";
    else if (kPictureAttribute_Contrast == AttributeType)
        dbName = "PlaybackContrast";
    else if (kPictureAttribute_Colour == AttributeType)
        dbName = "PlaybackColour";
    else if (kPictureAttribute_Hue == AttributeType)
        dbName = "PlaybackHue";

    if (!dbName.isEmpty())
        gCoreContext->SaveSetting(dbName, Value);

    m_dbSettings[AttributeType] = Value;
}

QMatrix4x4 MythVideoColourSpace::GetPrimaryConversion(int Source, int Dest)
{
    QMatrix4x4 result;

    // User isn't interested in quality
    if (PrimariesDisabled == m_primariesMode)
        return result;

    auto source = static_cast<AVColorPrimaries>(Source);
    auto dest   = static_cast<AVColorPrimaries>(Dest);
    bool custom = (m_customDisplayPrimaries != nullptr);

    if (!custom && (source == dest))
        return result;

    auto srcprimaries = GetPrimaries(source, m_colourGamma);
    auto dstprimaries = GetPrimaries(dest, m_displayGamma);
    if (custom)
    {
        dstprimaries   = *m_customDisplayPrimaries;
        m_displayGamma = m_customDisplayGamma;
    }

    // If 'exact' is not requested and the primaries and gamma are
    // similar, then ignore. Note: 0.021F should cover any differences
    // between Rec.709/sRGB and Rec.610
    if ((m_primariesMode == PrimariesRelaxed) &&
        qFuzzyCompare(m_colourGamma + 1.0F, m_displayGamma + 1.0F) &&
        MythColourSpace::Alike(srcprimaries, dstprimaries, 0.021F))
    {
        return result;
    }

    QMatrix4x4 src_to_xyz = MythColourSpace::RGBtoXYZ(srcprimaries);
    QMatrix4x4 adapt      = MythColourSpace::GetChromaticAdaptation(srcprimaries.m_whitePoint,
                                                                    dstprimaries.m_whitePoint);
    QMatrix4x4 xyz_to_dst = MythColourSpace::RGBtoXYZ(dstprimaries).inverted();

    result = xyz_to_dst * adapt * src_to_xyz;

    if (VERBOSE_LEVEL_CHECK(VB_PLAYBACK, LOG_DEBUG))
    {
        QVector4D p0 = result.row(0);
        QVector4D p1 = result.row(1);
        QVector4D p2 = result.row(2);
        LOG(VB_PLAYBACK, LOG_INFO, LOC + QString("DIAG [PrimaryMatrix R0] %1, %2, %3, %4").arg(static_cast<double>(p0.x())).arg(static_cast<double>(p0.y())).arg(static_cast<double>(p0.z())).arg(static_cast<double>(p0.w())));
        LOG(VB_PLAYBACK, LOG_INFO, LOC + QString("DIAG [PrimaryMatrix R1] %1, %2, %3, %4").arg(static_cast<double>(p1.x())).arg(static_cast<double>(p1.y())).arg(static_cast<double>(p1.z())).arg(static_cast<double>(p1.w())));
        LOG(VB_PLAYBACK, LOG_INFO, LOC + QString("DIAG [PrimaryMatrix R2] %1, %2, %3, %4").arg(static_cast<double>(p2.x())).arg(static_cast<double>(p2.y())).arg(static_cast<double>(p2.z())).arg(static_cast<double>(p2.w())));
    }


    return result;
}

MythColourSpace MythVideoColourSpace::GetPrimaries(int Primary, float &Gamma)
{
    auto primary = static_cast<AVColorPrimaries>(Primary);
    Gamma = 2.2F;

    switch (primary)
    {
        case AVCOL_PRI_BT470BG:
        case AVCOL_PRI_BT470M:
            return MythColourSpace::s_BT610_625;

        case AVCOL_PRI_SMPTE170M:
        case AVCOL_PRI_SMPTE240M:
            return MythColourSpace::s_BT610_525;

        case AVCOL_PRI_BT2020:
            Gamma = 2.4F;
            return MythColourSpace::s_BT2020;

        // DCI-P3 (Theatrical Theater Masterings)
        case AVCOL_PRI_SMPTE431:
            Gamma = 2.2F;
            return MythColourSpace::s_P3_DCI;

        // Display-P3 (Apple / Modern Wide-Gamut Monitors)
        case AVCOL_PRI_SMPTE432:
            Gamma = 2.2F;
            return MythColourSpace::s_DisplayP3;

        default:
            return MythColourSpace::s_BT709;
    }
}

#include "moc_mythvideocolourspace.cpp"
