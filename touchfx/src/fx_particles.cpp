// Particles: glowing dots sprayed from the fingers, with optional trails and beat strobing.
#include <algorithm>
#include <cmath>

#include "effects.hpp"

namespace {

constexpr int kMaxParticles = 40000;

struct Particle {
  Vec2 pos, vel;   // aspect space (x: 0..aspect, y: 0..1)
  float life, maxLife, size, rnd, phase;
  const Emitter* src;  // only valid on spawn frame
  float speedT, posT;  // stored for the speed / position colour modes
  int touch = 0;       // the finger it belongs to (MAGNET / SWARM)
  float vidT;          // VIDEO colour mode: the colour picked up where it was born
};

class Particles : public Effect {
 public:
  bool init() override { return true; }

  void resize(int W, int H) override {
    trail.create(W, H, GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, GL_LINEAR);
    aspect = float(W) / H;
  }

  void clear() override {
    ps.clear();
    trail.clear();
    alphaScale = 1;
  }

  void frame(const FxCtx& c, const Target& out) override {
    const ParticleSettings& s = c.look->particles;
    float dt = std::min(c.dt, 0.05f);
    float sdt = dt * c.speed;
    float px = c.H / 1080.f;  // sizes are designed at 1080p

    if (c.touching) alphaScale = 1;
    else alphaScale *= c.fadeMul;

    look = std::clamp(s.look, 0, PLOOK_COUNT - 1);
    bool beatHit = std::floor(c.beat) != std::floor(lastBeat);
    lastBeat = c.beat;
    // ---- spawn ----
    static const float kRateMul[PLOOK_COUNT] = {1.f, 0.5f, 0.6f, 0.15f, 1.2f, 1.f, 0.8f, 0.35f, 0.35f, 0.08f, 0.6f, 0.9f, 0.25f, 1.3f};
    float rate = mixf(30.f, 2500.f, s.amount * s.amount) * c.drive * kRateMul[look];
    int perEmitter = int(c.live.size());
    if (perEmitter > 0) {
      rate /= std::sqrt(float(perEmitter));  // keep the total sensible with many mirrors
      for (size_t i = 0; i < c.live.size(); ++i) {
        const Emitter& e = c.live[i];
        spawnAcc[i % kMaxSplats] += rate * sdt;
        int n = int(spawnAcc[i % kMaxSplats]);
        spawnAcc[i % kMaxSplats] -= n;
        // BURST: a big explosion on every beat
        if (look == PLOOK_BURST && beatHit && !c.releasing) n += int(mixf(60.f, 700.f, s.amount) / std::sqrt(float(perEmitter)));
        for (int k = 0; k < n && int(ps.size()) < kMaxParticles; ++k) spawn(c, s, e, px);
      }
    }

    // ---- update ----
    float gravity = (s.gravity - 0.5f) * 2.f * 0.8f;
    float drag = std::exp(-0.9f * sdt);
    // where the fingers are (MAGNET / SWARM / WARP pull and push around them)
    fingers.clear();
    for (const Emitter& e : c.shapeEmitters()) fingers.push_back(Vec2(e.pos.x * aspect, e.pos.y));
    float t = c.time;
    for (Particle& p : ps) {
      switch (look) {
        case PLOOK_RAIN: p.vel.y -= 2.2f * sdt; break;
        case PLOOK_SNOW:
          p.vel = p.vel * std::exp(-2.f * sdt);
          p.vel.y -= 0.05f * sdt;
          p.pos.x += std::sin(t * 1.3f + p.phase * 20.f) * 0.03f * sdt;
          break;
        case PLOOK_EMBERS:
          p.vel = p.vel * std::exp(-1.2f * sdt);
          p.vel.y += 0.25f * sdt;
          p.pos.x += std::sin(t * 3.f + p.phase * 30.f) * 0.04f * sdt;
          break;
        case PLOOK_FIREFLIES: {
          float a = (std::sin(t * 0.7f + p.phase * 50.f) + std::sin(t * 1.9f + p.rnd * 30.f)) * 3.f;
          p.vel = p.vel * std::exp(-1.5f * sdt) + Vec2(std::cos(a), std::sin(a)) * (0.12f * sdt);
          break;
        }
        case PLOOK_MAGNET:
        case PLOOK_SWARM: {
          if (fingers.empty()) { p.vel *= drag; break; }
          Vec2 f = fingers[size_t(p.touch) % fingers.size()];
          Vec2 d = f - p.pos;
          float l = std::max(0.02f, length(d));
          Vec2 n = d * (1.f / l);
          if (look == PLOOK_MAGNET) {  // pulled in, and swirling around (orbits)
            p.vel += (n * 0.9f + Vec2(-n.y, n.x) * 1.4f) * (sdt / std::max(0.15f, l));
            p.vel *= std::exp(-1.1f * sdt);
          } else {  // a swarm: chases its finger, each with its own wander
            float a = t * 2.f + p.phase * 40.f;
            p.vel += (n * 2.2f + Vec2(std::cos(a), std::sin(a)) * 1.6f) * sdt;
            p.vel *= std::exp(-1.8f * sdt);
          }
          break;
        }
        case PLOOK_WARP: p.vel = p.vel * (1.f + 1.6f * sdt); break;  // speeding up as they fly out
        case PLOOK_SPARKLER:
        case PLOOK_FOUNTAIN:
          p.vel *= std::exp(-0.5f * sdt);
          p.vel.y -= (look == PLOOK_FOUNTAIN ? 1.2f : 0.6f) * sdt;
          break;
        default:
          p.vel *= drag;
          p.vel.y -= gravity * sdt;
      }
      p.pos += p.vel * sdt;
      p.life -= sdt;
    }
    ps.erase(std::remove_if(ps.begin(), ps.end(),
                            [&](const Particle& p) {
                              return p.life <= 0 || p.pos.y < -0.2f || p.pos.y > 1.2f || p.pos.x < -0.2f ||
                                     p.pos.x > aspect + 0.2f;
                            }),
             ps.end());

    // ---- draw ----
    static const float kTrailMin[PLOOK_COUNT] = {0, 0, 0.3f, 0.2f, 0.45f, 0.3f, 0.6f, 0, 0.2f, 0.3f, 0.35f, 0.65f, 0.3f, 0.75f};
    float tr = std::max(s.trail, kTrailMin[look]);
    float decay = std::exp(-dt * mixf(60.f, 1.2f, tr));
    fxFade(trail, decay * c.fadeMul);

    double strobeBeat = c.beat * kDivisions[s.strobeRate];
    bool syncOn = fractf(float(strobeBeat)) < 0.5f;
    verts.clear();
    verts.reserve(ps.size());
    for (const Particle& p : ps) {
      float age = 1.f - p.life / p.maxLife;
      float a = std::min(1.f, p.life / (p.maxLife * 0.3f)) * std::min(1.f, age * 12.f + 0.2f);
      float sz = p.size * (0.6f + 0.4f * (1.f - age));
      if (look == PLOOK_SPARKLE || look == PLOOK_STARDUST) {  // twinkle: flashes brighter and bigger now and then
        float tw = 0.5f + 0.5f * std::sin(c.time * (6.f + p.rnd * 14.f) + p.phase * 40.f);
        tw = tw * tw * tw * tw;
        a *= 0.25f + 1.2f * tw;
        sz *= 0.7f + 1.1f * tw;
      } else if (look == PLOOK_FIREFLIES) {
        float pl = 0.5f + 0.5f * std::sin(c.time * (1.5f + p.rnd * 2.f) + p.phase * 20.f);
        a *= 0.15f + 0.85f * pl * pl;
        sz *= 1.4f;
      } else if (look == PLOOK_EMBERS) {
        a *= 0.6f + 0.4f * std::sin(c.time * 9.f + p.phase * 50.f);
      } else if (look == PLOOK_SNOW) {
        sz *= 0.8f;
      }
      if (s.strobe == PSTROBE_SYNC && !syncOn) continue;
      if (s.strobe == PSTROBE_SPARKLE && fractf(float(strobeBeat) + p.phase) > 0.35f) continue;
      float t;
      switch (c.look->colorMode) {
        case COLOR_GRADIENT: t = age; break;
        case COLOR_SPEED: t = p.speedT; break;
        case COLOR_POSITION: t = p.posT; break;
        case COLOR_RANDOM: t = p.rnd; break;
        case COLOR_VIDEO: t = p.vidT; break;
        default: t = c.colorT(nullptr, age, p.rnd);
      }
      Vec3 col = c.color(t) * 2.6f;
      float sx = p.pos.x / aspect * c.W, sy = p.pos.y * c.H;
      verts.push_back({sx, sy, col.x, col.y, col.z, a * alphaScale, sz});
    }
    fxDrawPoints(trail, verts);
    fxCopy(out, trail.tex, c.look->brightness);
  }

