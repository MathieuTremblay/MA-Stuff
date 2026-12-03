#pragma once
// Output effects: the LIVE tab's OUTPUT FX chain (pixelate, RGB split, mirror, blur, colour, trails, wave,
// scanlines, posterize, edges), applied in place to the final picture before it goes anywhere.
#include "glutil.hpp"
#include "state.hpp"

extern const char* kOutFxNames[OFX_COUNT];
// the effect's own choice (OutFxSlot::mode) and its two settings (a, b); nullptr = not used
struct OutFxInfo {
  const char* modes[4];
  int modeCount;
  const char* amount;
  const char* a;
  const char* b;
};
const OutFxInfo& outFxInfo(int type);

class OutputFx {
 public:
  bool init();
  // beatPhase: 0..1 within the beat (for the beat pulse)
  void apply(const Target& out, const OutputFxSettings& s, float time, float beatPhase);
  bool active(const OutputFxSettings& s) const;

 private:
  Program prog_;
  Target tmp_, hist_;
};
