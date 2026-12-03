#include "outfx.hpp"

#include <algorithm>
#include <cmath>

const char* kOutFxNames[OFX_COUNT] = {"PIXELATE", "RGB SPLIT", "MIRROR", "BLUR / GLOW", "COLOUR",
                                      "TRAILS",   "WAVE",      "SCANLINES", "POSTERIZE", "EDGES"};

const OutFxInfo& outFxInfo(int type) {
  static const OutFxInfo k[OFX_COUNT] = {
      {{"SQUARE", "DOTS", "HEX", "LINES"}, 4, "Pixel size", "Gap", "Softness"},
      {{"SPLIT", "GLITCH", nullptr, nullptr}, 2, "Offset", "Angle", "Glitch"},
      {{"L | R", "U | D", "QUAD", "KALEIDO"}, 4, "Mix", "Segments", "Rotation"},
      {{"BLUR", "GLOW", nullptr, nullptr}, 2, "Size", nullptr, nullptr},
      {{"HUE", "INVERT", "MONO", "TINT"}, 4, "Amount", "Hue", "Contrast"},
      {{"FADE", "ZOOM", "SPIN", nullptr}, 3, "Length", "Drift", nullptr},
      {{"HORIZ", "VERT", "RIPPLE", nullptr}, 3, "Strength", "Size", "Speed"},
      {{"LINES", "VHS", nullptr, nullptr}, 2, "Strength", "Density", "Noise"},
      {{"STEPS", nullptr, nullptr, nullptr}, 1, "Amount", nullptr, nullptr},
      {{"EDGES", "NEON", nullptr, nullptr}, 2, "Amount", "Keep picture", nullptr},
  };
  return k[std::clamp(type, 0, OFX_COUNT - 1)];
}

