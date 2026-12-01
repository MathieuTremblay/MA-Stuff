#include "post.hpp"

#include <algorithm>
#include <cmath>

namespace {

const char* kDownFS = R"(
in vec2 vUv; out vec4 o;
uniform sampler2D uSrc; uniform vec2 uTexel; uniform float uKnee; uniform int uFirst;
void main() {
  vec3 c = texture(uSrc, vUv + uTexel * vec2(-1.0, -1.0)).rgb
         + texture(uSrc, vUv + uTexel * vec2( 1.0, -1.0)).rgb
         + texture(uSrc, vUv + uTexel * vec2(-1.0,  1.0)).rgb
         + texture(uSrc, vUv + uTexel * vec2( 1.0,  1.0)).rgb;
  c *= 0.25;
  if (uFirst == 1) {
    c = min(c, vec3(16.0));                       // no single-pixel fireflies
    float l = max(c.r, max(c.g, c.b));
    c *= smoothstep(0.0, uKnee, l) * 0.8 + 0.2;   // bright parts glow most
  }
  o = vec4(c, 1.0);
}
)";

const char* kUpFS = R"(
in vec2 vUv; out vec4 o;
uniform sampler2D uSrc; uniform vec2 uTexel; uniform float uWeight;
void main() {
  vec3 c = texture(uSrc, vUv).rgb * 4.0;
  c += (texture(uSrc, vUv + uTexel * vec2(-1, 0)).rgb + texture(uSrc, vUv + uTexel * vec2(1, 0)).rgb +
        texture(uSrc, vUv + uTexel * vec2(0, -1)).rgb + texture(uSrc, vUv + uTexel * vec2(0, 1)).rgb) * 2.0;
  c += texture(uSrc, vUv + uTexel * vec2(-1, -1)).rgb + texture(uSrc, vUv + uTexel * vec2(1, -1)).rgb +
       texture(uSrc, vUv + uTexel * vec2(-1, 1)).rgb + texture(uSrc, vUv + uTexel * vec2(1, 1)).rgb;
  o = vec4(c / 16.0 * uWeight, 1.0);
}
)";

const char* kFinalFS = R"(
in vec2 vUv; out vec4 o;
uniform sampler2D uScene; uniform sampler2D uBloom;
uniform float uBloomAmt, uSat, uMaster;
uniform int uAlpha, uPremult;
uniform sampler2D uVid; uniform int uTint; uniform vec2 uVFit; uniform float uTintAmt;
uniform int uOriginal;  // video layer: pass the picture through untouched (no glow, saturation or roll-off)
void main() {
  if (uOriginal == 1) {
    vec4 s = texture(uScene, vUv);
    vec3 c = clamp(s.rgb, 0.0, 1.0) * uMaster;
    if (uAlpha == 1) {
      // opaque where the video is (its coverage is in the scene's alpha), brightness for anything else
      float a = clamp(max(s.a * uMaster, max(c.r, max(c.g, c.b))), 0.0, 1.0);
      if (uPremult == 0) c = a > 0.0005 ? c / a : vec3(0.0);
      o = vec4(c, a);
    } else {
      o = vec4(c, 1.0);
    }
    return;
  }
  vec3 c = max(texture(uScene, vUv).rgb, vec3(0.0)) + texture(uBloom, vUv).rgb * uBloomAmt;
  if (uTint == 1) {  // video colours: every pixel takes the colour of the video under it
    vec2 v = (vUv - 0.5) * uVFit + 0.5;
    vec3 vc = texture(uVid, clamp(v, 0.0, 1.0)).rgb;
    float vb = max(vc.r, max(vc.g, vc.b));
    vec3 hue = vc / max(vb, 0.04);
    float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
    c = mix(c, l * hue * (0.35 + 0.65 * vb) * 1.7, uTintAmt);
  }
  float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
  c = max(mix(vec3(l), c, uSat), vec3(0.0));
  c = tonemap(c) * uMaster;  // master after tone mapping: 50% looks like 50%
  if (uAlpha == 1) {
    float a = clamp(max(c.r, max(c.g, c.b)), 0.0, 1.0);
    if (uPremult == 0) c = a > 0.0005 ? c / a : vec3(0.0);
    o = vec4(c, a);
  } else {
    o = vec4(c, 1.0);
  }
}
)";

}  // namespace