 private:
  void spawn(const FxCtx& c, const ParticleSettings& s, const Emitter& e, float px) {
    Particle p;
    float ang = rng.range(0, kTau);
    float jitter = rng.range(0.f, 0.012f);
    p.pos = Vec2(e.pos.x * aspect, e.pos.y) + Vec2(std::cos(ang), std::sin(ang)) * jitter;
    float spd = mixf(0.03f, 0.8f, s.speed) * rng.range(0.25f, 1.f);
    Vec2 dir(std::cos(ang), std::sin(ang));
    p.vel = e.vel * (0.45f * (1.f - 0.6f * s.spread)) + dir * (spd * (0.15f + s.spread));
    p.maxLife = p.life = mixf(0.25f, 5.f, s.life * s.life) * rng.range(0.5f, 1.f);
    p.size = mixf(3.f, 44.f, s.size * s.size) * px * rng.range(0.5f, 1.2f);
    p.touch = e.touch * 8 + e.mirror;
    Vec2 ev(e.vel.x, e.vel.y);
    float sp = mixf(0.03f, 0.8f, s.speed);
    switch (look) {
      case PLOOK_SPARKLE:  // glitter around the finger, nearly still
        p.pos += Vec2(std::cos(ang), std::sin(ang)) * rng.range(0.f, 0.06f + 0.1f * s.spread);
        p.vel = dir * (sp * 0.1f);
        p.size *= 0.6f;
        break;
      case PLOOK_STARDUST:  // left along the path
        p.vel = dir * (sp * 0.05f) + ev * 0.05f;
        p.maxLife = p.life = p.life * 1.6f;
        p.size *= 0.55f;
        break;
      case PLOOK_BURST:
        p.vel = dir * (sp * rng.range(0.6f, 1.6f) * 1.4f);
        p.size *= 0.7f;
        break;
      case PLOOK_SPARKLER:
        p.vel = dir * (sp * rng.range(0.8f, 2.2f) * 1.3f) + ev * 0.3f;
        p.maxLife = p.life = p.life * 0.35f;
        p.size *= 0.35f;
        break;
      case PLOOK_FOUNTAIN:
        p.vel = Vec2(rng.range(-0.25f, 0.25f) * (0.3f + s.spread), rng.range(0.9f, 1.3f)) * (0.4f + sp * 1.6f) + ev * 0.3f;
        p.size *= 0.6f;
        break;
      case PLOOK_RAIN:
        p.pos += Vec2(rng.range(-0.1f, 0.1f) * (0.3f + s.spread), rng.range(0.f, 0.05f));
        p.vel = Vec2(ev.x * 0.1f, -rng.range(0.3f, 0.6f));
        p.size *= 0.45f;
        break;
      case PLOOK_SNOW:
        p.pos += Vec2(rng.range(-0.12f, 0.12f) * (0.3f + s.spread), rng.range(-0.03f, 0.03f));
        p.vel = Vec2(rng.range(-0.03f, 0.03f), -rng.range(0.02f, 0.07f)) + ev * 0.05f;
        p.maxLife = p.life = p.life * 2.f;
        p.size *= 0.6f;
        break;
      case PLOOK_EMBERS:
        p.vel = Vec2(rng.range(-0.08f, 0.08f), rng.range(0.05f, 0.2f)) + ev * 0.15f;
        p.maxLife = p.life = p.life * 1.5f;
        p.size *= 0.55f;
        break;
      case PLOOK_FIREFLIES:
        p.pos += Vec2(std::cos(ang), std::sin(ang)) * rng.range(0.f, 0.15f);
        p.vel = dir * 0.05f;
        p.maxLife = p.life = p.life * 3.f;
        p.size *= 0.8f;
        break;
      case PLOOK_MAGNET: {  // dust from anywhere on screen
        p.pos = Vec2(rng.range(0.f, aspect), rng.range(0.f, 1.f));
        p.vel = Vec2(0, 0);
        p.maxLife = p.life = p.life * 2.f;
        p.size *= 0.5f;
        break;
      }
      case PLOOK_WARP:
        p.vel = dir * (sp * rng.range(0.3f, 1.f) * 0.8f);
        p.size *= 0.4f;
        break;
      case PLOOK_SWARM:
        p.pos += Vec2(std::cos(ang), std::sin(ang)) * rng.range(0.f, 0.1f);
        p.vel = dir * (sp * 0.4f);
        p.maxLife = p.life = p.life * 3.f;
        p.size *= 0.5f;
        break;
      case PLOOK_COMET:  // thrown back from the finger's motion, a burning tail
        p.vel = ev * -0.15f + dir * (sp * 0.15f * (0.2f + s.spread));
        p.size *= 0.9f;
        break;
      default: break;
    }
    p.rnd = rng.next();
    p.phase = rng.next();
    p.speedT = saturate(e.speed / 1.5f);
    p.posT = saturate(e.pos.x);
    p.vidT = c.look->colorMode == COLOR_VIDEO ? c.colorT(&e, 0.f, p.rnd) : 0.f;
    p.src = nullptr;
    (void)c;
    ps.push_back(p);
  }

  std::vector<Particle> ps;
  std::vector<PointVertex> verts;
  Target trail;
  Rng rng;
  float spawnAcc[kMaxSplats] = {};
  float aspect = 1;
  float alphaScale = 1;
  int look = 0;
  double lastBeat = 0;
  std::vector<Vec2> fingers;
};

}  // namespace

std::unique_ptr<Effect> makeParticles() { return std::make_unique<Particles>(); }