namespace {
const char* kOutFxFS = R"(
in vec2 vUv; out vec4 o;
uniform sampler2D uSrc; uniform sampler2D uHist;
uniform int uType, uMode; uniform float uAmt, uA, uB, uTime; uniform vec2 uSize;
vec3 hueRot(vec3 c, float h) {
  const vec3 k = vec3(0.57735);
  float ca = cos(h), sa = sin(h);
  return c * ca + cross(k, c) * sa + k * dot(k, c) * (1.0 - ca);
}
float h21(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
vec4 tap(vec2 uv) { return texture(uSrc, clamp(uv, vec2(0.0), vec2(1.0))); }
void main() {
  vec2 uv = vUv;
  vec2 px = 1.0 / uSize;
  float aspect = uSize.x / uSize.y;
  if (uType == 0) {  // PIXELATE: from 2 px to a quarter of the height
    float cell = mix(2.0, uSize.y * 0.25, pow(uAmt, 2.2));
    if (uMode == 2) {  // hexagons
      vec2 p = uv * uSize / cell;
      vec2 r = vec2(1.0, 1.7320508);
      vec2 h = r * 0.5;
      vec2 a = mod(p, r) - h, b = mod(p - h, r) - h;
      vec2 g = dot(a, a) < dot(b, b) ? a : b;
      vec2 c = (p - g) * cell / uSize;
      float d = length(g) / 0.5;
      float edge = 1.0 - smoothstep(1.0 - uA * 0.6 - 0.02 - uB * 0.3, 1.0 - uA * 0.6 + 0.02, d);
      o = tap(c) * (uA > 0.02 ? edge : 1.0);
    } else if (uMode == 3) {  // horizontal lines (LED bars)
      float row = floor(uv.y * uSize.y / cell);
      float f = fract(uv.y * uSize.y / cell);
      vec4 c = tap(vec2(uv.x, (row + 0.5) * cell / uSize.y));
      float g = uA * 0.8;
      o = c * smoothstep(0.0, 0.05 + uB * 0.3, f - g * 0.5) * smoothstep(0.0, 0.05 + uB * 0.3, 1.0 - g * 0.5 - f);
    } else {
      vec2 cells = uSize / cell;
      vec2 id = floor(uv * cells);
      vec2 f = fract(uv * cells);
      vec4 c = tap((id + 0.5) / cells);
      if (uMode == 1) {  // round dots (LED wall)
        float r = 0.5 - uA * 0.35;
        float d = length(f - 0.5);
        o = c * (1.0 - smoothstep(r - 0.03 - uB * 0.25, r + 0.03, d));
      } else {
        float g = uA * 0.4;
        vec2 m = smoothstep(vec2(0.0), vec2(0.02 + uB * 0.2), f - g * 0.5) *
                 smoothstep(vec2(0.0), vec2(0.02 + uB * 0.2), 1.0 - g * 0.5 - f);
        o = c * (uA > 0.01 || uB > 0.01 ? m.x * m.y : 1.0);
      }
    }
  } else if (uType == 1) {  // RGB SPLIT (+ glitch slices)
    float ang = uA * 6.2831853;
    vec2 d = vec2(cos(ang), sin(ang) * aspect) * uAmt * 0.03;
    vec2 u = uv;
    if (uMode == 1 || uB > 0.0) {
      float t = floor(uTime * 12.0);
      float band = floor(uv.y * 24.0);
      float r = h21(vec2(band, t));
      float on = step(1.0 - (uMode == 1 ? 0.25 + uB * 0.5 : uB * 0.4), r);
      u.x += (h21(vec2(t, band)) - 0.5) * 0.12 * uAmt * on;
      d *= 1.0 + on * 2.0;
    }
    vec4 c = tap(u);
    float rr = tap(u + d).r, bb = tap(u - d).b;
    o = vec4(rr, c.g, bb, max(c.a, max(rr, bb)));
  } else if (uType == 2) {  // MIRROR
    vec2 p = uv;
    if (uMode == 0) p.x = p.x > 0.5 ? 1.0 - p.x : p.x;
    else if (uMode == 1) p.y = p.y > 0.5 ? 1.0 - p.y : p.y;
    else if (uMode == 2) p = 0.5 - abs(p - 0.5);
    else {
      vec2 q = (uv - 0.5) * vec2(aspect, 1.0);
      float seg = floor(mix(3.0, 16.0, uA));
      float a = atan(q.y, q.x) + uTime * (uB - 0.5) * 2.0;
      float w = 6.2831853 / seg;
      a = mod(a, w);
      a = abs(a - w * 0.5);
      p = vec2(cos(a), sin(a)) * length(q) / vec2(aspect, 1.0) + 0.5;
    }
    o = mix(tap(uv), tap(p), clamp(uAmt * 2.0, 0.0, 1.0));
  } else if (uType == 3) {  // BLUR / GLOW: 2-ring blur
    float r = uAmt * 0.03;
    vec4 sum = tap(uv) * 0.2;
    float wsum = 0.2;
    for (int i = 0; i < 12; ++i) {
      float a = float(i) * 0.5235988 + 0.26;
      vec2 d = vec2(cos(a) / aspect, sin(a));
      sum += tap(uv + d * r) * 0.1 + tap(uv + d * r * 0.45) * 0.14;
      wsum += 0.24;
    }
    vec4 b = sum / wsum;
    o = uMode == 1 ? tap(uv) + b * uAmt * 1.5 : b;
  } else if (uType == 4) {  // COLOUR
    vec4 c = tap(uv);
    vec3 k = c.rgb;
    if (uMode == 0) k = hueRot(k, (uA - 0.5) * 6.2831853 * uAmt * 2.0);
    else if (uMode == 1) k = mix(k, vec3(c.a) - k, uAmt);
    else if (uMode == 2) k = mix(k, vec3(dot(k, vec3(0.299, 0.587, 0.114))), uAmt);
    else {
      vec3 tint = hueRot(vec3(1.0, 0.25, 0.0), uA * 6.2831853);
      k = mix(k, dot(k, vec3(0.299, 0.587, 0.114)) * tint * 1.6, uAmt);
    }
    float con = mix(0.5, 2.0, uB);
    k = (k - 0.5 * c.a) * con + 0.5 * c.a;
    o = vec4(max(k, 0.0), c.a);
  } else if (uType == 5) {  // TRAILS: the last frames fade out behind (history kept outside)
    vec2 p = uv - 0.5;
    if (uMode == 1) p *= 1.0 - uA * 0.03;
    else if (uMode == 2) { float a = (uA - 0.5) * 0.06; p = mat2(cos(a), -sin(a), sin(a), cos(a)) * p; }
    vec4 h = texture(uHist, p + 0.5) * mix(0.6, 0.97, uAmt);
    o = max(tap(uv), h);
  } else if (uType == 6) {  // WAVE
    float f = mix(2.0, 30.0, uA), sp = (uB - 0.5) * 10.0, s = uAmt * 0.05;
    vec2 p = uv;
    if (uMode == 0) p.x += sin(uv.y * f + uTime * sp) * s;
    else if (uMode == 1) p.y += sin(uv.x * f + uTime * sp) * s;
    else {
      vec2 q = (uv - 0.5) * vec2(aspect, 1.0);
      float d = length(q);
      p += normalize(q + 1e-5) / vec2(aspect, 1.0) * sin(d * f * 2.0 - uTime * sp * 2.0) * s * 0.6;
    }
    o = tap(p);
  } else if (uType == 7) {  // SCANLINES / VHS
    vec2 p = uv;
    float t = uTime;
    if (uMode == 1) {
      p.x += (h21(vec2(floor(uv.y * uSize.y * 0.5), floor(t * 30.0))) - 0.5) * 0.006 * uB;
      p.x += sin(uv.y * 3.0 + t * 1.3) * 0.004 * uAmt;
    }
    vec4 c = tap(p);
    if (uMode == 1) { c.r = tap(p + vec2(0.003 * uAmt, 0.0)).r; }
    float lines = mix(uSize.y * 0.08, uSize.y * 0.5, uA);
    float l = 0.5 + 0.5 * sin(uv.y * lines * 3.1415927);
    c.rgb *= 1.0 - uAmt * 0.7 * (1.0 - l);
    c.rgb += (h21(uv * uSize + floor(t * 50.0)) - 0.5) * uB * 0.25 * min(c.a, 0.1 + 2.0 * dot(c.rgb, vec3(0.333)));
    o = vec4(max(c.rgb, 0.0), c.a);
  } else if (uType == 8) {  // POSTERIZE
    vec4 c = tap(uv);
    float n = floor(mix(12.0, 2.0, uAmt));
    o = vec4(floor(c.rgb * n + 0.5) / n, c.a);
  } else {  // EDGES / NEON
    vec4 c = tap(uv);
    float l = dot(c.rgb, vec3(0.333));
    float gx = dot(tap(uv + vec2(px.x, 0.0)).rgb - tap(uv - vec2(px.x, 0.0)).rgb, vec3(0.333));
    float gy = dot(tap(uv + vec2(0.0, px.y)).rgb - tap(uv - vec2(0.0, px.y)).rgb, vec3(0.333));
    float e = clamp(length(vec2(gx, gy)) * mix(2.0, 12.0, uAmt), 0.0, 1.0);
    vec3 col = uMode == 1 ? normalize(c.rgb + 0.05) * e * 1.5 : vec3(e);
    vec3 k = mix(col, c.rgb + col, uA);
    o = vec4(k, max(e, c.a * max(uA, step(0.999, c.a))));
  }
}
)";
}  // namespace