bool Post::init() {
  bool ok = pDown.build("post.down", kFullscreenVS, kDownFS);
  ok &= pUp.build("post.up", kFullscreenVS, kUpFS);
  ok &= pFinal.build("post.final", kFullscreenVS, kFinalFS);
  return ok;
}

void Post::resize(int W, int H) {
  levels = 0;
  int w = W / 2, h = H / 2;
  for (int i = 0; i < kLevels && w >= 8 && h >= 8; ++i) {
    mips[i].create(w, h, GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, GL_LINEAR);
    ++levels;
    w /= 2;
    h /= 2;
  }
}

void Post::run(const Target& scene, const Target& out, const PostSettings& p, bool alpha, bool premultiplied,
               float master, const VideoTint* tint, bool original) {
  glDisable(GL_BLEND);
  bool bloom = !original && p.bloom > 0.001f && levels > 0;
  if (bloom) {
    // Downsample chain.
    pDown.use();
    pDown.seti("uSrc", 0);
    pDown.setf("uKnee", 1.2f);
    const Target* src = &scene;
    for (int i = 0; i < levels; ++i) {
      mips[i].bind();
      bindTex(0, src->tex);
      pDown.set2f("uTexel", 0.5f / src->w, 0.5f / src->h);
      pDown.seti("uFirst", i == 0 ? 1 : 0);
      drawFullscreen();
      src = &mips[i];
    }
    // Upsample and accumulate: each level adds a blurred copy of the smaller one.
    pUp.use();
    pUp.seti("uSrc", 0);
    pUp.setf("uWeight", 0.35f + p.bloomSize * 0.75f);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_ONE, GL_ONE);
    for (int i = levels - 2; i >= 0; --i) {
      mips[i].bind();
      bindTex(0, mips[i + 1].tex);
      pUp.set2f("uTexel", 1.f / mips[i + 1].w, 1.f / mips[i + 1].h);
      drawFullscreen();
    }
    glDisable(GL_BLEND);
  }

  out.bind();
  pFinal.use();
  bindTex(0, scene.tex);
  bindTex(1, bloom ? mips[0].tex : scene.tex);
  pFinal.seti("uScene", 0);
  pFinal.seti("uBloom", 1);
  pFinal.setf("uBloomAmt", bloom ? p.bloom * 0.9f : 0.f);
  pFinal.setf("uSat", p.saturation * 2.f);
  pFinal.setf("uMaster", master);
  pFinal.seti("uAlpha", alpha ? 1 : 0);
  pFinal.seti("uPremult", premultiplied ? 1 : 0);
  pFinal.seti("uOriginal", original ? 1 : 0);
  bool t = tint && tint->tex && tint->amount > 0.001f;
  pFinal.seti("uTint", t ? 1 : 0);
  if (t) {
    bindTex(2, tint->tex);
    pFinal.seti("uVid", 2);
    pFinal.set2f("uVFit", tint->fitX, tint->fitY);
    pFinal.setf("uTintAmt", tint->amount);
  }
  drawFullscreen();
}

// ---- layers: front (played) + background, both already through Post (premultiplied, display values) ----
namespace {
Program g_comp;
const char* kCompositeFS = R"(
in vec2 vUv; out vec4 o;
uniform sampler2D uFront; uniform sampler2D uBack;
uniform int uBlend, uAlpha, uPremult; uniform float uMaster;
void main() {
  vec4 f = texture(uFront, vUv), b = texture(uBack, vUv);
  vec3 c;
  float cov;  // how much of the pixel the layers cover (a video / clip layer is solid where its picture is)
  if (uBlend == 0) {  // both glow together
    c = vec3(1.0) - (vec3(1.0) - f.rgb) * (vec3(1.0) - b.rgb);
    cov = 1.0 - (1.0 - f.a) * (1.0 - b.a);
  } else if (uBlend == 1) {  // front covers the background
    c = f.rgb + b.rgb * (1.0 - f.a);
    cov = f.a + b.a * (1.0 - f.a);
  } else {  // background shows through the front
    float k = clamp(f.a * 1.5, 0.0, 1.0);
    c = b.rgb * k;
    cov = b.a * k;
  }
  c *= uMaster;
  if (uAlpha == 1) {
    float a = clamp(max(cov * uMaster, max(c.r, max(c.g, c.b))), 0.0, 1.0);
    if (uPremult == 0) c = a > 0.0005 ? c / a : vec3(0.0);
    o = vec4(c, a);
  } else {
    o = vec4(c, 1.0);
  }
}
)";
}  // namespace

