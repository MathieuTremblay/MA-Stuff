#include "testpattern.hpp"

#include <algorithm>
#include <cstring>
#include <map>
#include <vector>

namespace {

// 5 x 7 pixel font: each glyph is 7 rows of 5 characters ('#' = on)
const std::map<char, const char*>& glyphs() {
  static const std::map<char, const char*> g = {
      {' ', "....." "....." "....." "....." "....." "....." "....."},
      {'0', ".###." "#...#" "#..##" "#.#.#" "##..#" "#...#" ".###."},
      {'1', "..#.." ".##.." "..#.." "..#.." "..#.." "..#.." ".###."},
      {'2', ".###." "#...#" "....#" "...#." "..#.." ".#..." "#####"},
      {'3', "#####" "...#." "..#.." "...#." "....#" "#...#" ".###."},
      {'4', "...#." "..##." ".#.#." "#..#." "#####" "...#." "...#."},
      {'5', "#####" "#...." "####." "....#" "....#" "#...#" ".###."},
      {'6', "..##." ".#..." "#...." "####." "#...#" "#...#" ".###."},
      {'7', "#####" "....#" "...#." "..#.." ".#..." ".#..." ".#..."},
      {'8', ".###." "#...#" "#...#" ".###." "#...#" "#...#" ".###."},
      {'9', ".###." "#...#" "#...#" ".####" "....#" "...#." ".##.."},
      {'A', ".###." "#...#" "#...#" "#####" "#...#" "#...#" "#...#"},
      {'B', "####." "#...#" "#...#" "####." "#...#" "#...#" "####."},
      {'C', ".###." "#...#" "#...." "#...." "#...." "#...#" ".###."},
      {'D', "###.." "#..#." "#...#" "#...#" "#...#" "#..#." "###.."},
      {'E', "#####" "#...." "#...." "####." "#...." "#...." "#####"},
      {'F', "#####" "#...." "#...." "####." "#...." "#...." "#...."},
      {'G', ".###." "#...#" "#...." "#.###" "#...#" "#...#" ".####"},
      {'H', "#...#" "#...#" "#...#" "#####" "#...#" "#...#" "#...#"},
      {'I', ".###." "..#.." "..#.." "..#.." "..#.." "..#.." ".###."},
      {'J', "..###" "...#." "...#." "...#." "...#." "#..#." ".##.."},
      {'K', "#...#" "#..#." "#.#.." "##..." "#.#.." "#..#." "#...#"},
      {'L', "#...." "#...." "#...." "#...." "#...." "#...." "#####"},
      {'M', "#...#" "##.##" "#.#.#" "#.#.#" "#...#" "#...#" "#...#"},
      {'N', "#...#" "#...#" "##..#" "#.#.#" "#..##" "#...#" "#...#"},
      {'O', ".###." "#...#" "#...#" "#...#" "#...#" "#...#" ".###."},
      {'P', "####." "#...#" "#...#" "####." "#...." "#...." "#...."},
      {'Q', ".###." "#...#" "#...#" "#...#" "#.#.#" "#..#." ".##.#"},
      {'R', "####." "#...#" "#...#" "####." "#.#.." "#..#." "#...#"},
      {'S', ".####" "#...." "#...." ".###." "....#" "....#" "####."},
      {'T', "#####" "..#.." "..#.." "..#.." "..#.." "..#.." "..#.."},
      {'U', "#...#" "#...#" "#...#" "#...#" "#...#" "#...#" ".###."},
      {'V', "#...#" "#...#" "#...#" "#...#" "#...#" ".#.#." "..#.."},
      {'W', "#...#" "#...#" "#...#" "#.#.#" "#.#.#" "#.#.#" ".#.#."},
      {'X', "#...#" "#...#" ".#.#." "..#.." ".#.#." "#...#" "#...#"},
      {'Y', "#...#" "#...#" ".#.#." "..#.." "..#.." "..#.." "..#.."},
      {'Z', "#####" "....#" "...#." "..#.." ".#..." "#...." "#####"},
      {'x', "....." "....." "#...#" ".#.#." "..#.." ".#.#." "#...#"},
      {':', "....." "..#.." "..#.." "....." "..#.." "..#.." "....."},
      {'.', "....." "....." "....." "....." "....." ".##.." ".##.."},
      {'-', "....." "....." "....." "#####" "....." "....." "....."},
      {'/', "....#" "....#" "...#." "..#.." ".#..." "#...." "#...."},
      {'%', "##..#" "##..#" "...#." "..#.." ".#..." "#..##" "#..##"},
      {'(', "...#." "..#.." ".#..." ".#..." ".#..." "..#.." "...#."},
      {')', ".#..." "..#.." "...#." "...#." "...#." "..#.." ".#..."},
  };
  return g;
}

const char* kPatternFS = R"(
in vec2 vUv; out vec4 o;
uniform vec2 uRes; uniform float uTime; uniform int uFrame;
uniform sampler2D uFont; uniform int uText[64]; uniform int uLen1, uLen2;
// one line of text centred at c (pixels), glyph height gh pixels
float text(vec2 p, vec2 c, float gh, int start, int len) {
  float cw = gh * 6.0 / 7.0;  // 5 + 1 spacing
  float w = cw * float(len);
  vec2 q = p - vec2(c.x - w * 0.5, c.y - gh * 0.5);
  if (q.x < 0.0 || q.y < 0.0 || q.x >= w || q.y >= gh) return 0.0;
  int i = int(q.x / cw);
  float gx = mod(q.x, cw) / cw * 6.0, gy = q.y / gh * 7.0;
  if (gx >= 5.0) return 0.0;
  int ch = uText[start + i];
  return texelFetch(uFont, ivec2(ch * 5 + int(gx), int(gy)), 0).r;
}
void main() {
  vec2 p = vUv * uRes;
  float H = uRes.y, W = uRes.x;
  float cell = H / 9.0;
  vec3 col = vec3(0.09);
  // checker of the cells, faint
  vec2 ci = floor((p - uRes * 0.5) / cell + 0.5);
  if (mod(ci.x + ci.y, 2.0) > 0.5) col = vec3(0.13);
  // grid lines on the cells, a thicker centre cross and a 2-pixel white border
  vec2 g = abs(fract((p - uRes * 0.5) / cell + 0.5) - 0.5) * cell;
  if (min(g.x, g.y) < 1.0) col = vec3(0.55);
  if (abs(p.x - W * 0.5) < 1.5 || abs(p.y - H * 0.5) < 1.5) col = vec3(0.9);
  if (p.x < 2.0 || p.y < 2.0 || p.x > W - 2.0 || p.y > H - 2.0) col = vec3(1.0);
  // circles: one touching top and bottom, one in each corner
  float r = length(p - uRes * 0.5);
  if (abs(r - H * 0.5 + 1.0) < 1.5) col = vec3(1.0);
  vec2 corners[4] = vec2[4](vec2(cell, cell), vec2(W - cell, cell), vec2(cell, H - cell), vec2(W - cell, H - cell));
  for (int k = 0; k < 4; ++k)
    if (abs(length(p - corners[k]) - cell * 0.9) < 1.5) col = vec3(1.0);
  // colour bars (75 %) across the middle-low band, a grey ramp under them
  float barY0 = H * 0.5 - cell * 2.0, barY1 = H * 0.5 - cell * 1.0;
  float x0 = W * 0.5 - cell * 4.0, x1 = W * 0.5 + cell * 4.0;
  if (p.y > barY0 && p.y < barY1 && p.x > x0 && p.x < x1) {
    int b = int((p.x - x0) / (x1 - x0) * 7.0);
    vec3 bars[7] = vec3[7](vec3(0.75), vec3(0.75, 0.75, 0.0), vec3(0.0, 0.75, 0.75), vec3(0.0, 0.75, 0.0),
                           vec3(0.75, 0.0, 0.75), vec3(0.75, 0.0, 0.0), vec3(0.0, 0.0, 0.75));
    col = bars[clamp(b, 0, 6)];
  }
  if (p.y > barY0 - cell * 0.5 && p.y <= barY0 && p.x > x0 && p.x < x1) col = vec3((p.x - x0) / (x1 - x0));
  // primaries / white swatches above the centre
  float sy0 = H * 0.5 + cell * 1.0, sy1 = H * 0.5 + cell * 1.6;
  if (p.y > sy0 && p.y < sy1 && p.x > x0 && p.x < x1) {
    int b = int((p.x - x0) / (x1 - x0) * 4.0);
    vec3 sw[4] = vec3[4](vec3(1.0, 0.0, 0.0), vec3(0.0, 1.0, 0.0), vec3(0.0, 0.0, 1.0), vec3(1.0));
    col = sw[clamp(b, 0, 3)];
  }
  // moving bar (one sweep every 2 seconds): any stutter on the screen shows dropped frames
  float my0 = cell * 0.35, my1 = cell * 0.75;
  if (p.y > my0 && p.y < my1) {
    float mx = fract(uTime * 0.5) * W;
    if (abs(p.x - mx) < cell * 0.12) col = vec3(1.0, 0.45, 0.0);
  }
  // frame counter blocks (binary, 8 bits) next to the bar
  // text: line 1 = size and frame rate, line 2 = the output's name
  float t1 = text(p, vec2(W * 0.5, H * 0.5 + cell * 2.6), cell * 0.55, 0, uLen1);
  float t2 = text(p, vec2(W * 0.5, H * 0.5 + cell * 3.35), cell * 0.32, 32, uLen2);
  if (t1 > 0.5 || t2 > 0.5) col = vec3(1.0);
  o = vec4(col, 1.0);
}
)";

}  // namespace

