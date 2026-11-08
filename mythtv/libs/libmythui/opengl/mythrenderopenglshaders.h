#ifndef MYTHRENDER_OPENGL_SHADERS_H
#define MYTHRENDER_OPENGL_SHADERS_H

#include <QString>

static const QString kOSDHDRShader =
"uniform highp vec2 u_hdr;\n" // x: 0=SDR, 1=HDR10(PQ), 2=HLG | y: sdrWhite / 10000.0 (PQ) or scale (HLG)
"highp vec4 ApplyOSDHDR(highp vec4 c)\n"
"{\n"
"    if (u_hdr.x < 0.5)\n"
"        return c;\n"
"    highp vec3 rgb = clamp(c.rgb, 0.0, 1.0);\n"
"    bvec3 cutoff = lessThanEqual(rgb, vec3(0.04045));\n"
"    highp vec3 lo = rgb / 12.92;\n"
"    highp vec3 hi = pow((rgb + 0.055) / 1.055, vec3(2.4));\n"
"    highp vec3 lin = vec3(cutoff.r ? lo.r : hi.r,\n"
"                          cutoff.g ? lo.g : hi.g,\n"
"                          cutoff.b ? lo.b : hi.b);\n"
"    // ITU-R BT.709 to BT.2020 linear matrix (column-major)\n"
"    const highp mat3 bt709_to_bt2020 = mat3(\n"
"        0.6274040, 0.0690970, 0.0163916,\n"
"        0.3292820, 0.9195400, 0.0880132,\n"
"        0.0433136, 0.0113612, 0.8955950);\n"
"    lin = clamp(bt709_to_bt2020 * lin, 0.0, 1.0);\n"
"    if (u_hdr.x < 1.5)\n"
"    {\n"
"        // ST.2084 PQ OETF\n"
"        highp vec3 y  = lin * u_hdr.y;\n"
"        highp vec3 ym = pow(max(y, vec3(0.0)), vec3(0.1593017578125));\n"
"        highp vec3 pq = pow((vec3(0.8359375) + 18.8515625 * ym) /\n"
"                            (vec3(1.0) + 18.6875 * ym), vec3(78.84375));\n"
"        return vec4(pq, c.a);\n"
"    }\n"
"    // ARIB STD-B67 HLG OETF (scene-referred mapping for SDR UI)\n"
"    highp vec3 e = clamp(lin * u_hdr.y, 0.0, 1.0);\n"
"    bvec3 hcut = lessThanEqual(e, vec3(1.0 / 12.0));\n"
"    highp vec3 hlo = sqrt(3.0 * e);\n"
"    highp vec3 hhi = 0.17883277 * log(max(12.0 * e - 0.28466892, vec3(1e-6))) + 0.55991073;\n"
"    return vec4(hcut.r ? hlo.r : hhi.r,\n"
"                hcut.g ? hlo.g : hhi.g,\n"
"                hcut.b ? hlo.b : hhi.b, c.a);\n"
"}\n";

static const QString kDefaultVertexShader =
"attribute vec2 a_position;\n"
"attribute vec4 a_color;\n"
"attribute vec2 a_texcoord0;\n"
"varying   vec4 v_color;\n"
"varying   vec2 v_texcoord0;\n"
"uniform   mat4 u_projection;\n"
"uniform   mat4 u_transform;\n"
"void main() {\n"
"    gl_Position = u_projection * u_transform * vec4(a_position, 0.0, 1.0);\n"
"    v_texcoord0 = a_texcoord0;\n"
"    v_color     = a_color;\n"
"}\n";

static const QString kDefaultFragmentShader =
"uniform sampler2D s_texture0;\n"
"varying highp vec4 v_color;\n"
"varying highp vec2 v_texcoord0;\n"
+ kOSDHDRShader +
"void main(void)\n"
"{\n"
"    gl_FragColor = ApplyOSDHDR(texture2D(s_texture0, v_texcoord0) * v_color);\n"
"}\n";

static const QString kDefaultFragmentShaderLimited =
"uniform sampler2D s_texture0;\n"
"varying highp vec4 v_color;\n"
"varying highp vec2 v_texcoord0;\n"
+ kOSDHDRShader +
"void main(void)\n"
"{\n"
"    highp vec4 c = ApplyOSDHDR(texture2D(s_texture0, v_texcoord0) * v_color);\n"
"    gl_FragColor = (c * vec4(0.85882, 0.85882, 0.85882, 1.0)) + vec4(0.06274, 0.06274, 0.06274, 0.0);\n"
"}\n";

static const QString kSimpleVertexShader =
"attribute vec2 a_position;\n"
"attribute vec4 a_color;\n"
"varying   vec4 v_color;\n"
"uniform   mat4 u_projection;\n"
"uniform   mat4 u_transform;\n"
"void main() {\n"
"    gl_Position = u_projection * u_transform * vec4(a_position, 0.0, 1.0);\n"
"    v_color     = a_color;\n"
"}\n";

static const QString kSimpleFragmentShader =
"varying highp vec4 v_color;\n"
+ kOSDHDRShader +
"void main(void)\n"
"{\n"
"    gl_FragColor = ApplyOSDHDR(v_color);\n"
"}\n";

static const QString kDrawVertexShader =
"attribute vec2 a_position;\n"
"attribute vec4 a_color;\n"
"varying   vec4 v_color;\n"
"varying   vec2 v_position;\n"
"uniform   mat4 u_projection;\n"
"uniform   mat4 u_transform;\n"
"void main() {\n"
"    gl_Position = u_projection * u_transform * vec4(a_position, 0.0, 1.0);\n"
"    v_color     = a_color;\n"
"    v_position  = a_position;\n"
"}\n";

static const QString kSDF =
"highp float SignedDistance(highp vec2 p, highp vec2 b, highp float r)\n"
"{\n"
"    return length(max(abs(p) - b + r, 0.0)) - r;\n"
"}\n";

static const QString kRoundedRectShader =
"varying highp vec4 v_color;\n"
"varying highp vec2 v_position;\n"
"uniform highp mat4 u_parameters;\n"
+ kSDF + kOSDHDRShader +
"void main(void)\n"
"{\n"
"    highp float dist = SignedDistance(v_position - u_parameters[0].xy,\n"
"                                      u_parameters[1].xy, u_parameters[0].z);\n"
"    highp vec4 c = ApplyOSDHDR(v_color);\n"
"    gl_FragColor = vec4(c.rgb, c.a * smoothstep(-1.0, 0.0, dist * -1.0));\n"
"}\n";

static const QString kRoundedEdgeShader =
"varying highp vec4 v_color;\n"
"varying highp vec2 v_position;\n"
"uniform highp mat4 u_parameters;\n"
+ kSDF + kOSDHDRShader +
"void main(void)\n"
"{\n"
"    highp float outer = SignedDistance(v_position - u_parameters[0].xy,\n"
"                                       u_parameters[1].xy, u_parameters[0].z);\n"
"    highp float inner = SignedDistance(v_position - u_parameters[0].xy,\n"
"                                       u_parameters[1].zw, u_parameters[0].w);\n"
"    highp float both  = smoothstep(-1.0, 0.0, outer * -1.0) * smoothstep(-1.0, 0.0, inner);\n"
"    highp vec4 c = ApplyOSDHDR(v_color);\n"
"    gl_FragColor = vec4(c.rgb, c.a * both);\n"
"}\n";
#endif