bool compositeInit() { return g_comp.build("composite", kFullscreenVS, kCompositeFS); }

void compositeLayers(const Target& front, const Target& back, const Target& out, int blend, bool alpha,
                     bool premultiplied, float master) {
  glDisable(GL_BLEND);
  out.bind();
  g_comp.use();
  bindTex(0, front.tex);
  bindTex(1, back.tex);
  g_comp.seti("uFront", 0);
  g_comp.seti("uBack", 1);
  g_comp.seti("uBlend", blend);
  g_comp.seti("uAlpha", alpha ? 1 : 0);
  g_comp.seti("uPremult", premultiplied ? 1 : 0);
  g_comp.setf("uMaster", master);
  drawFullscreen();
}

namespace {
Program g_present;
const char* kPresentFS = R"(
in vec2 vUv; out vec4 o;
uniform sampler2D uSrc; uniform vec4 uRect; uniform int uMulAlpha; uniform int uSharp; uniform vec2 uSrcSize;
// Catmull-Rom bicubic (16 texels) for a sharp upscale, e.g. 1080p to a 4K screen. Clamped to the 4 nearest
// texels so edges do not ring (no halos around lasers / LED tiles).
vec4 bicubic(vec2 uv) {
  vec2 p = uv * uSrcSize - 0.5;
  vec2 f = fract(p);
  vec2 i0 = floor(p) - 1.0;
  vec2 f2 = f * f, f3 = f2 * f;
  vec2 w0 = -0.5 * f3 + f2 - 0.5 * f;
  vec2 w1 = 1.5 * f3 - 2.5 * f2 + 1.0;
  vec2 w2 = -1.5 * f3 + 2.0 * f2 + 0.5 * f;
  vec2 w3 = 0.5 * f3 - 0.5 * f2;
  float wxs[4] = float[4](w0.x, w1.x, w2.x, w3.x);
  float wys[4] = float[4](w0.y, w1.y, w2.y, w3.y);
  vec4 sum = vec4(0.0), lo = vec4(1e9), hi = vec4(-1e9);
  ivec2 maxc = ivec2(uSrcSize) - 1;
  for (int y = 0; y < 4; ++y)
    for (int x = 0; x < 4; ++x) {
      ivec2 c = clamp(ivec2(i0) + ivec2(x, y), ivec2(0), maxc);
      vec4 t = texelFetch(uSrc, c, 0);
      sum += t * (wxs[x] * wys[y]);
      if ((x == 1 || x == 2) && (y == 1 || y == 2)) { lo = min(lo, t); hi = max(hi, t); }
    }
  return clamp(sum, lo, hi);
}
void main() {
  vec2 uv = mix(uRect.xy, uRect.zw, vUv);
  vec4 c = uSharp == 1 ? bicubic(uv) : texture(uSrc, uv);
  o = vec4(uMulAlpha == 1 ? c.rgb * c.a : c.rgb, 1.0);
}
)";
}  // namespace

bool presentInit() { return g_present.build("present", kFullscreenVS, kPresentFS); }

void presentTexture(GLuint tex, float u0, float v0, float u1, float v1, bool multiplyAlpha, int sharpW, int sharpH) {
  glDisable(GL_BLEND);
  g_present.use();
  bindTex(0, tex);
  g_present.seti("uSrc", 0);
  glUniform4f(g_present.loc("uRect"), u0, v0, u1, v1);
  g_present.seti("uMulAlpha", multiplyAlpha ? 1 : 0);
  g_present.seti("uSharp", sharpW > 0 && sharpH > 0 ? 1 : 0);
  g_present.set2f("uSrcSize", float(std::max(1, sharpW)), float(std::max(1, sharpH)));
  drawFullscreen();
}

