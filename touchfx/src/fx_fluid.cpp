// Fluid / smoke: a small GPU Navier-Stokes solver. Fingers push the fluid and inject coloured dye.
#include <algorithm>
#include <cmath>

#include "effects.hpp"

namespace {

const char* kCurlFS = R"(
in vec2 vUv; out vec4 o;
uniform sampler2D uVel; uniform vec2 uTexel;
void main() {
  float L = texture(uVel, vUv - vec2(uTexel.x, 0.0)).y;
  float R = texture(uVel, vUv + vec2(uTexel.x, 0.0)).y;
  float T = texture(uVel, vUv + vec2(0.0, uTexel.y)).x;
  float B = texture(uVel, vUv - vec2(0.0, uTexel.y)).x;
  o = vec4(0.5 * (R - L - T + B), 0.0, 0.0, 1.0);
}
)";

const char* kVorticityFS = R"(
in vec2 vUv; out vec4 o;
uniform sampler2D uVel; uniform sampler2D uCurl; uniform vec2 uTexel;
uniform float uCurlStr; uniform float uDt;
void main() {
  float L = texture(uCurl, vUv - vec2(uTexel.x, 0.0)).x;
  float R = texture(uCurl, vUv + vec2(uTexel.x, 0.0)).x;
  float T = texture(uCurl, vUv + vec2(0.0, uTexel.y)).x;
  float B = texture(uCurl, vUv - vec2(0.0, uTexel.y)).x;
  float C = texture(uCurl, vUv).x;
  vec2 force = 0.5 * vec2(abs(T) - abs(B), abs(R) - abs(L));
  force /= length(force) + 0.0001;
  force *= uCurlStr * C;
  force.y *= -1.0;
  vec2 v = texture(uVel, vUv).xy + force * uDt;
  o = vec4(clamp(v, -1000.0, 1000.0), 0.0, 1.0);
}
)";

const char* kDivergenceFS = R"(
in vec2 vUv; out vec4 o;
uniform sampler2D uVel; uniform vec2 uTexel;
void main() {
  float L = texture(uVel, vUv - vec2(uTexel.x, 0.0)).x;
  float R = texture(uVel, vUv + vec2(uTexel.x, 0.0)).x;
  float T = texture(uVel, vUv + vec2(0.0, uTexel.y)).y;
  float B = texture(uVel, vUv - vec2(0.0, uTexel.y)).y;
  vec2 C = texture(uVel, vUv).xy;
  if (vUv.x - uTexel.x < 0.0) L = -C.x;
  if (vUv.x + uTexel.x > 1.0) R = -C.x;
  if (vUv.y + uTexel.y > 1.0) T = -C.y;
  if (vUv.y - uTexel.y < 0.0) B = -C.y;
  o = vec4(0.5 * (R - L + T - B), 0.0, 0.0, 1.0);
}
)";

const char* kPressureFS = R"(
in vec2 vUv; out vec4 o;
uniform sampler2D uPressure; uniform sampler2D uDivergence; uniform vec2 uTexel;
void main() {
  float L = texture(uPressure, vUv - vec2(uTexel.x, 0.0)).x;
  float R = texture(uPressure, vUv + vec2(uTexel.x, 0.0)).x;
  float T = texture(uPressure, vUv + vec2(0.0, uTexel.y)).x;
  float B = texture(uPressure, vUv - vec2(0.0, uTexel.y)).x;
  float div = texture(uDivergence, vUv).x;
  o = vec4((L + R + B + T - div) * 0.25, 0.0, 0.0, 1.0);
}
)";

const char* kGradientFS = R"(
in vec2 vUv; out vec4 o;
uniform sampler2D uPressure; uniform sampler2D uVel; uniform vec2 uTexel;
void main() {
  float L = texture(uPressure, vUv - vec2(uTexel.x, 0.0)).x;
  float R = texture(uPressure, vUv + vec2(uTexel.x, 0.0)).x;
  float T = texture(uPressure, vUv + vec2(0.0, uTexel.y)).x;
  float B = texture(uPressure, vUv - vec2(0.0, uTexel.y)).x;
  vec2 v = texture(uVel, vUv).xy - vec2(R - L, T - B);
  o = vec4(v, 0.0, 1.0);
}
)";

