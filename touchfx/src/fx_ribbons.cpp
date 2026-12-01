// Ribbons: each finger paints a wide brush stroke made of parallel colour bands (2 to 6, colours from the
// palette: low, mid, high, repeating). The brush trails the finger a little (Smoothing), gets thinner when fast
// (Brush) and the tail narrows to a point (Taper); turns too tight for its width are rounded off so the bands
// never fold. Paint: 0 = clean flat graphic, up to soft ragged edges, bristle streaks, blended band borders
// and a tail that breaks up like a dry brush as it fades.
// STAY: the paint stays where it was drawn and ripples in place; once the finger lifts it settles.
// FLOAT: the tail sways and the stroke drifts away softly, all of it together.
// The stroke's points are anchored to the paint (by distance along the stroke), so nothing shimmers when the
// head grows or the tail fades.
#include <algorithm>
#include <cmath>
#include <map>

#include "effects.hpp"

namespace {

const char* kRibbonVS = R"(
layout(location = 0) in vec2 aPos;
layout(location = 1) in float aAcross;
layout(location = 2) in float aAlpha;
layout(location = 3) in float aAlong;
uniform vec2 uRes;
out float vAcross; out float vAlpha; out float vAlong;
void main() {
  gl_Position = vec4(aPos / uRes * 2.0 - 1.0, 0.0, 1.0);
  vAcross = aAcross; vAlpha = aAlpha; vAlong = aAlong;
}
)";

// vAcross runs -1..1 across the stroke, vAlong along it (in stroke widths, fixed to the paint).
// Halo pass (uHalo = 1): a soft wide glow under the stroke.
const char* kRibbonFS = R"(
in float vAcross; in float vAlpha; in float vAlong;
out vec4 o;
uniform vec3 uCols[6]; uniform int uBands; uniform float uGap; uniform int uHalo; uniform float uGlow;
uniform float uAA, uPaint, uSeed;
float rhash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float rnoise(vec2 p) {
  vec2 i = floor(p), f = fract(p);
  f = f * f * (3.0 - 2.0 * f);
  return mix(mix(rhash(i), rhash(i + vec2(1.0, 0.0)), f.x), mix(rhash(i + vec2(0.0, 1.0)), rhash(i + vec2(1.0, 1.0)), f.x), f.y);
}
vec3 band(int b) {
  vec3 c = uCols[0];
  for (int i = 1; i < 6; ++i) if (i == b) c = uCols[i];
  return c;
}
void main() {
  if (uHalo == 1) {
    float g = 1.0 - abs(vAcross);
    vec3 avg = vec3(0.0);
    for (int i = 0; i < 6; ++i) if (i < uBands) avg += uCols[i];
    avg /= float(uBands);
    o = vec4(avg * g * g * uGlow * vAlpha, 0.0);
    return;
  }
  float P = uPaint;
  float side = vAcross > 0.0 ? 1.0 : 0.0;
  // ragged, soft edges (each side its own wobble along the stroke)
  float rag = rnoise(vec2(vAlong * 3.1 + uSeed, side * 17.0 + 3.0)) * 0.55 + rnoise(vec2(vAlong * 13.0 + uSeed, side * 29.0)) * 0.45;
  float edgeAt = 1.0 - P * (0.06 + 0.16 * rag);
  float soft = max(uAA * 2.0, P * 0.12);
  float edge = 1.0 - smoothstep(edgeAt - soft, edgeAt, abs(vAcross));
  // bands, with borders that wander a little and blend into each other
  float x = (vAcross * 0.5 + 0.5) * float(uBands) + (rnoise(vec2(vAlong * 1.4 + uSeed * 3.0, 11.0)) - 0.5) * 0.3 * P;
  int b = clamp(int(floor(x)), 0, uBands - 1);
  float f = fract(x);
  vec3 c = band(b);
  float bw = 0.04 + 0.2 * P;  // width of the blended border (in bands)
  if (f < bw && b > 0) c = mix(band(b - 1), c, 0.5 + 0.5 * f / bw);
  if (f > 1.0 - bw && b < uBands - 1) c = mix(c, band(b + 1), 0.5 * (f - (1.0 - bw)) / bw);
  // the thin dark line between the bands fades out as the look gets more painted
  float aa = uAA * float(uBands);
  float gap = uGap * (1.0 - P);
  float inBand = gap > 0.001 ? smoothstep(gap * 0.5, gap * 0.5 + aa, f) * (1.0 - smoothstep(1.0 - gap * 0.5 - aa, 1.0 - gap * 0.5, f)) : 1.0;
  inBand = max(inBand, P);
  // bristles: fine streaks across the stroke, stretched along it
  float br = rnoise(vec2(vAcross * 34.0 + uSeed * 7.0, vAlong * 0.55)) * 0.65 + rnoise(vec2(vAcross * 95.0 - uSeed, vAlong * 1.6)) * 0.35;
  float streak = mix(1.0, 0.55 + 0.6 * br, P);
  // dry brush: where the paint fades, it breaks up along the bristles instead of going see-through
  float a = vAlpha;
  if (P > 0.0) {
    float dry = smoothstep(br - 0.25, br + 0.05, vAlpha * 1.25);
    a = mix(vAlpha, min(1.0, vAlpha * 1.6) * dry, P);
  }
  a *= edge;
  o = vec4(c * inBand * streak * a, a);  // premultiplied: later strokes cover earlier ones
}
)";