// ---------------------------------------------------------------------------
// External screen / projector: the picture placed (fit, scale, position), the keystone (4 corners, perspective
// correct), soft dark edges, an alignment grid while adjusting, and a sharp bicubic upscale.
namespace {
Program g_geom;
const char* kGeomFS = R"(
in vec2 vUv; out vec4 o;
uniform sampler2D uSrc; uniform int uMulAlpha; uniform int uSharp; uniform vec2 uSrcSize;
uniform mat3 uHinv;       // screen -> keystone canvas (0..1)
uniform vec2 uC, uS;      // the picture's centre and size in the canvas
uniform vec4 uMask;       // left, right, top, bottom
uniform float uSoft;
uniform int uGuides;
uniform vec2 uDst;        // screen size in pixels
vec4 bicubic(vec2 uv) {
  vec2 p = uv * uSrcSize - 0.5;
  vec2 f = fract(p);
  vec2 i0 = floor(p) - 1.0;
  vec2 f2 = f * f, f3 = f2 * f;
  vec2 w0 = -0.5 * f3 + f2 - 0.5 * f;
  vec2 w1 = 1.5 * f3 - 2.5 * f2 + 1.0;
  vec2 w2 = -1.5 * f3 + 2.0 * f2 + 0.5 * f;
  vec2 w3 = 0.5 * f3 - 0.5 * f2;
  float wxs[4] = float[4](w0.x, w1.x, w2.x, w3.x);
  float wys[4] = float[4](w0.y, w1.y, w2.y, w3.y);
  vec4 sum = vec4(0.0), lo = vec4(1e9), hi = vec4(-1e9);
  ivec2 maxc = ivec2(uSrcSize) - 1;
  for (int y = 0; y < 4; ++y)
    for (int x = 0; x < 4; ++x) {
      ivec2 c = clamp(ivec2(i0) + ivec2(x, y), ivec2(0), maxc);
      vec4 t = texelFetch(uSrc, c, 0);
      sum += t * (wxs[x] * wys[y]);
      if ((x == 1 || x == 2) && (y == 1 || y == 2)) { lo = min(lo, t); hi = max(hi, t); }
    }
  return clamp(sum, lo, hi);
}
float ramp(float x, float w) {
  if (w <= 0.0) return 1.0;
  float r = clamp((x - w * (1.0 - uSoft)) / max(w * uSoft, 1e-5), 0.0, 1.0);
  return r * r * (3.0 - 2.0 * r);
}
void main() {
  vec3 h = uHinv * vec3(vUv, 1.0);
  vec2 q = h.xy / h.z;
  vec3 col = vec3(0.0);
  bool inside = h.z > 0.0 && q.x >= 0.0 && q.y >= 0.0 && q.x <= 1.0 && q.y <= 1.0;
  if (inside) {
    vec2 uv = (q - uC) / uS + 0.5;
    if (uv.x >= 0.0 && uv.y >= 0.0 && uv.x <= 1.0 && uv.y <= 1.0) {
      vec4 c = uSharp == 1 ? bicubic(uv) : texture(uSrc, uv);
      col = uMulAlpha == 1 ? c.rgb * c.a : c.rgb;
    }
    col *= ramp(q.x, uMask.x) * ramp(1.0 - q.x, uMask.y) * ramp(1.0 - q.y, uMask.z) * ramp(q.y, uMask.w);
    if (uGuides == 1) {  // alignment grid: 8 x 8, the centre cross and the border, in orange
      vec2 fw = fwidth(q);
      vec2 g = abs(fract(q * 8.0 + 0.5) - 0.5) / (fw * 8.0);
      float line = 1.0 - clamp(min(g.x, g.y) - 0.5, 0.0, 1.0);
      vec2 c2 = abs(q - 0.5) / fw;
      float cross = 1.0 - clamp(min(c2.x, c2.y) - 1.5, 0.0, 1.0);
      vec2 e = min(q, 1.0 - q) / fw;
      float border = 1.0 - clamp(min(e.x, e.y) - 3.0, 0.0, 1.0);
      float k = max(max(line * 0.6, cross), border);
      col = mix(col, vec3(1.0, 0.5, 0.1), k);
    }
  }
  o = vec4(col, 1.0);
}
)";

