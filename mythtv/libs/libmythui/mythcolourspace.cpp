// MythTV
#include "mythcolourspace.h"

// Qt
#include <QtGlobal>

#define D65 {0.31271F, 0.32902F}
#define Cwp {0.31006F, 0.31616F}

MythColourSpace MythColourSpace::s_sRGB      = {{{{0.640F, 0.330F}, {0.300F, 0.600F}, {0.150F, 0.060F}}}, D65};
MythColourSpace MythColourSpace::s_BT709     = {{{{0.640F, 0.330F}, {0.300F, 0.600F}, {0.150F, 0.060F}}}, D65};
MythColourSpace MythColourSpace::s_BT610_525 = {{{{0.630F, 0.340F}, {0.310F, 0.595F}, {0.155F, 0.070F}}}, D65};
MythColourSpace MythColourSpace::s_BT610_625 = {{{{0.640F, 0.330F}, {0.290F, 0.600F}, {0.150F, 0.060F}}}, D65};
MythColourSpace MythColourSpace::s_BT2020    = {{{{0.708F, 0.292F}, {0.170F, 0.797F}, {0.131F, 0.046F}}}, D65};

// DCI-P3 utilizes standard wide-gamut coordinate limits with DCI
// theater white point
MythColourSpace MythColourSpace::s_P3_DCI    = {{{{0.680F, 0.320F}, {0.265F, 0.690F}, {0.150F, 0.060F}}}, {0.314F, 0.351F}};

// Display P3 matches s_P3_DCI's wide gamut with a D65 white point
MythColourSpace MythColourSpace::s_DisplayP3 = {{{{0.680F, 0.320F}, {0.265F, 0.690F}, {0.150F, 0.060F}}}, D65};

// This is currently unused because I have no material that uses it
// and hence cannot test it.  As it uses a different white point it
// will need an additional 'Chromatic adaption' stage in the primaries
// conversion
MythColourSpace MythColourSpace::s_BT470M    = {{{{0.670F, 0.330F}, {0.210F, 0.710F}, {0.140F, 0.080F}}}, Cwp};

MythColourSpace::MythColourSpace(const MythPrimariesFloat& Primaries, MythPrimaryFloat WhitePoint)
  : m_primaries(Primaries),
    m_whitePoint(WhitePoint)
{
}

bool MythColourSpace::Alike(const MythColourSpace &First, const MythColourSpace &Second, float Fuzz)
{
    auto cmp = [=](float One, float Two) { return (qAbs(One - Two) < Fuzz); };
    return cmp(First.m_primaries[0][0], Second.m_primaries[0][0]) &&
           cmp(First.m_primaries[0][1], Second.m_primaries[0][1]) &&
           cmp(First.m_primaries[1][0], Second.m_primaries[1][0]) &&
           cmp(First.m_primaries[1][1], Second.m_primaries[1][1]) &&
           cmp(First.m_primaries[2][0], Second.m_primaries[2][0]) &&
           cmp(First.m_primaries[2][1], Second.m_primaries[2][1]) &&
           cmp(First.m_whitePoint[0],   Second.m_whitePoint[0]) &&
           cmp(First.m_whitePoint[1],   Second.m_whitePoint[1]);
}

inline float CalcBy(const MythPrimariesFloat& p, const MythPrimaryFloat w)
{
    float val = ((((1-w[0])/w[1]) - ((1-p[0][0])/p[0][1])) * ((p[1][0]/p[1][1]) - (p[0][0]/p[0][1]))) -
    (((w[0]/w[1]) - (p[0][0]/p[0][1])) * (((1-p[1][0])/p[1][1]) - ((1-p[0][0])/p[0][1])));
    val /= ((((1-p[2][0])/p[2][1]) - ((1-p[0][0])/p[0][1])) * ((p[1][0]/p[1][1]) - (p[0][0]/p[0][1]))) -
    (((p[2][0]/p[2][1]) - (p[0][0]/p[0][1])) * (((1-p[1][0])/p[1][1]) - ((1-p[0][0])/p[0][1])));
    return val;
}

inline float CalcGy(const MythPrimariesFloat& p, const MythPrimaryFloat w, const float By)
{
    float val = (w[0]/w[1]) - (p[0][0]/p[0][1]) - (By * ((p[2][0]/p[2][1]) - (p[0][0]/p[0][1])));
    val /= (p[1][0]/p[1][1]) - (p[0][0]/p[0][1]);
    return val;
}

/*! \brief Create a conversion matrix for RGB to XYZ with the given primaries
 *
 * This is a joyous mindbender. There are various explanations on the interweb
 * but this is based on the Kodi implementation - with due credit to Team Kodi.
 *
 * Invert the result for the XYZ->RGB conversion matrix.
 *
 * \note We use QMatrix4x4 because QMatrix3x3 has no inverted method.
 */