struct Stroke {
  struct Pt {
    Vec2 p;  // pixels
    float born;
    float w = 1;     // width here (a fast stroke is thinner, like a real brush)
    float dist = 0;  // distance along the stroke from its start (pixels): anchors the paint
  };
  Vec2 tip, target;  // the brush tip trails the finger a little (lazy brush): smooth, no jitter
  float wf = 1;      // current width from the brush speed
  std::vector<Pt> pts;  // oldest first, the last one is the brush tip
  Vec3 cols[6];
  float phase = 0, seed = 0;
  bool seen = false;
  float stillSince = -1;  // when it stopped being drawn (finger lifted / release fade), else -1
  int order = 0;          // creation order, newer strokes are drawn on top
};

struct PathPt {
  Vec2 p;
  float age, w, dist;
};

class Ribbons : public Effect {
 public:
  bool init() override {
    bool ok = prog.build("ribbons", kRibbonVS, kRibbonFS);
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    const GLsizei st = 5 * sizeof(float);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, st, (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, st, (void*)(2 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, st, (void*)(3 * sizeof(float)));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, st, (void*)(4 * sizeof(float)));
    glBindVertexArray(0);
    return ok;
  }
  void resize(int W, int H) override { canvas.create(W, H, GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, GL_LINEAR); }
  void clear() override {
    strokes.clear();
    canvas.clear();
  }

