// Ribbons: satin ribbons, like a rhythmic gymnastics ribbon. Each finger holds the end of a long band; the band
// follows through with real inertia (a chain of points pulled along, with gravity and a gentle flow), and it
// turns in 3D as it travels: you see its front and its back, the light slides along the satin and it narrows
// where it is edge-on.
// SILK: a long narrow ribbon that twists a lot.  FLAG: a wide banner that waves and twists little.
// Settings: Stripes (colour bands along the ribbon), Length, Width, Flow (how much it waves by itself), Gravity,
// Glow, Smoothing (the hand trails the finger a little), Weight (light and floaty .. heavy), Twist, Shine.
// Let go and it carries on with its own momentum, drifts and fades.
#include <algorithm>
#include <cmath>
#include <map>

#include "effects.hpp"

namespace {

const char* kRibbonVS = R"(
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec3 aNrm;
layout(location = 2) in vec2 aTan;
layout(location = 3) in vec3 aUva;  // along 0..1 (head..tail), across 0..1, alpha
uniform vec2 uRes;
out vec3 vNrm; out vec2 vTan; out vec3 vUva;
void main() {
  gl_Position = vec4(aPos / uRes * 2.0 - 1.0, 0.0, 1.0);
  vNrm = aNrm; vTan = aTan; vUva = aUva;
}
)";

const char* kRibbonFS = R"(
in vec3 vNrm; in vec2 vTan; in vec3 vUva;
out vec4 o;
uniform vec3 uCols[6]; uniform int uStripes; uniform float uShine;
vec3 stripe(int b) {
  vec3 c = uCols[0];
  for (int i = 1; i < 6; ++i) if (i == b) c = uCols[i];
  return c;
}
void main() {
  float along = vUva.x, across = vUva.y, alpha = vUva.z;
  // stripes run along the ribbon (like a woven ribbon), soft borders
  float x = across * float(uStripes);
  int b = clamp(int(floor(x)), 0, uStripes - 1);
  float f = fract(x), bw = 0.1;
  vec3 c = stripe(b);
  if (f < bw && b > 0) c = mix(stripe(b - 1), c, 0.5 + 0.5 * f / bw);
  if (f > 1.0 - bw && b < uStripes - 1) c = mix(c, stripe(b + 1), 0.5 * (f - (1.0 - bw)) / bw);
  vec3 n = normalize(vNrm + vec3(0.0, 0.0, 1e-4));
  bool back = n.z < 0.0;
  if (back) { n = -n; c = mix(c, c.gbr, 0.25) * 0.8; }  // the back of the satin: a little darker, shifted
  vec3 L = normalize(vec3(-0.3, 0.6, 0.75));
  vec3 V = vec3(0.0, 0.0, 1.0);
  float diff = max(dot(n, L), 0.0);
  float face = n.z;  // facing us = bright, edge-on = dark
  // satin: a soft highlight stretched along the threads (Kajiya-Kay on the ribbon's direction)
  vec3 T = normalize(vec3(vTan, 0.0) - n * dot(vec3(vTan, 0.0), n) + 1e-5);
  vec3 H = normalize(L + V);
  float th = dot(T, H);
  float aniso = pow(sqrt(max(0.0, 1.0 - th * th)), mix(6.0, 80.0, uShine));
  float spec = aniso * uShine * 1.1 * smoothstep(0.0, 0.4, face);
  vec3 col = c * (0.16 + 0.55 * diff + 0.45 * face * face) + mix(c, vec3(1.0), 0.65) * spec;
  // soft edges (anti-aliased), and the tail fading out
  float aa = fwidth(across) * 1.2 + 1e-4;
  float edge = smoothstep(0.0, aa, across) * smoothstep(0.0, aa, 1.0 - across);
  float a = alpha * edge;
  o = vec4(col * a, a);
}
)";

struct Ribbon {
  std::vector<Vec2> p, q;  // the chain (pixels), head first; q = previous positions (verlet)
  std::vector<float> twist;  // the band's angle around its own length at each point
  Vec2 hand, handVel, target;
  float rest = 1;  // distance between points
  float spin = 0, phase = 0;
  float fade = 0;
  bool seen = false, released = false;
  uint32_t seed = 0;
  Vec3 cols[6];
  struct Copy {
    Vec2 head;
    Mat2 m;
  };
  std::vector<Copy> copies, lastCopies;  // mirror copies: where they are held and their transform
  int order = 0, mode = 0;
};