const char* kAdvectFS = R"(
in vec2 vUv; out vec4 o;
uniform sampler2D uVel; uniform sampler2D uSrc; uniform vec2 uTexel;
uniform float uDt; uniform float uDiss; uniform float uDissDt; uniform float uCap;
void main() {
  vec2 coord = vUv - uDt * texture(uVel, vUv).xy * uTexel;
  vec4 v = texture(uSrc, coord) / (1.0 + uDiss * uDissDt);
  // dye: a soft ceiling, so smoke held in one place saturates instead of piling up to a white blob
  if (uCap > 0.0) v.rgb = uCap * (vec3(1.0) - exp(-max(v.rgb, vec3(0.0)) / uCap));
  o = v;
}
)";

// FLAME / AURORA: hot smoke rises (the dye's density pushes the velocity up)
const char* kBuoyFS = R"(
in vec2 vUv; out vec4 o;
uniform sampler2D uVel; uniform sampler2D uDye; uniform float uLift; uniform float uDt;
void main() {
  vec2 v = texture(uVel, vUv).xy;
  float h = dot(texture(uDye, vUv).rgb, vec3(0.333));
  v.y += uLift * min(h, 2.0) * uDt;
  o = vec4(v, 0.0, 1.0);
}
)";

// Heat looks: the dye is a density, coloured through the palette (dark, low, mid, high) like glowing smoke
const char* kHeatFS = R"(
in vec2 vUv; out vec4 o;
uniform sampler2D uDye; uniform vec3 uC0, uC1, uC2; uniform int uLook; uniform float uTime, uGain;
uniform vec2 uTexel; uniform float uAspect;
float hh(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
vec3 ramp(float t) {
  t = clamp(t, 0.0, 1.0);
  if (t < 0.3) return uC0 * (t / 0.3);
  if (t < 0.65) return mix(uC0, uC1, (t - 0.3) / 0.35);
  return mix(uC1, uC2, (t - 0.65) / 0.35);
}
float dens(vec2 uv) { return dot(texture(uDye, uv).rgb, vec3(0.333)); }
void main() {
  float h = dens(vUv);
  float t;
  vec3 extra = vec3(0.0);
  if (uLook == 1) {          // INK: deep and contrasty
    t = pow(1.0 - exp(-h * 2.6), 1.35);
  } else if (uLook == 2) {   // SMOKE: soft
    t = 1.0 - exp(-h * 1.5);
    t *= 0.85;
  } else if (uLook == 3) {   // FLAME: hot core
    t = pow(1.0 - exp(-h * 2.2), 0.75);
    extra = uC2 * pow(t, 6.0) * 0.8;
  } else if (uLook == 4 || uLook == 5) {  // NEBULA / GALAXY: gas with stars inside
    t = 1.0 - exp(-h * 2.0);
    vec2 g = vUv * vec2(uAspect, 1.0) * 140.0;
    vec2 id = floor(g);
    float r = hh(id);
    vec2 f = fract(g) - 0.5 - (vec2(hh(id + 3.1), hh(id + 7.7)) - 0.5) * 0.6;
    float tw = 0.5 + 0.5 * sin(uTime * (2.0 + r * 4.0) + r * 40.0);
    float star = step(uLook == 5 ? 0.93 : 0.96, r) * smoothstep(0.12, 0.0, length(f)) * tw;
    extra = mix(uC2, vec3(1.0), 0.6) * star * smoothstep(0.05, 0.4, t) * 1.6;
  } else if (uLook == 6) {   // AURORA: curtains, streaked upwards
    float s = 0.0, w = 0.0;
    for (int i = 0; i < 8; ++i) {
      float k = float(i);
      float wt = 1.0 - k / 8.0;
      s += dens(vUv - vec2(sin(vUv.y * 9.0 + uTime) * 0.004, k * 0.012)) * wt;
      w += wt;
    }
    h = s / w;
    t = 1.0 - exp(-h * 2.2);
    t *= 0.9 + 0.1 * sin(vUv.x * uAspect * 14.0 + h * 6.0 + uTime * 0.3);
  } else if (uLook == 7) {   // LAVA: blobs with a dark crust at the edges
    float b = smoothstep(0.08, 0.16, h);
    float crust = smoothstep(0.08, 0.12, h) * (1.0 - smoothstep(0.14, 0.26, h));
    t = b * (0.55 + 0.45 * (1.0 - exp(-h * 1.5)));
    t = mix(t, t * 0.35, crust);
  } else if (uLook == 8) {   // MARBLE: veins
    float d = 1.0 - exp(-h * 2.0);
    float v = 0.5 + 0.5 * sin(h * 22.0);
    t = d * mix(0.45, 1.0, pow(v, 3.0));
  } else if (uLook == 12) {  // SILK: bright threads where the density folds (its gradient)
    float dx = dens(vUv + vec2(uTexel.x, 0.0)) - dens(vUv - vec2(uTexel.x, 0.0));
    float dy = dens(vUv + vec2(0.0, uTexel.y)) - dens(vUv - vec2(0.0, uTexel.y));
    float g = length(vec2(dx, dy)) * 9.0;
    t = clamp(g, 0.0, 1.0) * 0.9 + (1.0 - exp(-h * 1.2)) * 0.25;
  } else if (uLook == 16) {  // PLASMA: bands moving through it
    float d = 1.0 - exp(-h * 2.0);
    float b = 0.5 + 0.5 * sin(h * 34.0 - uTime * 3.0 + vUv.x * 5.0);
    t = d * mix(0.35, 1.0, b * b);
    extra = uC2 * pow(b, 16.0) * d * 0.6;
  } else if (uLook == 17) {  // WATERCOLOUR: soft body, darker drying rim
    float d = 1.0 - exp(-h * 1.6);
    float rim = smoothstep(0.03, 0.08, h) * (1.0 - smoothstep(0.08, 0.2, h));
    t = d * 0.6 + rim * 0.45;
  } else if (uLook == 18) {  // CHROME: the density as a shiny surface
    float dx = dens(vUv + vec2(uTexel.x * 2.0, 0.0)) - dens(vUv - vec2(uTexel.x * 2.0, 0.0));
    float dy = dens(vUv + vec2(0.0, uTexel.y * 2.0)) - dens(vUv - vec2(0.0, uTexel.y * 2.0));
    vec3 n = normalize(vec3(-dx * 28.0, -dy * 28.0, 1.0));
    float mask = smoothstep(0.05, 0.15, h);
    float env = 0.5 + 0.5 * n.y;
    t = mask * (0.25 + 0.6 * env);
    vec3 H = normalize(vec3(-0.4, 0.5, 1.0));
    extra = mix(uC2, vec3(1.0), 0.7) * pow(max(dot(n, H), 0.0), 24.0) * mask * 1.6;
  } else if (uLook == 20) {  // FIREBALL: like flame, hotter
    t = pow(1.0 - exp(-h * 2.6), 0.7);
    extra = mix(uC2, vec3(1.0), 0.5) * pow(t, 5.0);
  } else {                   // VORTEX / JET / PULSE / CYCLONE / STIR / COMET / RINGS
    t = pow(1.0 - exp(-h * 2.2), 1.15);
    if (uLook == 15) extra = uC2 * pow(t, 4.0) * 0.6;
  }
  vec3 col = (ramp(t) + extra) * uGain;
  o = vec4(col, clamp(max(col.r, max(col.g, col.b)), 0.0, 1.0));
}
)";