// square (0,0)(1,0)(1,1)(0,1) -> quad p0..p3 (Heckbert), as a row-major 3x3
void squareToQuad(const float* p, double m[9]) {
  double x0 = p[0], y0 = p[1], x1 = p[2], y1 = p[3], x2 = p[4], y2 = p[5], x3 = p[6], y3 = p[7];
  double sx = x0 - x1 + x2 - x3, sy = y0 - y1 + y2 - y3;
  double a, b, c, d, e, f, g, h;
  if (std::fabs(sx) < 1e-9 && std::fabs(sy) < 1e-9) {
    a = x1 - x0, b = x3 - x0, c = x0, d = y1 - y0, e = y3 - y0, f = y0, g = 0, h = 0;
  } else {
    double dx1 = x1 - x2, dx2 = x3 - x2, dy1 = y1 - y2, dy2 = y3 - y2;
    double den = dx1 * dy2 - dx2 * dy1;
    if (std::fabs(den) < 1e-12) den = 1e-12;
    g = (sx * dy2 - dx2 * sy) / den;
    h = (dx1 * sy - sx * dy1) / den;
    a = x1 - x0 + g * x1, b = x3 - x0 + h * x3, c = x0;
    d = y1 - y0 + g * y1, e = y3 - y0 + h * y3, f = y0;
  }
  double r[9] = {a, b, c, d, e, f, g, h, 1};
  for (int i = 0; i < 9; ++i) m[i] = r[i];
}
bool invert3(const double m[9], double o[9]) {
  double det = m[0] * (m[4] * m[8] - m[5] * m[7]) - m[1] * (m[3] * m[8] - m[5] * m[6]) + m[2] * (m[3] * m[7] - m[4] * m[6]);
  if (std::fabs(det) < 1e-12) return false;
  double id = 1.0 / det;
  o[0] = (m[4] * m[8] - m[5] * m[7]) * id;
  o[1] = (m[2] * m[7] - m[1] * m[8]) * id;
  o[2] = (m[1] * m[5] - m[2] * m[4]) * id;
  o[3] = (m[5] * m[6] - m[3] * m[8]) * id;
  o[4] = (m[0] * m[8] - m[2] * m[6]) * id;
  o[5] = (m[2] * m[3] - m[0] * m[5]) * id;
  o[6] = (m[3] * m[7] - m[4] * m[6]) * id;
  o[7] = (m[1] * m[6] - m[0] * m[7]) * id;
  o[8] = (m[0] * m[4] - m[1] * m[3]) * id;
  return true;
}
}  // namespace

bool presentGeomInit() { return g_geom.build("presentgeom", kFullscreenVS, kGeomFS); }

void presentGeom(GLuint tex, int srcW, int srcH, int dstW, int dstH, const ExternalSettings& e, bool multiplyAlpha,
                 bool guides) {
  glDisable(GL_BLEND);
  g_geom.use();
  bindTex(0, tex);
  g_geom.seti("uSrc", 0);
  g_geom.seti("uMulAlpha", multiplyAlpha ? 1 : 0);
  // keystone
  double m[9], inv[9];
  float corners[8];
  for (int i = 0; i < 8; ++i) corners[i] = i < int(e.corners.size()) ? e.corners[size_t(i)] : (i == 2 || i == 4 || i == 5 || i == 7 ? 1.f : 0.f);
  squareToQuad(corners, m);
  if (!invert3(m, inv)) {
    double id[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    for (int i = 0; i < 9; ++i) inv[i] = id[i];
  }
  float fm[9];
  for (int i = 0; i < 9; ++i) fm[i] = float(inv[i]);
  glUniformMatrix3fv(g_geom.loc("uHinv"), 1, GL_TRUE, fm);
  // the picture in the canvas: fit / fill / stretch, then scale and position
  float srcA = float(srcW) / std::max(1, srcH), dstA = float(dstW) / std::max(1, dstH);
  float fw = 1, fh = 1;
  if (e.fit == FIT_FIT) {
    if (srcA > dstA) fh = dstA / srcA;
    else fw = srcA / dstA;
  } else if (e.fit == FIT_FILL) {
    if (srcA > dstA) fw = srcA / dstA;
    else fh = dstA / srcA;
  }
  fw *= e.scale * e.scaleX;
  fh *= e.scale * e.scaleY;
  g_geom.set2f("uC", 0.5f + e.posX * 0.5f, 0.5f + e.posY * 0.5f);
  g_geom.set2f("uS", std::max(1e-4f, fw), std::max(1e-4f, fh));
  glUniform4f(g_geom.loc("uMask"), e.maskL, e.maskR, e.maskT, e.maskB);
  g_geom.setf("uSoft", e.maskSoft);
  g_geom.seti("uGuides", guides ? 1 : 0);
  g_geom.set2f("uDst", float(dstW), float(dstH));
  // a screen bigger than the picture (e.g. 4K from 1080p): sharp bicubic upscale
  float qx = std::fabs(corners[2] - corners[0]), qy = std::fabs(corners[7] - corners[1]);
  bool sharp = fw * qx * dstW > srcW * 1.05f || fh * qy * dstH > srcH * 1.05f;
  g_geom.seti("uSharp", sharp ? 1 : 0);
  g_geom.set2f("uSrcSize", float(std::max(1, srcW)), float(std::max(1, srcH)));
  drawFullscreen();
}
