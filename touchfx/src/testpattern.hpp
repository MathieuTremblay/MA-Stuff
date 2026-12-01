#pragma once
// A test pattern drawn at any output size (like the ones in media servers): grid, circles, colour bars, a grey
// ramp, a moving bar to spot dropped frames, and the size / name of the output written on it.
#include <map>
#include <string>

#include "glutil.hpp"

class TestPattern {
 public:
  bool init();
  void render(int w, int h, double time, const std::string& line1, const std::string& line2);
  const Target& target() const { return target_; }

 private:
  Program prog_;
  Target target_;
  GLuint font_ = 0;
  std::map<unsigned char, int> index_;
};