QMatrix4x4 MythColourSpace::RGBtoXYZ(const MythColourSpace& Primaries)
{
    float By = CalcBy(Primaries.m_primaries, Primaries.m_whitePoint);
    float Gy = CalcGy(Primaries.m_primaries, Primaries.m_whitePoint, By);
    float Ry = 1.0F - Gy - By;

    return {
        // Row 0
        Ry * Primaries.m_primaries[0][0] / Primaries.m_primaries[0][1],
        Gy * Primaries.m_primaries[1][0] / Primaries.m_primaries[1][1],
        By * Primaries.m_primaries[2][0] / Primaries.m_primaries[2][1],
        0.0F,
        // Row 1
        Ry, Gy, By, 0.0F,
        // Row 2
        Ry / Primaries.m_primaries[0][1] * (1 - Primaries.m_primaries[0][0] - Primaries.m_primaries[0][1]),
        Gy / Primaries.m_primaries[1][1] * (1 - Primaries.m_primaries[1][0] - Primaries.m_primaries[1][1]),
        By / Primaries.m_primaries[2][1] * (1 - Primaries.m_primaries[2][0] - Primaries.m_primaries[2][1]),
        0.0F,
        // Row 3
        0.0F, 0.0F, 0.0F, 1.0F };
}

/*! \brief Calculate a 4x4 Bradford Chromatic Adaptation matrix.
 *
 * This maps a source white point to a destination white point in the XYZ domain
 * using the industry-standard Bradford LMS cone-response model.
 *
 * It prevents severe color casting (e.g., green/yellow tinting) when mixing
 * theatrical masterings (Cwp/DCI white) with standard consumer displays (D65).
 */
QMatrix4x4 MythColourSpace::GetChromaticAdaptation(const MythPrimaryFloat& SrcWhite, const MythPrimaryFloat& DstWhite)
{
    // If the white points match closely, return an identity matrix (no adaptation needed)
    if (qFuzzyCompare(SrcWhite[0], DstWhite[0]) && qFuzzyCompare(SrcWhite[1], DstWhite[1]))
    {
        return QMatrix4x4();
    }

    // 1. Convert 2D xy chromaticity coordinates to 3D CIE XYZ space
    // coordinates (assuming Y = 1.0)
    float src_X = SrcWhite[0] / SrcWhite[1];
    float src_Y = 1.0F;
    float src_Z = (1.0F - SrcWhite[0] - SrcWhite[1]) / SrcWhite[1];

    float dst_X = DstWhite[0] / DstWhite[1];
    float dst_Y = 1.0F;
    float dst_Z = (1.0F - DstWhite[0] - DstWhite[1]) / DstWhite[1];

    // 2. Define the forward Bradford transformation matrix (XYZ to
    // LMS cone space) QMatrix4x4's 16-float constructor is row-major,
    // so no transpose is needed.
    QMatrix4x4 M_Bradford(
         0.8951F,  0.2664F, -0.1614F, 0.0F,
        -0.7502F,  1.7135F,  0.0367F, 0.0F,
         0.0389F, -0.0685F,  1.0296F, 0.0F,
         0.0F,     0.0F,     0.0F,    1.0F
    );

    // Inverse Bradford matrix (LMS back to XYZ space)
    QMatrix4x4 M_Bradford_Inv = M_Bradford.inverted();

    // 3. Transform the source and destination white points into LMS
    // cone space coordinates Using clean coordinate access prevents
    // bad pointer offsets in Qt's matrix wrapper
    float src_L = (M_Bradford(0,0)*src_X) + (M_Bradford(0,1)*src_Y) + (M_Bradford(0,2)*src_Z);
    float src_M = (M_Bradford(1,0)*src_X) + (M_Bradford(1,1)*src_Y) + (M_Bradford(1,2)*src_Z);
    float src_S = (M_Bradford(2,0)*src_X) + (M_Bradford(2,1)*src_Y) + (M_Bradford(2,2)*src_Z);

    float dst_L = (M_Bradford(0,0)*dst_X) + (M_Bradford(0,1)*dst_Y) + (M_Bradford(0,2)*dst_Z);
    float dst_M = (M_Bradford(1,0)*dst_X) + (M_Bradford(1,1)*dst_Y) + (M_Bradford(1,2)*dst_Z);
    float dst_S = (M_Bradford(2,0)*dst_X) + (M_Bradford(2,1)*dst_Y) + (M_Bradford(2,2)*dst_Z);

    // 4. Create the LMS scaling matrix based on the ratios of the cone responses
    QMatrix4x4 M_Scale;
    M_Scale.scale(dst_L / src_L, dst_M / src_M, dst_S / src_S);

    // 5. Combine the matrices: Final Adapt Matrix = Inverse_Bradford * Scale * Forward_Bradford
    return (M_Bradford_Inv * M_Scale * M_Bradford);
}
