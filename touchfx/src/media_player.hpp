#pragma once
// The media player: 4 layers (Look::mediaLayers, layer 1 on top), each playing its clip with the clip's own
// settings and changing clip with a transition (CUT / CROSSFADE / FADE THROUGH BLACK). The layers are mixed
// (opacity, blend) into one picture (output size, premultiplied RGBA): the MEDIA source of the VIDEO effect -
// on the BACK layer that is the media layer.
// Each clip being played has a decoder thread reading HAP frames; the GPU decompresses them.
#include <map>
#include <memory>
#include <string>

#include "glutil.hpp"
#include "state.hpp"

class MediaImporter;

// DMX on the media layer (TouchFX Media fixture): settings that override the playing clip's own while set.
// Nothing saved with a clip changes (a live override).
struct ClipOverride {
  int play = -1;           // -1 = the clip's own
  float speed = -1;        // < 0 = own
  int reverse = -1;        // -1 own, 0 forward, 1 reverse
  int beats = -1;          // -1 own, 0 beat sync off, else the number of beats
  float in = -1, out = -1;
  int transition = -1;
  float transTime = -1;
  float scale = -1, scaleX = -1, scaleY = -1;
  float posX = -99, posY = -99, rotation = -999;
  float gamma = -1, hue = -999, saturation = -1, blur = -1;
  bool any() const;
  void apply(ClipSettings& s) const;
};

struct MediaEnv {
  const MediaLibrary* lib = nullptr;
  const MediaImporter* imp = nullptr;
  double beat = 0;
  float bpm = 120;
  GLuint liveTex = 0;  // the video input (for the LIVE slot)
  int liveW = 0, liveH = 0;
  float liveLevel = 0;
  const ClipOverride* ov = nullptr;  // DMX overrides per layer (live, not saved): kMediaLayers of them, or null
  const float* layerGain = nullptr;  // DMX dimmer per layer (kMediaLayers), or null
  float gain = 1;                    // the whole media picture's level (DMX master dimmer)
};

class MediaPlayer {
 public:
  MediaPlayer();
  ~MediaPlayer();
  bool init();
  void resize(int W, int H);
  // Every frame on the GL thread. Follows the look's layers. render = somebody shows the picture.
  void update(const MediaEnv& env, const std::vector<MediaLayerState>& layers, float dt, bool render);
  GLuint output() const { return out_.tex; }
  int width() const { return out_.w; }
  int height() const { return out_.h; }
  // MEDIA window: a clip shown in the preview monitor (with its settings), not on the output
  void updatePreview(const MediaEnv& env, const std::string& clip, float dt, int w, int h);
  GLuint preview() const { return prev_.tex; }
  void releasePreview();  // the MEDIA window closed: stop the preview clip
  void restart(int layer);  // the layer's clip starts again from its In point
  void snapNext();        // the next clip changes cut (FLASH scenes)
  void resumeNext();      // the next clips carry on where they were (FLASH released: back as it was)
  const std::string& liveClip(int layer) const;
  float livePosition(int layer) const;  // 0..1 within the clip, for the MEDIA window
  float previewPosition() const;
  std::string status(int layer) const;  // e.g. a clip that cannot be read
  GLuint layerTexture(int layer) const;  // the layer alone (MEDIA window thumbnails), 0 = nothing

  struct Deck;

 private:
  struct Layer;
  void renderDeck(const MediaEnv& env, const ClipOverride* ov, Deck& d, const Target& dst, float weight);
  void startDeck(const MediaEnv& env, const ClipOverride* ov, std::unique_ptr<Deck>& d, const std::string& id, bool resume);
  void updateLayer(const MediaEnv& env, int i, const std::string& clip, float dt, bool render);
  Program prog_, blur_, copy_;
  Target out_, tmpA_, tmpB_, prev_;
  std::unique_ptr<Deck> pre_;
  std::unique_ptr<Layer> layers_[kMediaLayers];
  bool snap_ = false, resume_ = false;
  struct Saved {
    double pos;
    int dir;
    double when;
  };
  std::map<std::string, Saved> saved_;  // where clips were when they left (FLASH return)
  double clock_ = 0;
  int W_ = 0, H_ = 0;
};