bool OutputFx::init() { return prog_.build("outfx", kFullscreenVS, kOutFxFS); }

bool OutputFx::active(const OutputFxSettings& s) const {
  for (const OutFxSlot& f : s.slots)
    if (f.on) return true;
  return false;
}

void OutputFx::apply(const Target& out, const OutputFxSettings& s, float time, float beatPhase) {
  bool trails = false;
  for (const OutFxSlot& f : s.slots) trails |= f.on && f.type == OFX_TRAILS;
  if (!trails && hist_.tex) hist_.destroy();
  if (!active(s) || !out.tex) return;
  if (tmp_.w != out.w || tmp_.h != out.h) tmp_.create(out.w, out.h, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_LINEAR);
  if (trails && (hist_.w != out.w || hist_.h != out.h)) {
    hist_.create(out.w, out.h, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_LINEAR);
    hist_.clear();
  }
  glDisable(GL_BLEND);
  float pulse = std::exp(-beatPhase * 5.f);  // 1 on the beat, falling away
  for (const OutFxSlot& f : s.slots) {
    if (!f.on) continue;
    float amt = f.beat ? f.amount * (0.25f + 0.75f * pulse) : f.amount;
    tmp_.bind();
    prog_.use();
    bindTex(0, out.tex);
    bindTex(1, hist_.tex ? hist_.tex : out.tex);
    prog_.seti("uSrc", 0);
    prog_.seti("uHist", 1);
    prog_.seti("uType", f.type);
    prog_.seti("uMode", f.mode);
    prog_.setf("uAmt", amt);
    prog_.setf("uA", f.a);
    prog_.setf("uB", f.b);
    prog_.setf("uTime", time);
    prog_.set2f("uSize", float(out.w), float(out.h));
    drawFullscreen();
    // back into the output (the next slot reads it)
    glBindFramebuffer(GL_READ_FRAMEBUFFER, tmp_.fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, out.fbo);
    glBlitFramebuffer(0, 0, out.w, out.h, 0, 0, out.w, out.h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    if (f.type == OFX_TRAILS && hist_.fbo) {
      glBindFramebuffer(GL_DRAW_FRAMEBUFFER, hist_.fbo);
      glBlitFramebuffer(0, 0, out.w, out.h, 0, 0, out.w, out.h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    }
  }
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
}