const char* kScaleFS = R"(
in vec2 vUv; out vec4 o;
uniform sampler2D uSrc; uniform float uValue;
void main() { o = texture(uSrc, vUv) * uValue; }
)";

class Fluid : public Effect {
 public:
  bool init() override {
    bool ok = true;
    ok &= pCurl.build("fluid.curl", kFullscreenVS, kCurlFS);
    ok &= pVort.build("fluid.vorticity", kFullscreenVS, kVorticityFS);
    ok &= pDiv.build("fluid.divergence", kFullscreenVS, kDivergenceFS);
    ok &= pPress.build("fluid.pressure", kFullscreenVS, kPressureFS);
    ok &= pGrad.build("fluid.gradient", kFullscreenVS, kGradientFS);
    ok &= pAdvect.build("fluid.advect", kFullscreenVS, kAdvectFS);
    ok &= pScale.build("fluid.scale", kFullscreenVS, kScaleFS);
    ok &= pBuoy.build("fluid.buoy", kFullscreenVS, kBuoyFS);
    ok &= pHeat.build("fluid.heat", kFullscreenVS, kHeatFS);
    return ok;
  }

  void resize(int W, int H) override {
    aspect = float(W) / float(H);
    simH = 160;
    simW = std::max(16, int(std::lround(simH * aspect)));
    dyeH = std::min(H, 720);
    dyeW = std::max(16, int(std::lround(dyeH * aspect)));
    vel.create(simW, simH, GL_RG16F, GL_RG, GL_HALF_FLOAT, GL_LINEAR);
    pressure.create(simW, simH, GL_R16F, GL_RED, GL_HALF_FLOAT, GL_NEAREST);
    divergence.create(simW, simH, GL_R16F, GL_RED, GL_HALF_FLOAT, GL_NEAREST);
    curl.create(simW, simH, GL_R16F, GL_RED, GL_HALF_FLOAT, GL_NEAREST);
    dye.create(dyeW, dyeH, GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, GL_LINEAR);
  }