bool TestPattern::init() {
  const auto& g = glyphs();
  // the font: one row of glyphs, 5 x 7 each, in the order of the map (index = position)
  int n = int(g.size());
  std::vector<unsigned char> px(size_t(n) * 5 * 7, 0);
  int idx = 0;
  for (const auto& kv : g) {
    index_[(unsigned char)kv.first] = idx;
    for (int y = 0; y < 7; ++y)
      for (int x = 0; x < 5; ++x)
        if (kv.second[y * 5 + x] == '#') px[size_t(y) * n * 5 + size_t(idx) * 5 + x] = 255;
    ++idx;
  }
  glGenTextures(1, &font_);
  glBindTexture(GL_TEXTURE_2D, font_);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  // rows: 0 = the glyph's top row; the shader reads row 6 - y
  std::vector<unsigned char> flipped(px.size());
  for (int y = 0; y < 7; ++y) std::memcpy(&flipped[size_t(6 - y) * n * 5], &px[size_t(y) * n * 5], size_t(n) * 5);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, n * 5, 7, 0, GL_RED, GL_UNSIGNED_BYTE, flipped.data());
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  return prog_.build("testpattern", kFullscreenVS, kPatternFS);
}

void TestPattern::render(int w, int h, double time, const std::string& line1, const std::string& line2) {
  if (target_.w != w || target_.h != h) target_.create(w, h, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_LINEAR);
  target_.bind();
  glDisable(GL_BLEND);
  prog_.use();
  prog_.set2f("uRes", float(w), float(h));
  prog_.setf("uTime", float(time));
  bindTex(0, font_);
  prog_.seti("uFont", 0);
  int codes[64] = {0};
  auto put = [&](const std::string& s, int start) {
    int n = 0;
    for (char ch : s) {
      if (n >= 32) break;
      auto it = index_.find((unsigned char)(ch >= 'a' && ch <= 'z' && ch != 'x' ? ch - 32 : ch));
      codes[start + n++] = it != index_.end() ? it->second : index_[(unsigned char)' '];
    }
    return n;
  };
  int l1 = put(line1, 0), l2 = put(line2, 32);
  glUniform1iv(prog_.loc("uText"), 64, codes);
  prog_.seti("uLen1", l1);
  prog_.seti("uLen2", l2);
  drawFullscreen();
}