  void frame(const FxCtx& c, const Target& out) override {
    const RibbonSettings& s = c.look->ribbons;
    float dt = std::min(c.dt, 0.05f);
    float px = c.H / 1080.f;
    clock += dt;
    float life = mixf(0.4f, 6.f, s.length * s.length);  // seconds a piece of the stroke stays
    float width = mixf(30.f, 320.f, s.width) * px;
    int bands = std::clamp(s.bands, 2, 6);
    float step = std::max(3.f * px, width * 0.06f);  // a new point every few pixels of brush travel
    // lazy brush: how quickly the tip catches up with the finger (Smoothing 0 = right under the finger)
    float follow = 1.f - std::exp(-dt * mixf(45.f, 3.5f, std::sqrt(s.smooth)));
    bool drawing = !c.releasing;  // during the release fade the finger is only kept "down" to fade the effect

    // ---- follow the fingers ----
    for (auto& kv : strokes) kv.second.seen = false;
    for (const Emitter& e : c.live) {
      int key = e.touch * 64 + e.mirror;
      auto found = strokes.find(key);
      // a finger touching again after its stroke was let go: a new stroke (the old one fades on its own)
      if (found != strokes.end() && found->second.stillSince >= 0 && drawing) {
        strokes[--retiredKey] = found->second;
        strokes.erase(found);
      }
      Stroke& st = strokes[key];
      Vec2 p(e.pos.x * c.W, e.pos.y * c.H);
      if (st.pts.empty()) {
        st.phase = hash01(uint32_t(key) * 2654435761u + uint32_t(clock * 10.f)) * kTau;
        st.seed = hash01(uint32_t(clock * 1000.f) * 747796405u + uint32_t(key)) * 100.f;
        st.order = ++orderCounter;
        st.tip = p;
        st.wf = 1.f;
        st.stillSince = -1;
        st.pts.push_back({p, clock, 1.f, 0.f});
        st.pts.push_back({p, clock, 1.f, 0.f});
      }
      st.target = p;
      st.seen = true;
      // band colours: palette low, mid, high, repeating (the colour mode applies)
      static const float kT[3] = {0.f, 0.5f, 1.f};
      for (int b = 0; b < bands; ++b) st.cols[b] = c.color(c.colorT(&e, kT[b % 3], hash01(uint32_t(key) * 31u + uint32_t(b))));
    }
    // ---- move the brush tips ----
    for (auto& kv : strokes) {
      Stroke& st = kv.second;
      if (st.pts.size() < 2) continue;
      // A lifted finger (or the release fade): the brush stops where it is and the stroke settles.
      if (!st.seen || !drawing) {
        if (st.stillSince < 0) st.stillSince = clock;
        continue;
      }
      Vec2 old = st.tip;
      st.tip = st.tip + (st.target - st.tip) * follow;
      float moved = length(st.tip - old);
      if (moved < 0.4f * px) continue;  // standing still: nothing changes (no swelling head when the finger stops)
      // faster = thinner (Brush), eased so the width breathes rather than jumps
      float speed = moved / std::max(dt, 1e-3f) / float(c.H);  // screen heights per second
      float wantW = std::clamp(1.f / (1.f + s.brush * 2.2f * speed), 0.3f, 1.f);
      st.wf += (wantW - st.wf) * std::min(1.f, dt * 6.f);
      Stroke::Pt& prev = st.pts[st.pts.size() - 2];
      Stroke::Pt& head = st.pts.back();
      head.p = st.tip;
      head.born = clock;
      head.w = st.wf;
      head.dist = prev.dist + length(st.tip - prev.p);
      if (length(st.tip - prev.p) >= step && st.pts.size() < 3000) st.pts.push_back(head);
    }
    // age out the tail (a point is kept just past the age limit, so the tail end can be cut exactly)
    for (auto it = strokes.begin(); it != strokes.end();) {
      Stroke& st = it->second;
      size_t drop = 0;
      while (drop + 2 < st.pts.size() && clock - st.pts[drop + 1].born > life) ++drop;
      if (drop) st.pts.erase(st.pts.begin(), st.pts.begin() + long(drop));
      bool gone = st.pts.empty() || (st.stillSince >= 0 && clock - st.pts.back().born > life);
      if (gone) it = strokes.erase(it);
      else ++it;
    }

    // ---- draw: oldest strokes first ----
    std::vector<const Stroke*> order;
    for (auto& kv : strokes) order.push_back(&kv.second);
    std::sort(order.begin(), order.end(), [](const Stroke* a, const Stroke* b) { return a->order < b->order; });

    canvas.bind();
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    prog.use();
    prog.set2f("uRes", float(c.W), float(c.H));
    prog.seti("uBands", bands);
    prog.setf("uGap", 0.06f);
    prog.setf("uAA", std::min(0.2f, 1.5f * px / std::max(1.f, width * 0.5f)));
    prog.setf("uGlow", s.glow * 0.6f);
    prog.setf("uPaint", std::clamp(s.paint, 0.f, 1.f));
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    float waveAmp = mixf(0.f, 0.9f, s.wave) * width;
    float flow = mixf(0.25f, 2.5f, s.flow) * std::clamp(c.speed, 0.3f, 3.f) * std::clamp(c.drive, 0.5f, 1.8f);
    for (const Stroke* st : order) {
      if (st->pts.size() < 2) continue;
      if (!build(*st, width, waveAmp, flow, life, c.gain, s.motion == RIBBON_FLOAT, s.taper)) continue;
      float cols[18];
      for (int b = 0; b < 6; ++b) {
        Vec3 v = st->cols[std::min(b, bands - 1)];
        cols[b * 3] = v.x;
        cols[b * 3 + 1] = v.y;
        cols[b * 3 + 2] = v.z;
      }
      prog.set3fv("uCols", cols, 6);
      prog.setf("uSeed", st->seed);
      if (s.glow > 0.01f) {  // soft halo, added under / around
        glBlendFunc(GL_ONE, GL_ONE);
        prog.seti("uHalo", 1);
        glBufferData(GL_ARRAY_BUFFER, halo.size() * sizeof(float), halo.data(), GL_STREAM_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, GLsizei(halo.size() / 5));
      }
      glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(float), verts.data(), GL_STREAM_DRAW);
      glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
      prog.seti("uHalo", 0);
      glDrawArrays(GL_TRIANGLES, 0, GLsizei(verts.size() / 5));
    }
    glBindVertexArray(0);
    glDisable(GL_BLEND);
    fxCopy(out, canvas.tex, c.look->brightness * 1.1f);
  }

 private:
  // Makes the stroke's triangles (and the halo's) into verts / halo.
  bool build(const Stroke& st, float width, float waveAmp, float flow, float life, float gain, bool floating, float taper) {
    const std::vector<Stroke::Pt>& P = st.pts;
    size_t n = P.size();
    if (n > 2 && length(P[n - 1].p - P[n - 2].p) < 1.f) --n;  // the tip sits on the last point: no direction yet
    if (n < 2) return false;
    auto ageOf = [&](size_t i) { return clock - P[i].born; };
    auto lerpPt = [&](size_t i, float t) {
      const Stroke::Pt &a = P[i], &b = P[i + 1];
      return PathPt{a.p + (b.p - a.p) * t, (ageOf(i)) + (ageOf(i + 1) - ageOf(i)) * t, a.w + (b.w - a.w) * t,
                    a.dist + (b.dist - a.dist) * t};
    };
    // 1. where the stroke starts: cut exactly where the paint reaches its age limit (a smooth retreat)
    PathPt start{P[0].p, ageOf(0), P[0].w, P[0].dist};
    size_t i0 = 0;
    if (ageOf(0) > life) {
      float a0 = ageOf(0), a1 = ageOf(1);
      float t = a0 > a1 ? std::clamp((a0 - life) / (a0 - a1), 0.f, 1.f) : 1.f;
      start = lerpPt(0, t);
    }
    // 2. points at fixed distances along the stroke (multiples of ds from its very start): they stay put when
    //    the head grows or the tail goes, so nothing shimmers
    const float ds = std::max(4.f, width * 0.25f);
    path.clear();
    path.push_back(start);
    float d = (std::floor(start.dist / ds) + 1.f) * ds;
    float dEnd = P[n - 1].dist;
    size_t seg = i0;
    while (d < dEnd - ds * 0.35f && path.size() < 6000) {
      while (seg + 2 < n && P[seg + 1].dist < d) ++seg;
      float sd = P[seg + 1].dist - P[seg].dist;
      float t = sd > 1e-4f ? std::clamp((d - P[seg].dist) / sd, 0.f, 1.f) : 1.f;
      path.push_back(lerpPt(seg, t));
      d += ds;
    }
    path.push_back(PathPt{P[n - 1].p, ageOf(n - 1), P[n - 1].w, P[n - 1].dist});
    const size_t m = path.size();
    if (m < 2) return false;
    float hw = width * 0.5f;
    // 3. round off turns tighter than the stroke can follow (the inner edge would fold over itself)
    limitCurvature(hw * 1.15f);

    // 4. motion. STAY: a small wave running down the tail (the head stays on the brush); once the finger lifts it
    //    settles like paint. FLOAT: the tail sways and the whole stroke drifts together (no part moves on its own).
    float calm = st.stillSince < 0 ? 1.f : std::exp(-(clock - st.stillSince) * 4.f);
    Vec2 drift = Vec2(std::sin((st.phase - kPi) * 0.45f), std::cos((st.phase - kPi) * 0.45f));  // mostly up
    base.assign(m, Vec2());
    for (size_t j = 0; j < m; ++j) base[j] = path[j].p;
    float headDist = path.back().dist;
    for (size_t j = 0; j < m; ++j) {
      Vec2 tan = base[std::min(m - 1, j + 1)] - base[j ? j - 1 : 0];
      float tl = length(tan);
      Vec2 nrm = tl > 1e-3f ? Vec2(-tan.y / tl, tan.x / tl) : Vec2(0, 1);
      float dh = std::max(0.f, headDist - path[j].dist) / width;  // widths from the head
      float ramp = std::clamp(dh / 1.5f, 0.f, 1.f);
      ramp = ramp * ramp * (3.f - 2.f * ramp);
      // several soft waves of different lengths and speeds, slowly swelling: more like cloth than a sine
      float dw = path[j].dist / width;  // anchored to the paint
      float w3 = std::sin(st.phase + clock * flow * 1.7f - dw / 2.2f) * 0.6f +
                 std::sin(st.phase * 1.7f + clock * flow * 1.1f - dw / 3.9f) * 0.3f +
                 std::sin(st.phase * 2.3f - clock * flow * 0.6f - dw / 1.3f) * 0.15f;
      float swell = 0.75f + 0.25f * std::sin(clock * 0.37f + st.phase * 3.1f);
      Vec2 off;
      if (floating) {
        float sway = std::clamp(dh / 6.f, 0.f, 1.f);  // calm near the head, wide down the tail
        off = nrm * (w3 * swell * waveAmp * (0.3f * ramp + 0.9f * sway));
        off += drift * (path[j].age * width * 0.35f);  // the same speed everywhere: it drifts as one piece
      } else {
        off = nrm * (w3 * swell * waveAmp * 0.3f * ramp * calm);
      }
      path[j].p = base[j] + off;
    }
    if (waveAmp > 0.f || floating) limitCurvature(hw * 1.15f);  // the motion can bend it again
    // 5. smooth and fine (Chaikin, twice: the corners are cut, never sharpened), keeping both ends
    for (int it = 0; it < 2; ++it) {
      tmp.clear();
      tmp.push_back(path.front());
      for (size_t i = 0; i + 1 < path.size(); ++i) {
        const PathPt &a = path[i], &b = path[i + 1];
        auto mixp = [&](float t) { return PathPt{a.p * (1 - t) + b.p * t, a.age * (1 - t) + b.age * t, a.w * (1 - t) + b.w * t, a.dist * (1 - t) + b.dist * t}; };
        tmp.push_back(mixp(0.25f));
        tmp.push_back(mixp(0.75f));
      }
      tmp.push_back(path.back());
      path.swap(tmp);
    }
    const size_t m2 = path.size();
    alphas.resize(m2);
    wfs.resize(m2);
    for (size_t j = 0; j < m2; ++j) {
      alphas[j] = gain * std::clamp((1.f - path[j].age / life) * 3.f, 0.f, 1.f);
      wfs[j] = path[j].w;
    }
    // taper: the tail end narrows to a point over the last part of the stroke (Taper sets how long)
    if (taper > 0.001f && m2 > 2) {
      float total = 0;
      for (size_t j = 1; j < m2; ++j) total += length(path[j].p - path[j - 1].p);
      float len = std::max(1.f, std::min(total * 0.6f, width * mixf(0.5f, 6.f, taper)));
      float acc = 0;
      for (size_t j = 0; j < m2; ++j) {
        if (j) acc += length(path[j].p - path[j - 1].p);
        if (acc >= len) break;
        float u = acc / len;
        wfs[j] *= mixf(1.f, 0.08f + 0.92f * u * (2.f - u), std::min(1.f, taper * 1.5f));
      }
    }

    // 6. a strip of quads plus round ends
    verts.clear();
    halo.clear();
    float hh = hw * 1.9f;
    Vec2 lastL, lastR, lastHL, lastHR;
    float lastA = 0, lastU = 0;
    bool any = false;
    Vec2 firstT, lastT, firstN, lastN;
    for (size_t i = 0; i < m2; ++i) {
      Vec2 tan = path[std::min(m2 - 1, i + 1)].p - path[i ? i - 1 : 0].p;
      float tl = length(tan);
      if (tl < 1e-4f) {
        tan = Vec2(1, 0);
        tl = 1;
      }
      tan = tan * (1.f / tl);
      Vec2 nrm(-tan.y, tan.x);
      if (i == 0) firstT = tan, firstN = nrm;
      lastT = tan;
      lastN = nrm;
      float wk = wfs[i];
      Vec2 q = path[i].p;
      Vec2 L = q + nrm * (hw * wk), R = q - nrm * (hw * wk);
      Vec2 HL = q + nrm * (hh * wk), HR = q - nrm * (hh * wk);
      float a = alphas[i];
      float u = path[i].dist / width;
      if (i > 0 && (a > 0.002f || lastA > 0.002f)) {
        any = true;
        float qv[6][5] = {{lastL.x, lastL.y, 1, lastA, lastU}, {lastR.x, lastR.y, -1, lastA, lastU}, {L.x, L.y, 1, a, u},
                          {L.x, L.y, 1, a, u},                  {lastR.x, lastR.y, -1, lastA, lastU}, {R.x, R.y, -1, a, u}};
        for (auto& v : qv) verts.insert(verts.end(), v, v + 5);
        float h[6][5] = {{lastHL.x, lastHL.y, 1, lastA, lastU}, {lastHR.x, lastHR.y, -1, lastA, lastU}, {HL.x, HL.y, 1, a, u},
                         {HL.x, HL.y, 1, a, u},                   {lastHR.x, lastHR.y, -1, lastA, lastU}, {HR.x, HR.y, -1, a, u}};
        for (auto& v : h) halo.insert(halo.end(), v, v + 5);
      }
      lastL = L;
      lastR = R;
      lastHL = HL;
      lastHR = HR;
      lastA = a;
      lastU = u;
    }
    // round ends: the bands carry on straight across a half disc, like the end of a wide brush
    float u1 = path.back().dist / width, u0 = path.front().dist / width;
    if (alphas.back() > 0.002f) {
      cap(verts, path.back().p, lastT, lastN, hw * wfs.back(), alphas.back(), u1, 0.5f * wfs.back());
      cap(halo, path.back().p, lastT, lastN, hh * wfs.back(), alphas.back(), u1, 0.95f * wfs.back());
    }
    if (alphas.front() > 0.002f) {
      cap(verts, path.front().p, firstT * -1.f, firstN, hw * wfs.front(), alphas.front(), u0, -0.5f * wfs.front());
      cap(halo, path.front().p, firstT * -1.f, firstN, hh * wfs.front(), alphas.front(), u0, -0.95f * wfs.front());
    }
    return any;
  }

  // Half disc at an end: out = the direction away from the stroke. across = position across the stroke (-1..1);
  // along continues past the end by `reach` widths, so the paint texture carries on into the cap.
  static void cap(std::vector<float>& v, Vec2 c, Vec2 out, Vec2 nrm, float r, float a, float along, float reach) {
    const int seg = 12;
    for (int k = 0; k < seg; ++k) {
      float p0 = kPi * k / seg, p1 = kPi * (k + 1) / seg;
      Vec2 d0 = nrm * std::cos(p0) + out * std::sin(p0), d1 = nrm * std::cos(p1) + out * std::sin(p1);
      Vec2 q0 = c + d0 * r, q1 = c + d1 * r;
      float t[3][5] = {{c.x, c.y, 0, a, along},
                       {q0.x, q0.y, std::cos(p0), a, along + reach * std::sin(p0)},
                       {q1.x, q1.y, std::cos(p1), a, along + reach * std::sin(p1)}};
      for (auto& x : t) v.insert(v.end(), x, x + 5);
    }
  }

  // Smooths `path` where it turns tighter than radius rmin, keeping both ends in place.
  void limitCurvature(float rmin) {
    const size_t m = path.size();
    if (m < 3) return;
    for (int it = 0; it < 60; ++it) {
      bool changed = false;
      for (size_t i = 1; i + 1 < m; ++i) {
        Vec2 a = path[i].p - path[i - 1].p, b = path[i + 1].p - path[i].p;
        float la = length(a), lb = length(b);
        if (la < 1e-4f || lb < 1e-4f) continue;
        float cosT = std::clamp((a.x * b.x + a.y * b.y) / (la * lb), -1.f, 1.f);
        float turn = std::acos(cosT);
        float span = 0.5f * (la + lb);
        if (turn * rmin > span * 1.02f + 1e-3f) {  // radius = span / turn is below rmin
          path[i].p = path[i].p * 0.4f + (path[i - 1].p + path[i + 1].p) * 0.3f;
          changed = true;
        }
      }
      if (!changed) break;
    }
  }

  Program prog;
  GLuint vao = 0, vbo = 0;
  std::map<int, Stroke> strokes;
  std::vector<float> verts, halo;
  std::vector<PathPt> path, tmp;
  std::vector<Vec2> base;
  std::vector<float> alphas, wfs;
  Target canvas;
  float clock = 0;
  int orderCounter = 0, retiredKey = -1;
};

}  // namespace

std::unique_ptr<Effect> makeRibbons() { return std::make_unique<Ribbons>(); }