  void clear() override {
    vel.clear();
    pressure.clear();
    dye.clear();
  }

  void frame(const FxCtx& c, const Target& out) override {
    const FluidSettings& s = c.look->fluid;
    float realDt = std::min(c.dt, 1.f / 20.f);
    float dt = realDt * c.speed;
    float tx = 1.f / simW, ty = 1.f / simH;

    if (c.fadeMul < 1.f) {
      scale(dye, c.fadeMul);
      scale(vel, std::sqrt(c.fadeMul));
    }

    const int look = std::clamp(s.look, 0, FLOOK_COUNT - 1);
    const bool heat = look != FLOOK_CLASSIC;
    // the beat (PULSE: rings pushed out on every beat)
    bool beatHit = std::floor(c.beat) != std::floor(lastBeat);
    lastBeat = c.beat;
    // ---- inject from fingers ----
    if (!c.live.empty()) {
      std::vector<Vec2> pts;
      std::vector<Vec3> vels, cols;
      std::vector<Vec2> vpts;  // extra velocity-only pushes (vortex rings, pulse rings)
      std::vector<Vec3> vvels;
      std::vector<Vec2> rpts;  // extra dye (smoke rings)
      std::vector<Vec3> rcols;
      float force = mixf(0.6f, 4.0f, s.force) * std::sqrt(c.drive);
      float cyc = c.time * 0.12f * c.speed;  // gradient = colours cycle over time, offset per finger
      for (const Emitter& e : c.live) {
        if (int(pts.size()) >= kMaxSplats) break;
        pts.push_back(e.pos);
        // A slowly turning push keeps the smoke alive when the finger holds still.
        Vec2 idle = e.m * Vec2(std::cos(c.time * 2.3f + e.touch * 2.f), std::sin(c.time * 2.3f + e.touch * 2.f));
        Vec2 v = e.vel * (simH * force) + idle * (simH * 0.25f * force);
        vels.push_back(Vec3(v.x, v.y, 0));
        float g = fractf(cyc + e.touch * 0.37f);
        g = g < 0.5f ? g * 2.f : 2.f - g * 2.f;
        float ct = c.colorT(&e, g, hash01(uint32_t(c.time * 4.f) * 31u + e.touch));
        float amt = mixf(0.02f, 0.28f, s.intensity) * (0.6f + std::min(e.speed, 2.f)) * (realDt * 60.f) * c.drive;
        if (heat) {
          float k = amt * (look == FLOOK_JET ? 0.7f : 1.f) * 0.75f;
          cols.push_back(Vec3(k, k, k));
        } else {
          cols.push_back(c.color(ct) * amt);
        }
        if (look == FLOOK_JET) vels.back() = vels.back() * 2.2f;
        if (look == FLOOK_FLAME || look == FLOOK_AURORA || look == FLOOK_FIREBALL) vels.back() = vels.back() * 0.6f;
        if (look == FLOOK_COMET) {  // a bright head pushed along the motion
          vels.back() = vels.back() * 1.8f;
          cols.back() = cols.back() * 1.6f;
        }
        if (look == FLOOK_STIR) {  // only shows when stirred fast
          float k = std::min(1.f, e.speed * e.speed * 1.5f);
          cols.back() = cols.back() * k;
          vels.back() = vels.back() * 1.4f;
        }
        // SMOKE RINGS / FIREBALL: a ring of smoke blown out on the beat
        if ((look == FLOOK_RINGS || look == FLOOK_FIREBALL) && beatHit && int(vpts.size()) + 10 <= kMaxSplats &&
            int(rpts.size()) + 10 <= kMaxSplats) {
          float r = mixf(0.015f, 0.05f, s.size);
          for (int k = 0; k < 10; ++k) {
            float a = kTau * k / 10.f;
            Vec2 d(std::cos(a), std::sin(a));
            Vec2 at = e.pos + Vec2(d.x * r / aspect, d.y * r);
            float f = simH * force * (look == FLOOK_FIREBALL ? 3.5f : 2.f);
            vpts.push_back(at);
            vvels.push_back(Vec3(d.x * f, d.y * f, 0));
            float k2 = mixf(0.3f, 1.2f, s.intensity);
            rpts.push_back(at);
            rcols.push_back(Vec3(k2, k2, k2));
          }
        }
        // VORTEX / GALAXY: the liquid winds around each finger (spiral arms)
        if ((look == FLOOK_VORTEX || look == FLOOK_GALAXY) && int(vpts.size()) + 6 <= kMaxSplats) {
          float r = mixf(0.03f, 0.09f, s.size);
          float spinDir = (e.touch % 2 ? 1.f : -1.f) * (e.m.a * e.m.d - e.m.b * e.m.c < 0 ? -1.f : 1.f);
          for (int k = 0; k < 6; ++k) {
            float a = kTau * k / 6.f + c.time * 0.8f;
            Vec2 off(std::cos(a) * r / aspect, std::sin(a) * r);
            Vec2 tang(-std::sin(a), std::cos(a));
            float f = simH * force * 0.9f * spinDir;
            vpts.push_back(e.pos + off);
            vvels.push_back(Vec3(tang.x * f, tang.y * f, 0));
          }
        }
        // PULSE: a ring pushed outwards on the beat
        if (look == FLOOK_PULSE && beatHit && int(vpts.size()) + 8 <= kMaxSplats) {
          float r = mixf(0.02f, 0.06f, s.size);
          for (int k = 0; k < 8; ++k) {
            float a = kTau * k / 8.f;
            Vec2 d(std::cos(a), std::sin(a));
            float f = simH * force * 3.f;
            vpts.push_back(e.pos + Vec2(d.x * r / aspect, d.y * r));
            vvels.push_back(Vec3(d.x * f, d.y * f, 0));
          }
        }
      }
      float radius = mixf(0.0002f, 0.006f, s.size * s.size);
      if (look == FLOOK_JET) radius *= 0.5f;
      fxSplat(vel, aspect, pts, vels, radius * 1.5f);
      if (!vpts.empty()) fxSplat(vel, aspect, vpts, vvels, radius * 1.2f);
      fxSplat(dye, aspect, pts, cols, look == FLOOK_COMET ? radius * 0.6f : radius);
      if (!rpts.empty()) fxSplat(dye, aspect, rpts, rcols, radius * 0.5f);
    }

    // ---- simulate ----
    glDisable(GL_BLEND);
    curl.bind();
    pCurl.use();
    bindTex(0, vel.read().tex);
    pCurl.seti("uVel", 0);
    pCurl.set2f("uTexel", tx, ty);
    drawFullscreen();

    vel.write().bind();
    pVort.use();
    bindTex(0, vel.read().tex);
    bindTex(1, curl.tex);
    pVort.seti("uVel", 0);
    pVort.seti("uCurl", 1);
    pVort.set2f("uTexel", tx, ty);
    pVort.setf("uCurlStr", mixf(0.f, 45.f, s.swirl));
    pVort.setf("uDt", dt);
    drawFullscreen();
    vel.swap();

    divergence.bind();
    pDiv.use();
    bindTex(0, vel.read().tex);
    pDiv.seti("uVel", 0);
    pDiv.set2f("uTexel", tx, ty);
    drawFullscreen();

    scale(pressure, 0.8f);
    pPress.use();
    pPress.seti("uPressure", 0);
    pPress.seti("uDivergence", 1);
    pPress.set2f("uTexel", tx, ty);
    bindTex(1, divergence.tex);
    for (int i = 0; i < 20; ++i) {
      pressure.write().bind();
      bindTex(0, pressure.read().tex);
      drawFullscreen();
      pressure.swap();
    }

    vel.write().bind();
    pGrad.use();
    bindTex(0, pressure.read().tex);
    bindTex(1, vel.read().tex);
    pGrad.seti("uPressure", 0);
    pGrad.seti("uVel", 1);
    pGrad.set2f("uTexel", tx, ty);
    drawFullscreen();
    vel.swap();

    // CYCLONE: the whole screen turns around the middle
    if (look == FLOOK_CYCLONE) {
      std::vector<Vec2> cp;
      std::vector<Vec3> cv;
      for (int k = 0; k < 12; ++k) {
        float a = kTau * k / 12.f + c.time * 0.2f;
        float r = 0.3f;
        Vec2 d(std::cos(a), std::sin(a));
        cp.push_back(Vec2(0.5f + d.x * r / aspect, 0.5f + d.y * r));
        float f = simH * mixf(0.3f, 1.2f, s.force) * 0.25f;
        cv.push_back(Vec3(-d.y * f, d.x * f, 0));
      }
      fxSplat(vel, aspect, cp, cv, 0.01f);
    }
    // FLAME / AURORA: the smoke rises
    if (look == FLOOK_FLAME || look == FLOOK_AURORA || look == FLOOK_FIREBALL) {
      vel.write().bind();
      pBuoy.use();
      bindTex(0, vel.read().tex);
      bindTex(1, dye.read().tex);
      pBuoy.seti("uVel", 0);
      pBuoy.seti("uDye", 1);
      pBuoy.setf("uLift", look == FLOOK_FLAME ? 260.f : 120.f);
      pBuoy.setf("uDt", dt);
      drawFullscreen();
      vel.swap();
    }
    // fading runs on real time (not the tempo), so slow tempos do not let the smoke build up
    advect(vel, vel.read().tex, dt, 0.25f, tx, ty, realDt, 0.f);
    float diss = mixf(2.5f, 0.04f, s.trail) * (look == FLOOK_FLAME || look == FLOOK_FIREBALL ? 2.2f : 1.f);
    advect(dye, vel.read().tex, dt, diss, tx, ty, realDt, heat ? mixf(0.6f, 1.6f, s.intensity) : mixf(0.35f, 1.6f, s.intensity));

    // ---- display ----
    if (!heat) {
      fxCopy(out, dye.read().tex, c.look->brightness * 1.05f);
      return;
    }
    out.bind();
    glDisable(GL_BLEND);
    pHeat.use();
    bindTex(0, dye.read().tex);
    pHeat.seti("uDye", 0);
    Vec3 c0 = c.color(0.f), c1 = c.color(0.5f), c2 = c.color(1.f);
    pHeat.set3f("uC0", c0.x, c0.y, c0.z);
    pHeat.set3f("uC1", c1.x, c1.y, c1.z);
    pHeat.set3f("uC2", c2.x, c2.y, c2.z);
    pHeat.seti("uLook", look);
    pHeat.setf("uTime", c.time);
    pHeat.setf("uGain", c.look->brightness * 1.25f);
    pHeat.set2f("uTexel", 1.f / dyeW, 1.f / dyeH);
    pHeat.setf("uAspect", aspect);
    drawFullscreen();
  }