class Ribbons : public Effect {
 public:
  bool init() override {
    bool ok = prog.build("ribbons", kRibbonVS, kRibbonFS);
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    const GLsizei st = 10 * sizeof(float);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, st, (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, st, (void*)(2 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, st, (void*)(5 * sizeof(float)));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, st, (void*)(7 * sizeof(float)));
    glBindVertexArray(0);
    return ok;
  }
  void resize(int W, int H) override { canvas.create(W, H, GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, GL_LINEAR); }
  void clear() override {
    ribbons.clear();
    canvas.clear();
  }

  void frame(const FxCtx& c, const Target& out) override {
    const RibbonSettings& s = c.look->ribbons;
    float dt = std::min(c.dt, 0.05f);
    clock += dt;
    float px = c.H / 1080.f;
    int mode = std::clamp(s.motion, 0, RIBBON_MOTION_COUNT - 1);
    int stripes = std::clamp(s.bands, 1, 6);
    bool drawing = !c.releasing;
    float follow = 1.f - std::exp(-dt * mixf(45.f, 5.f, std::sqrt(std::clamp(s.smooth, 0.f, 1.f))));

    // ---- fingers: one ribbon per finger (mirror copies are drawn from it) ----
    for (auto& kv : ribbons) {
      kv.second.seen = false;
      kv.second.copies.clear();
    }
    for (const Emitter& e : c.live) {
      int key = e.touch;
      auto found = ribbons.find(key);
      if (found != ribbons.end() && found->second.released && drawing) {  // touching again: a new ribbon
        ribbons[--retiredKey] = found->second;
        ribbons.erase(found);
      }
      Ribbon& rb = ribbons[key];
      Vec2 p(e.pos.x * c.W, e.pos.y * c.H);
      if (e.mirror == 0 || rb.p.empty()) {
        if (rb.p.empty() || rb.mode != mode) make(rb, s, mode, p, px, uint32_t(key) * 7919u + uint32_t(clock * 100.f));
        rb.seen = true;
        rb.target = p;
        static const float kT[3] = {0.f, 0.5f, 1.f};
        for (int b = 0; b < stripes; ++b)
          rb.cols[b] = c.color(c.colorT(&e, stripes > 1 ? kT[b % 3] : 0.6f, hash01(uint32_t(key) * 31u + uint32_t(b))));
      }
      rb.copies.push_back({p, e.m});
    }
    for (auto& kv : ribbons) {
      Ribbon& rb = kv.second;
      if (rb.copies.empty()) rb.copies = rb.lastCopies;
      else rb.lastCopies = rb.copies;
    }

    // ---- simulate ----
    float fadeTime = mixf(0.8f, 3.5f, std::clamp(s.length, 0.f, 1.f));
    for (auto it = ribbons.begin(); it != ribbons.end();) {
      Ribbon& rb = it->second;
      bool holding = rb.seen && drawing && !rb.released;
      if (!holding) rb.released = true;
      rb.fade = holding ? std::min(1.f, rb.fade + dt * 6.f) : rb.fade - dt / fadeTime;
      if (rb.fade <= 0.f && rb.released) {
        it = ribbons.erase(it);
        continue;
      }
      if (holding) {
        Vec2 old = rb.hand;
        rb.hand = old + (rb.target - old) * follow;
        Vec2 v = (rb.hand - old) * (1.f / std::max(dt, 1e-3f));
        rb.handVel = rb.handVel + (v - rb.handVel) * std::min(1.f, dt * 10.f);
      }
      int sub = 2;
      for (int k = 0; k < sub; ++k) step(rb, s, dt / sub, px, holding);
      ++it;
    }

    // ---- draw (oldest first) ----
    std::vector<const Ribbon*> order;
    for (auto& kv : ribbons) order.push_back(&kv.second);
    std::sort(order.begin(), order.end(), [](const Ribbon* a, const Ribbon* b) { return a->order < b->order; });
    canvas.bind();
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    prog.use();
    prog.set2f("uRes", float(c.W), float(c.H));
    prog.seti("uStripes", stripes);
    prog.setf("uShine", std::clamp(s.paint, 0.f, 1.f));
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    float width = (mode == RIBBON_SILK ? mixf(16.f, 110.f, s.width) : mixf(60.f, 360.f, s.width)) * px;
    for (const Ribbon* rb : order) {
      float cols[18];
      for (int b = 0; b < 6; ++b) {
        Vec3 v = rb->cols[std::min(b, stripes - 1)];
        cols[b * 3] = v.x;
        cols[b * 3 + 1] = v.y;
        cols[b * 3 + 2] = v.z;
      }
      prog.set3fv("uCols", cols, 6);
      float alpha = std::clamp(rb->fade, 0.f, 1.f) * std::clamp(c.gain, 0.f, 1.f);
      if (alpha <= 0.002f) continue;
      verts.clear();
      Vec2 head0 = rb->copies.empty() ? rb->hand : rb->copies[0].head;
      size_t ncopies = std::max<size_t>(1, rb->copies.size());
      for (size_t k = 0; k < ncopies; ++k) {
        Vec2 head = rb->copies.empty() ? head0 : rb->copies[k].head;
        Mat2 m = rb->copies.empty() ? Mat2{1, 0, 0, 1} : rb->copies[k].m;
        emit(*rb, head0, head, m, alpha, width, mode);
      }
      if (verts.empty()) continue;
      glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(verts.size() * sizeof(float)), verts.data(), GL_STREAM_DRAW);
      glDrawArrays(GL_TRIANGLES, 0, GLsizei(verts.size() / 10));
    }
    glBindVertexArray(0);
    glDisable(GL_BLEND);
    fxCopy(out, canvas.tex, c.look->brightness * 1.05f);
  }

 private:
  static constexpr int kPts = 90;

  void make(Ribbon& rb, const RibbonSettings& s, int mode, Vec2 p, float px, uint32_t seed) {
    float len = (mode == RIBBON_SILK ? mixf(350.f, 2200.f, s.length) : mixf(250.f, 1100.f, s.length)) * px;
    rb.rest = len / float(kPts - 1);
    rb.p.assign(kPts, p);
    for (int i = 0; i < kPts; ++i) rb.p[size_t(i)] = p + Vec2(0.f, -rb.rest * 0.5f * float(i));  // hanging under the hand
    rb.q = rb.p;
    rb.twist.assign(kPts, 0.f);
    rb.hand = rb.target = p;
    rb.handVel = Vec2(0, 0);
    rb.fade = 0;
    rb.released = false;
    rb.seed = seed;
    rb.phase = hash01(seed) * kTau;
    rb.spin = 0;
    rb.order = ++orderCounter;
    rb.mode = mode;
  }

  void step(Ribbon& rb, const RibbonSettings& s, float h, float px, bool holding) {
    bool silk = rb.mode == RIBBON_SILK;
    float g = mixf(0.f, 900.f, std::clamp(s.flow, 0.f, 1.f)) * px * (holding ? 1.f : 0.25f);  // let go: it floats
    float weight = std::clamp(s.brush, 0.f, 1.f);
    float damp = mixf(0.993f, 0.965f, weight);
    float flow = std::clamp(s.wave, 0.f, 1.f);
    float t = clock;
    // the head: on the hand while held, free (with its momentum) once let go
    if (holding) {
      rb.q[0] = rb.p[0];
      rb.p[0] = rb.hand;
    }
    for (int i = holding ? 1 : 0; i < kPts; ++i) {
      Vec2 cur = rb.p[size_t(i)];
      Vec2 vel = (cur - rb.q[size_t(i)]) * damp;
      // a gentle travelling wave so it keeps flowing when the hand is still
      float u = float(i) / (kPts - 1);
      Vec2 waveF(std::sin(t * 1.7f + u * 7.f + rb.phase), std::cos(t * 1.3f + u * 5.f + rb.phase * 1.3f));
      Vec2 acc = Vec2(0.f, -g) + waveF * (flow * 520.f * px * u);
      rb.p[size_t(i)] = cur + vel + acc * (h * h);
      rb.q[size_t(i)] = cur;
    }
    // keep the length: each point at `rest` from the one before (from the head outwards)
    for (int it = 0; it < 4; ++it)
      for (int i = 1; i < kPts; ++i) {
        Vec2 d = rb.p[size_t(i)] - rb.p[size_t(i - 1)];
        float l = length(d);
        if (l < 1e-4f) continue;
        Vec2 corr = d * ((l - rb.rest) / l);
        if (i == 1 && holding) rb.p[size_t(i)] = rb.p[size_t(i)] - corr;
        else {
          rb.p[size_t(i)] = rb.p[size_t(i)] - corr * 0.5f;
          rb.p[size_t(i - 1)] = rb.p[size_t(i - 1)] + corr * 0.5f;
        }
      }
    // bending stiffness: no kinks, the ribbon stays a smooth curve (heavier = stiffer)
    float bend = mixf(0.2f, 0.4f, weight);
    for (int it = 0; it < 3; ++it)
      for (int i = 1; i + 1 < kPts; ++i) {
        Vec2 mid = (rb.p[size_t(i - 1)] + rb.p[size_t(i + 1)]) * 0.5f;
        rb.p[size_t(i)] = rb.p[size_t(i)] + (mid - rb.p[size_t(i)]) * bend;
      }
    // the twist: the band turns around its length. It is born at the hand (turning with the speed of the hand,
    // and with Twist) and travels down the ribbon.
    float twistAmt = std::clamp(s.taper, 0.f, 1.f) * (silk ? 1.f : 0.35f);
    float speed = length(rb.handVel) / (900.f * px);
    // a smooth spiral along the length (Twist = how many turns), turning faster when the hand moves
    rb.spin += h * (0.4f + 2.5f * std::min(2.f, speed)) * (0.3f + twistAmt);
    float turns = twistAmt * (silk ? 1.6f : 0.6f);
    for (int i = 0; i < kPts; ++i) {
      float u = float(i) / (kPts - 1);
      rb.twist[size_t(i)] = rb.spin - u * turns * kTau + std::sin(u * 2.5f + t * 0.6f + rb.phase) * 0.35f * twistAmt;
    }
  }

  // the triangles of one copy (mirror) of a ribbon: a band across each point, turned by its twist
  void emit(const Ribbon& rb, Vec2 head0, Vec2 head, const Mat2& m, float alpha, float width, int mode) {
    const int n = kPts;
    float det = m.a * m.d - m.b * m.c;
    // drawn from a smoothed copy of the chain: small ripples running down it do not show as wobbly edges
    std::vector<Vec2>& P = smoothScratch;
    P = rb.p;
    for (int pass = 0; pass < 6; ++pass) {
      Vec2 prev = P[0];
      for (int i = 1; i + 1 < n; ++i) {
        Vec2 cur = P[size_t(i)];
        P[size_t(i)] = (prev + cur * 2.f + P[size_t(i + 1)]) * 0.25f;
        prev = cur;
      }
    }
    std::vector<float>& row = rowScratch;
    row.clear();
    for (int i = 0; i < n; ++i) {
      Vec2 a = P[size_t(std::max(0, i - 3))], b = P[size_t(std::min(n - 1, i + 3))];
      Vec2 tg = b - a;
      float tl = length(tg);
      tg = tl > 1e-4f ? tg * (1.f / tl) : Vec2(1, 0);
      Vec2 nrm(-tg.y, tg.x);
      float u = float(i) / (n - 1);
      float th = rb.twist[size_t(i)];
      // width: full near the hand, a soft point at the tail (silk), a gentle taper (flag)
      float w = width * (mode == RIBBON_SILK ? std::pow(1.f - u, 0.6f) * std::min(1.f, u * 12.f + 0.35f)
                                             : (1.f - 0.45f * u) * std::min(1.f, u * 10.f + 0.5f));
      // across the band in 3D: in the screen plane along the normal (cos), towards the viewer (sin)
      float cx = std::cos(th), sz = std::sin(th);
      Vec2 across = nrm * (cx * w * 0.5f);
      // surface normal = tangent x across3D
      Vec3 A(nrm.x * cx, nrm.y * cx, sz);
      Vec3 T(tg.x, tg.y, 0.f);
      Vec3 N(T.y * A.z - T.z * A.y, T.z * A.x - T.x * A.z, T.x * A.y - T.y * A.x);
      float al = alpha * (1.f - smoothstepf(0.75f, 1.f, u));
      for (int side = 0; side < 2; ++side) {
        Vec2 pp = P[size_t(i)] + (side ? across : across * -1.f);
        Vec2 d = m * (pp - head0);
        Vec2 n2 = m * Vec2(N.x, N.y);
        Vec2 t2 = m * tg;
        float nz = det < 0 ? -N.z : N.z;
        row.insert(row.end(), {head.x + d.x, head.y + d.y, n2.x, n2.y, nz, t2.x, t2.y, u, float(side), al});
      }
    }
    for (int i = 0; i + 1 < n; ++i) {
      const float* a0 = &row[size_t(i * 2) * 10];
      const float* a1 = a0 + 10;
      const float* b0 = &row[size_t((i + 1) * 2) * 10];
      const float* b1 = b0 + 10;
      for (const float* v : {a0, b0, a1, b0, b1, a1}) verts.insert(verts.end(), v, v + 10);
    }
  }

  static float smoothstepf(float e0, float e1, float x) {
    float t = std::clamp((x - e0) / (e1 - e0), 0.f, 1.f);
    return t * t * (3.f - 2.f * t);
  }

  Program prog;
  GLuint vao = 0, vbo = 0;
  Target canvas;
  std::map<int, Ribbon> ribbons;
  std::vector<float> verts, rowScratch;
  std::vector<Vec2> smoothScratch;
  float clock = 0;
  int orderCounter = 0, retiredKey = -1000;
};

}  // namespace

std::unique_ptr<Effect> makeRibbons() { return std::make_unique<Ribbons>(); }
