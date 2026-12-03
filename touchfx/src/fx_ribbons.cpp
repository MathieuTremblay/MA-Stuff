// Ribbons: real fabric. Each finger holds a piece of cloth simulated in 3D (a grid of points joined by springs,
// pulled by gravity and pushed by the air), seen from the front and lit, so the folds, the twist and the shine
// of the material show.
// FLAG: a wide piece of fabric hanging from a short pole at the finger; it flaps and folds as you move.
// SILK: a long narrow strand (a gymnastics ribbon) held by one end; it trails, curls and twists behind the finger.
// Settings: Stripes (colour bands across the fabric), Length, Width, Wind, Gravity, Glow, Smoothing (the hand
// trails the finger a little), Stiffness (silk .. heavy cloth), Twist (SILK: how it spirals), Shine (matte .. satin).
// A lifted finger lets go: the fabric keeps moving where it is and fades.
#include <algorithm>
#include <cmath>
#include <map>

#include "effects.hpp"

namespace {

const char* kClothVS = R"(
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec3 aNrm;
layout(location = 2) in vec3 aUva;  // along 0..1, across 0..1, alpha
uniform vec2 uRes;
out vec3 vNrm; out vec3 vUva;
void main() {
  gl_Position = vec4(aPos / uRes * 2.0 - 1.0, 0.0, 1.0);
  vNrm = aNrm; vUva = aUva;
}
)";

const char* kClothFS = R"(
in vec3 vNrm; in vec3 vUva;
out vec4 o;
uniform vec3 uCols[6]; uniform int uStripes; uniform float uShine, uSilk;
vec3 stripe(int b) {
  vec3 c = uCols[0];
  for (int i = 1; i < 6; ++i) if (i == b) c = uCols[i];
  return c;
}
void main() {
  float along = vUva.x, across = vUva.y, alpha = vUva.z;
  // colour stripes across the fabric, with soft borders (woven, not printed)
  float x = across * float(uStripes);
  int b = clamp(int(floor(x)), 0, uStripes - 1);
  float f = fract(x);
  float bw = 0.12;
  vec3 c = stripe(b);
  if (f < bw && b > 0) c = mix(stripe(b - 1), c, 0.5 + 0.5 * f / bw);
  if (f > 1.0 - bw && b < uStripes - 1) c = mix(c, stripe(b + 1), 0.5 * (f - (1.0 - bw)) / bw);
  // light: soft key from the upper left, both sides of the fabric lit (the back a little darker)
  vec3 n = normalize(vNrm + vec3(0.0, 0.0, 1e-4));
  bool back = n.z < 0.0;
  if (back) n = -n;
  vec3 L = normalize(vec3(-0.35, 0.55, 0.75));
  float diff = max(dot(n, L), 0.0);
  float fold = n.z;  // facing us = full, turned away (in a fold) = dark
  float light = 0.18 + 0.62 * diff + 0.35 * fold * fold;
  if (back) light *= 0.72;
  // satin sheen: a bright band where the fabric turns towards the light
  vec3 H = normalize(L + vec3(0.0, 0.0, 1.0));
  float spec = pow(max(dot(n, H), 0.0), mix(8.0, 60.0, uShine)) * uShine * 1.4;
  vec3 col = c * light + mix(c, vec3(1.0), 0.6) * spec;
  // the woven texture: very fine threads, only visible up close
  float thread = 0.94 + 0.06 * sin(across * 340.0) * sin(along * 900.0);
  col *= thread;
  // soft selvedge (edges) and, for silk, the tip fading out
  float aaEdge = fwidth(across) * 1.5 + 1e-4;
  float edge = smoothstep(0.0, aaEdge, across) * smoothstep(0.0, aaEdge, 1.0 - across);
  float tip = uSilk > 0.5 ? 1.0 - smoothstep(0.86, 1.0, along) : 1.0;
  float a = alpha * edge * tip;
  o = vec4(col * a, a);
}
)";