 private:
  void scale(DoubleTarget& t, float v) {
    t.write().bind();
    glDisable(GL_BLEND);
    pScale.use();
    bindTex(0, t.read().tex);
    pScale.seti("uSrc", 0);
    pScale.setf("uValue", v);
    drawFullscreen();
    t.swap();
  }

  void advect(DoubleTarget& t, GLuint velTex, float dt, float diss, float tx, float ty, float dissDt, float cap) {
    t.write().bind();
    pAdvect.use();
    bindTex(0, velTex);
    bindTex(1, t.read().tex);
    pAdvect.seti("uVel", 0);
    pAdvect.seti("uSrc", 1);
    pAdvect.set2f("uTexel", tx, ty);
    pAdvect.setf("uDt", dt);
    pAdvect.setf("uDiss", diss);
    pAdvect.setf("uDissDt", dissDt);
    pAdvect.setf("uCap", cap);
    drawFullscreen();
    t.swap();
  }

  Program pCurl, pVort, pDiv, pPress, pGrad, pAdvect, pScale, pBuoy, pHeat;
  double lastBeat = 0;
  DoubleTarget vel, pressure, dye;
  Target divergence, curl;
  int simW = 0, simH = 0, dyeW = 0, dyeH = 0;
  float aspect = 1;
};

}  // namespace

std::unique_ptr<Effect> makeFluid() { return std::make_unique<Fluid>(); }