struct Cloth {
  int cols = 0, rows = 0;  // cols run along (0 = held), rows across
  std::vector<Vec3> p, q;  // position and previous position (pixels, z towards the viewer)
  Vec3 hand;               // where it is held (trails the finger a little)
  Vec2 handVel;
  float rest = 1, restAcross = 1;
  float spin = 0;          // SILK: the held end turns slowly (the strand spirals)
  float fade = 0;          // 0..1
  bool seen = false, released = false;
  uint32_t seed = 0;
  Vec3 cols3[6];
  struct Copy {
    Vec2 head;
    Mat2 m;
  };
  std::vector<Copy> copies, lastCopies;  // mirror copies: where they are held and their transform
  Vec2 target;  // the finger
  int order = 0;
  int mode = 0;
};

inline Vec3 v3(float x, float y, float z) { return Vec3{x, y, z}; }
inline float dot3(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float len3(Vec3 a) { return std::sqrt(dot3(a, a)); }
inline Vec3 cross3(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline Vec3 norm3(Vec3 a) {
  float l = len3(a);
  return l > 1e-6f ? a * (1.f / l) : v3(0, 0, 1);
}

// smooth 1D noise for the gusts
float gust(float t, uint32_t seed) {
  float i = std::floor(t), f = t - i;
  float a = hash01(uint32_t(int(i)) * 2654435761u + seed), b = hash01(uint32_t(int(i) + 1) * 2654435761u + seed);
  f = f * f * (3.f - 2.f * f);
  return mixf(a, b, f);
}

class Ribbons : public Effect {
 public:
  bool init() override {
    bool ok = prog.build("ribbons", kClothVS, kClothFS);
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    const GLsizei st = 8 * sizeof(float);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, st, (void*)0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, st, (void*)(2 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, st, (void*)(5 * sizeof(float)));
    glBindVertexArray(0);
    return ok;
  }
  void resize(int W, int H) override { canvas.create(W, H, GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, GL_LINEAR); }
  void clear() override {
    cloths.clear();
    canvas.clear();
  }

  void frame(const FxCtx& c, const Target& out) override {
    const RibbonSettings& s = c.look->ribbons;
    float dt = std::min(c.dt, 0.05f);
    clock += dt;
    float px = c.H / 1080.f;
    int mode = std::clamp(s.motion, 0, RIBBON_MOTION_COUNT - 1);
    bool silk = mode == RIBBON_SILK;
    int stripes = std::clamp(s.bands, 1, 6);
    bool drawing = !c.releasing;
    float follow = 1.f - std::exp(-dt * mixf(40.f, 4.f, std::sqrt(std::clamp(s.smooth, 0.f, 1.f))));

    // ---- fingers: one cloth per finger (mirror copies are drawn from it) ----
    for (auto& kv : cloths) {
      kv.second.seen = false;
      kv.second.copies.clear();
    }
    for (const Emitter& e : c.live) {
      int key = e.touch;
      auto found = cloths.find(key);
      if (found != cloths.end() && found->second.released && drawing) {  // touching again: a new piece of cloth
        cloths[--retiredKey] = found->second;
        cloths.erase(found);
      }
      Cloth& cl = cloths[key];
      Vec2 p(e.pos.x * c.W, e.pos.y * c.H);
      if (e.mirror == 0 || cl.cols == 0) {
        if (cl.cols == 0 || cl.mode != mode) make(cl, s, mode, p, px, uint32_t(key) * 7919u + uint32_t(clock * 100.f));
        cl.seen = true;
        cl.target = p;
        static const float kT[3] = {0.f, 0.5f, 1.f};
        for (int b = 0; b < stripes; ++b)
          cl.cols3[b] = c.color(c.colorT(&e, kT[b % 3] * (stripes > 1 ? 1.f : 0.5f), hash01(uint32_t(key) * 31u + uint32_t(b))));
      }
      cl.copies.push_back({p, e.m});
    }
    // copies of a cloth are drawn around their own finger copy: keep the real one first
    for (auto& kv : cloths) {
      Cloth& cl = kv.second;
      if (cl.copies.empty()) cl.copies = cl.lastCopies;
      else cl.lastCopies = cl.copies;
    }

    // ---- simulate ----
    float g = mixf(0.f, 1800.f, std::clamp(s.flow, 0.f, 1.f)) * px;  // gravity (px/s2)
    float wind = mixf(0.f, 1.f, std::clamp(s.wave, 0.f, 1.f));
    float stiff = std::clamp(s.brush, 0.f, 1.f);
    float twist = std::clamp(s.taper, 0.f, 1.f);
    float fadeTime = mixf(0.6f, 3.f, std::clamp(s.length, 0.f, 1.f));
    int sub = 3;
    float h = dt / sub;
    for (auto it = cloths.begin(); it != cloths.end();) {
      Cloth& cl = it->second;
      bool holding = cl.seen && drawing && !cl.released;
      if (!holding) cl.released = true;
      cl.fade = holding ? std::min(1.f, cl.fade + dt * 6.f) : cl.fade - dt / fadeTime;
      if (cl.fade <= 0.f && cl.released) {
        it = cloths.erase(it);
        continue;
      }
      // the hand: trails the finger (lazy), and its speed drives the air
      if (holding) {
        Vec2 old(cl.hand.x, cl.hand.y);
        Vec2 nh = old + (cl.target - old) * follow;
        Vec2 v = (nh - old) * (1.f / std::max(dt, 1e-3f));
        cl.handVel = cl.handVel + (v - cl.handVel) * std::min(1.f, dt * 10.f);
        cl.hand = v3(nh.x, nh.y, 0.f);
      }
      cl.spin += dt * mixf(0.f, 5.f, twist) * (0.4f + std::min(2.f, length(cl.handVel) / (600.f * px)));
      for (int k = 0; k < sub; ++k) step(cl, h, g, wind, stiff, twist, px, silk, holding);
      ++it;
    }

    // ---- draw (oldest first) ----
    std::vector<const Cloth*> order;
    for (auto& kv : cloths) order.push_back(&kv.second);
    std::sort(order.begin(), order.end(), [](const Cloth* a, const Cloth* b) { return a->order < b->order; });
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
    prog.setf("uSilk", silk ? 1.f : 0.f);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    for (const Cloth* cl : order) {
      float cols[18];
      for (int b = 0; b < 6; ++b) {
        Vec3 v = cl->cols3[std::min(b, stripes - 1)];
        cols[b * 3] = v.x;
        cols[b * 3 + 1] = v.y;
        cols[b * 3 + 2] = v.z;
      }
      prog.set3fv("uCols", cols, 6);
      float alpha = std::clamp(cl->fade, 0.f, 1.f) * std::clamp(c.gain, 0.f, 1.f);
      if (alpha <= 0.002f) continue;
      verts.clear();
      Vec2 head0 = cl->copies.empty() ? Vec2(cl->hand.x, cl->hand.y) : cl->copies[0].head;
      size_t ncopies = std::max<size_t>(1, cl->copies.size());
      for (size_t k = 0; k < ncopies; ++k) {
        Vec2 head = cl->copies.empty() ? head0 : cl->copies[k].head;
        Mat2 m = cl->copies.empty() ? Mat2{1, 0, 0, 1} : cl->copies[k].m;
        emit(*cl, head0, head, m, alpha);
      }
      if (verts.empty()) continue;
      glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(verts.size() * sizeof(float)), verts.data(), GL_STREAM_DRAW);
      glDrawArrays(GL_TRIANGLES, 0, GLsizei(verts.size() / 8));
    }
    glBindVertexArray(0);
    glDisable(GL_BLEND);
    fxCopy(out, canvas.tex, c.look->brightness * 1.05f);
  }

 private:
  // a new piece of cloth held at p
  void make(Cloth& cl, const RibbonSettings& s, int mode, Vec2 p, float px, uint32_t seed) {
    bool silk = mode == RIBBON_SILK;
    float len = mixf(silk ? 250.f : 160.f, silk ? 1500.f : 700.f, std::clamp(s.length, 0.f, 1.f)) * px;
    float wid = mixf(silk ? 26.f : 80.f, silk ? 170.f : 480.f, std::clamp(s.width, 0.f, 1.f)) * px;
    cl.cols = silk ? 56 : 26;
    cl.rows = silk ? 3 : 12;
    cl.rest = len / float(cl.cols - 1);
    cl.restAcross = wid / float(cl.rows - 1);
    cl.p.assign(size_t(cl.cols * cl.rows), v3(p.x, p.y, 0));
    // laid out hanging down from the hand, so it starts already "fabric"
    for (int i = 0; i < cl.cols; ++i)
      for (int j = 0; j < cl.rows; ++j) {
        float across = (float(j) - float(cl.rows - 1) * 0.5f) * cl.restAcross;
        Vec3 pos = silk ? v3(p.x - float(i) * cl.rest * 0.7f, p.y - float(i) * cl.rest * 0.7f, across)
                        : v3(p.x - float(i) * cl.rest, p.y - across, 0.f);
        cl.p[size_t(i * cl.rows + j)] = pos;
      }
    cl.q = cl.p;
    cl.hand = v3(p.x, p.y, 0);
    cl.handVel = Vec2(0, 0);
    cl.target = p;
    cl.fade = 0;
    cl.released = false;
    cl.seed = seed;
    cl.spin = hash01(seed) * kTau;
    cl.order = ++orderCounter;
    cl.mode = mode;
  }

  // one simulation step: forces (gravity, air on each triangle), then the springs, then the held edge
  void step(Cloth& cl, float h, float g, float wind, float stiff, float twist, float px, bool silk, bool holding) {
    int C = cl.cols, R = cl.rows;
    auto at = [&](int i, int j) -> Vec3& { return cl.p[size_t(i * R + j)]; };
    // the moving air: the wind blows gently against the motion, with gusts (flags flap, silk floats)
    float t = clock;
    Vec3 air = v3(-cl.handVel.x * 0.15f, -cl.handVel.y * 0.15f, 0.f);
    air = air + v3((gust(t * 0.7f, cl.seed) - 0.5f) * 500.f, (gust(t * 0.5f, cl.seed + 9u) - 0.35f) * 300.f,
                   (gust(t * 1.3f, cl.seed + 17u) - 0.5f) * 600.f) * (wind * px);
    std::vector<Vec3>& acc = scratch;
    acc.assign(cl.p.size(), v3(0, -g, 0));
    // aerodynamic drag on each triangle: pushes along its normal by how much air hits it (this makes the flapping)
    float kAir = mixf(0.4f, 2.6f, wind) * (silk ? 1.4f : 1.f);
    for (int i = 0; i + 1 < C; ++i)
      for (int j = 0; j + 1 < R; ++j) {
        int idx[2][3] = {{i * R + j, (i + 1) * R + j, i * R + j + 1}, {(i + 1) * R + j, (i + 1) * R + j + 1, i * R + j + 1}};
        for (auto& tri : idx) {
          Vec3 a = cl.p[size_t(tri[0])], b = cl.p[size_t(tri[1])], d = cl.p[size_t(tri[2])];
          Vec3 va = (a - cl.q[size_t(tri[0])]) + (b - cl.q[size_t(tri[1])]) + (d - cl.q[size_t(tri[2])]);
          va = va * (1.f / (3.f * std::max(h, 1e-4f)));
          Vec3 n = cross3(b - a, d - a);
          float area = len3(n);
          if (area < 1e-6f) continue;
          n = n * (1.f / area);
          Vec3 rel = air - va;
          float f = dot3(n, rel) * kAir * 0.5f;
          Vec3 F = n * (f * std::min(1.f, area / (cl.rest * cl.restAcross + 1e-3f)) * 0.33f);
          for (int k = 0; k < 3; ++k) acc[size_t(tri[k])] = acc[size_t(tri[k])] + F;
        }
      }
    // integrate (verlet with a little damping: heavier cloth = more damping)
    float damp = mixf(0.995f, 0.975f, stiff);
    for (size_t k = 0; k < cl.p.size(); ++k) {
      Vec3 cur = cl.p[k];
      Vec3 vel = (cur - cl.q[k]) * damp;
      cl.p[k] = cur + vel + acc[k] * (h * h);
      cl.q[k] = cur;
    }
    // springs: along, across, diagonals (shear) and every second point (bending: stiffness)
    int iters = silk ? 10 : 8;
    float bendK = mixf(0.02f, 0.5f, stiff);
    auto link = [&](Vec3& a, Vec3& b, float rest, float k) {
      Vec3 d = b - a;
      float l = len3(d);
      if (l < 1e-5f) return;
      Vec3 corr = d * ((l - rest) / l * 0.5f * k);
      a = a + corr;
      b = b - corr;
    };
    float diag = std::sqrt(cl.rest * cl.rest + cl.restAcross * cl.restAcross);
    for (int it = 0; it < iters; ++it) {
      for (int i = 0; i < C; ++i)
        for (int j = 0; j < R; ++j) {
          if (i + 1 < C) link(at(i, j), at(i + 1, j), cl.rest, 1.f);
          if (j + 1 < R) link(at(i, j), at(i, j + 1), cl.restAcross, 1.f);
          if (i + 1 < C && j + 1 < R) {
            link(at(i, j), at(i + 1, j + 1), diag, 0.6f);
            link(at(i + 1, j), at(i, j + 1), diag, 0.6f);
          }
          if (i + 2 < C) link(at(i, j), at(i + 2, j), cl.rest * 2.f, bendK);
          if (j + 2 < R) link(at(i, j), at(i, j + 2), cl.restAcross * 2.f, bendK);
        }
      // the held edge
      if (holding || !silk) pin(cl, twist, silk, holding);
    }
  }

  // the held column follows the hand: FLAG = an upright pole, SILK = a short stick that turns (twist)
  void pin(Cloth& cl, float twist, bool silk, bool holding) {
    int R = cl.rows;
    if (!holding && silk) return;  // let go: a silk ribbon flies free
    float span = cl.restAcross * float(R - 1);
    Vec3 dir;
    if (silk) {
      // the stick turns around the direction of travel: the strand spirals
      float a = cl.spin;
      Vec2 mv = length(cl.handVel) > 1.f ? cl.handVel * (1.f / length(cl.handVel)) : Vec2(1, 0);
      Vec2 perp(-mv.y, mv.x);
      dir = v3(perp.x * std::cos(a), perp.y * std::cos(a), std::sin(a));
      (void)twist;
    } else {
      dir = v3(0, 1, 0);  // the pole stands up
    }
    for (int j = 0; j < R; ++j) {
      float o = (float(j) / float(R - 1) - 0.5f) * span;
      Vec3 p = cl.hand + dir * o;
      cl.p[size_t(j)] = p;
    }
  }

  // the triangles of one copy (mirror) of a cloth
  void emit(const Cloth& cl, Vec2 head0, Vec2 head, const Mat2& m, float alpha) {
    int C = cl.cols, R = cl.rows;
    auto P = [&](int i, int j) { return cl.p[size_t(i * R + j)]; };
    auto nrm = [&](int i, int j) {
      Vec3 du = P(std::min(i + 1, C - 1), j) - P(std::max(i - 1, 0), j);
      Vec3 dv = P(i, std::min(j + 1, R - 1)) - P(i, std::max(j - 1, 0));
      return norm3(cross3(du, dv));
    };
    float det = m.a * m.d - m.b * m.c;
    auto put = [&](int i, int j) {
      Vec3 p = P(i, j);
      Vec2 d = m * Vec2(p.x - head0.x, p.y - head0.y);
      Vec3 n = nrm(i, j);
      Vec2 n2 = m * Vec2(n.x, n.y);
      float nz = det < 0 ? -n.z : n.z;
      verts.insert(verts.end(), {head.x + d.x, head.y + d.y, n2.x, n2.y, nz, float(i) / float(C - 1),
                                 float(j) / float(R - 1), alpha});
    };
    for (int i = 0; i + 1 < C; ++i)
      for (int j = 0; j + 1 < R; ++j) {
        put(i, j);
        put(i + 1, j);
        put(i, j + 1);
        put(i + 1, j);
        put(i + 1, j + 1);
        put(i, j + 1);
      }
  }

  Program prog;
  GLuint vao = 0, vbo = 0;
  Target canvas;
  std::map<int, Cloth> cloths;
  std::vector<Vec3> scratch;
  std::vector<float> verts;
  float clock = 0;
  int orderCounter = 0, retiredKey = -1000;
};

}  // namespace

std::unique_ptr<Effect> makeRibbons() { return std::make_unique<Ribbons>(); }
