#pragma once
#include <array>
#include <string>
#include <vector>

using Color3 = std::array<float, 3>;

// Values are stored in settings files: only ever append.
enum EffectId {
  FX_FLUID, FX_PARTICLES, FX_KALEIDO, FX_LASERS, FX_STROBE, FX_SPARKLES,
  FX_RIPPLES, FX_RIBBONS, FX_GEOMETRY, FX_TUNNEL, FX_VIDEO /* Lightning before 0.8 */, FX_PLEXUS, FX_FIREWORKS, FX_STARFIELD,
  FX_SPECTRUM, FX_GRID,
  FX_COUNT
};
constexpr int kDmxEffects = 6;  // effects reachable from the DMX effect channel (profile unchanged for now)
enum MirrorMode { MIRROR_OFF, MIRROR_LR, MIRROR_UD, MIRROR_QUAD, MIRROR_RADIAL6, MIRROR_RADIAL8, MIRROR_COUNT };
enum ReleaseMode { RELEASE_FADE, RELEASE_SNAP, RELEASE_HOLD };
// COLOR_VIDEO: picks up the video's colour where the fingers are (the effect carries it);
// COLOR_VIDEO_MASK: every pixel takes the colour of the video under it.
enum ColorMode {
  COLOR_GRADIENT, COLOR_SPEED, COLOR_POSITION, COLOR_BEAT, COLOR_RANDOM, COLOR_VIDEO, COLOR_VIDEO_MASK, COLOR_COUNT
};
enum LaserMode { LASER_FAN, LASER_AIM, LASER_WEB, LASER_SCAN, LASER_TUNNEL, LASER_WAVE, LASER_COUNT };
enum LaserChase { CHASE_OFF, CHASE_STEP, CHASE_ALTERNATE, CHASE_RANDOM, CHASE_COUNT };
enum SwingMode { SWING_TOGETHER, SWING_MIRROR, SWING_WAVE, SWING_RANDOM, SWING_COUNT };
enum StrobeShape {
  STROBE_FULL, STROBE_SPOT, STROBE_HBAR, STROBE_VBAR, STROBE_SPARKLE,
  STROBE_SHOCKWAVE, STROBE_WIPE, STROBE_BLINDER, STROBE_BLOCKS, STROBE_COUNT
};
enum ShapeType { SHAPE_TRI, SHAPE_SQUARE, SHAPE_PENT, SHAPE_HEX, SHAPE_CIRCLE, SHAPE_STAR, SHAPE_MIX, SHAPE_COUNT };
enum RibbonMotion { RIBBON_FLAG, RIBBON_SILK, RIBBON_MOTION_COUNT };  // the kind of fabric
enum SpectrumMode { SPEC_CIRCLE, SPEC_BARS, SPEC_WAVE, SPEC_WATERFALL, SPEC_SCOPE, SPEC_RINGS, SPEC_BURST, SPEC_COUNT };
enum GridMode { GRID_TRAIL, GRID_RINGS, GRID_SPARKLE, GRID_SCROLL, GRID_EQ, GRID_PLASMA, GRID_RAIN, GRID_CHECKER,
                GRID_RADAR, GRID_VIDEO, GRID_VU, GRID_SPECTRO, GRID_COUNT };
enum ParticleStrobe { PSTROBE_OFF, PSTROBE_SYNC, PSTROBE_SPARKLE, PSTROBE_COUNT };
enum VideoMode { VID_REVEAL, VID_LIQUID, VID_RIPPLE, VID_KALEIDO, VID_PIXEL, VID_WARP, VID_CLEAN, VID_COUNT };
enum VideoFit { VFIT_FILL, VFIT_FIT, VFIT_STRETCH, VFIT_COUNT };
enum VideoSource { VIDSRC_INPUT, VIDSRC_MEDIA, VIDSRC_COUNT };  // VIDEO effect: the video input or the media player
enum BlendMode { BLEND_ADD, BLEND_BEHIND, BLEND_REVEAL, BLEND_COUNT };

// Flashes per beat for the strobe "rate" buttons.
constexpr int kNumDivisions = 6;
extern const float kDivisions[kNumDivisions];
extern const char* const kDivisionLabels[kNumDivisions];
// Effect speed multipliers.
constexpr int kNumSpeedMults = 5;
extern const float kSpeedMults[kNumSpeedMults];
extern const char* const kSpeedMultLabels[kNumSpeedMults];

struct Palette {
  std::string name;
  Color3 low{}, mid{}, high{};
};

// All sliders are 0..1 unless noted. "Centered" sliders use 0.5 as zero.
// FLUID looks: CLASSIC (coloured dye) and heat looks, coloured by the palette (low, mid, high) by how dense
enum FluidLook { FLOOK_CLASSIC, FLOOK_INK, FLOOK_SMOKE, FLOOK_FLAME, FLOOK_NEBULA, FLOOK_GALAXY, FLOOK_AURORA,
                 FLOOK_LAVA, FLOOK_MARBLE, FLOOK_VORTEX, FLOOK_JET, FLOOK_PULSE,
                 FLOOK_SILK, FLOOK_CYCLONE, FLOOK_STIR, FLOOK_COMET, FLOOK_PLASMA, FLOOK_WATERCOLOUR, FLOOK_CHROME,
                 FLOOK_RINGS, FLOOK_FIREBALL, FLOOK_COUNT };
struct FluidSettings {
  float size = 0.4f, force = 0.5f, swirl = 0.4f, trail = 0.6f, intensity = 0.5f;
  int look = FLOOK_CLASSIC;
};
enum ParticleLook { PLOOK_CLASSIC, PLOOK_SPARKLE, PLOOK_STARDUST, PLOOK_BURST, PLOOK_SPARKLER, PLOOK_FOUNTAIN,
                    PLOOK_RAIN, PLOOK_SNOW, PLOOK_EMBERS, PLOOK_FIREFLIES, PLOOK_MAGNET, PLOOK_WARP, PLOOK_SWARM,
                    PLOOK_COMET, PLOOK_DUST, PLOOK_METEOR, PLOOK_DANDELION, PLOOK_BLACKHOLE, PLOOK_SUPERNOVA,
                    PLOOK_BUBBLES, PLOOK_CONFETTI, PLOOK_GLITTER, PLOOK_GALAXY, PLOOK_LIGHTNING, PLOOK_COUNT };
struct ParticleSettings {
  int look = PLOOK_CLASSIC;
  float amount = 0.6f, size = 0.5f, life = 0.5f, speed = 0.4f, spread = 0.6f;
  float gravity = 0.5f;  // centered
  float trail = 0.3f;
  int strobe = PSTROBE_OFF, strobeRate = 3;
};
struct KaleidoSettings {
  int segments = 8;
  float rotation = 0.6f, zoom = 0.6f;  // centered
  float warp = 0.4f, brush = 0.4f, trail = 0.6f;
};
struct LaserSettings {
  int mode = LASER_FAN, beams = 8;
  float rotation = 0.6f;  // centered
  float spread = 0.45f;   // fan angle / wave height / tunnel size
  float swing = 0.3f;     // back-and-forth sweep on the beat
  float width = 0.25f, glow = 0.5f, length = 1.0f, trail = 0.15f;
  int chase = CHASE_OFF;
  int swingMode = 0;      // SwingMode
  float scatter = 0.f;    // random offset of each beam's angle
};
struct SparkleSettings {
  float amount = 0.5f, size = 0.5f, spread = 0.35f, twinkle = 0.5f, life = 0.5f, drift = 0.25f, rays = 0.6f,
        trail = 0.1f;
};
struct RippleSettings {
  float size = 0.4f, strength = 0.55f, decay = 0.5f, shine = 0.6f;
  bool beatDrops = true;
};
struct RibbonSettings {
  // (0.9.7: fabric. The names are kept from the painted ribbons so shows still load.)
  int bands = 1;   // colour stripes along the ribbon, 1..6
  int motion = 0;  // RibbonMotion: FLAG (wide, from a pole) or SILK (a long strand)
  float length = 0.5f, width = 0.5f;
  float wave = 0.45f;   // wind
  float flow = 0.45f;   // gravity
  float glow = 0.f;
  float smooth = 0.3f;  // the hand trails the finger a little
  float brush = 0.4f;   // stiffness: silk .. heavy cloth
  float taper = 0.4f;   // twist (SILK: how it spirals)
  float paint = 0.6f;   // shine: matte .. satin
};
struct GeometrySettings {
  int shape = SHAPE_MIX, rate = 3;
  float size = 0.5f, spin = 0.65f /*centered*/, width = 0.3f, life = 0.5f, glow = 0.5f;
};
struct TunnelSettings {
  int sides = 0;  // 0 = round, 3..8 = polygon
  bool merge = false;  // one tunnel for all fingers instead of one per finger
  float speed = 0.5f, density = 0.5f, twist = 0.5f /*centered*/, width = 0.35f, depth = 0.5f;
};
// VIDEO effect: the video input, played with the fingers.
struct VideoSettings {
  int mode = VID_REVEAL;
  int fit = VFIT_FILL;
  int segments = 6;       // KALEIDO
  float size = 0.5f;      // brush / cell / lens size
  float strength = 0.5f;  // how strongly the fingers act
  float trail = 0.6f;     // how long the touched areas stay (REVEAL, LIQUID, RIPPLE)
  float level = 0.8f;     // video brightness
  float glow = 0.3f;      // edge glow in the effect's colours
  bool alwaysOn = false;  // the picture stays up without fingers (and does not fade on release)
  float base = 0.3f;      // REVEAL + ALWAYS ON: level of the unrevealed video
  int source = VIDSRC_INPUT;
};
struct PlexusSettings {
  float amount = 0.5f, range = 0.5f, size = 0.4f, drift = 0.4f, spread = 0.5f, trail = 0.1f;
};
struct FireworkSettings {
  int rate = 2;
  bool rockets = true;
  float size = 0.5f, amount = 0.5f, gravity = 0.5f, trail = 0.5f, sparkle = 0.5f;
};
struct StarfieldSettings {
  float amount = 0.3f, speed = 0.4f, streak = 0.35f, size = 0.3f, twinkle = 0.3f, brightness = 0.5f;
};
struct SpectrumSettings {
  int mode = SPEC_CIRCLE, bars = 48;
  bool symmetric = true;
  float size = 0.5f, gain = 0.5f, width = 0.4f, glow = 0.5f;
};
struct GridSettings {
  int mode = GRID_TRAIL;
  float tile = 0.4f, gap = 0.3f, decay = 0.5f, round = 0.3f, radius = 0.4f;
  float bulb = 0.f;  // incandescent bulbs: warm colour when dim, slow to heat / cool, round glowing bulb
};

// Global look applied after every effect.
struct PostSettings {
  float bloom = 0.55f, bloomSize = 0.6f;
  float saturation = 0.62f;  // 0.5 = unchanged
};
struct StrobeSettings {
  int shape = STROBE_FULL, rate = 3;
  bool freeHz = false;
  float hz = 8.0f;  // 1..25
  float duty = 0.3f, size = 0.4f;
  bool colorCycle = true;
  bool audioHits = false;  // flash on detected audio hits instead of the rate
};

// The settings of every effect (used by the background layer, which has its own copy).
#define TOUCHFX_FX_PARAMS(X) \
  X(fluid) X(particles) X(kaleido) X(lasers) X(strobe) X(sparkles) X(ripples) X(ribbons) X(geometry) X(tunnel) \
  X(video) X(plexus) X(fireworks) X(starfield) X(spectrum) X(grid)
struct FxParams {
  FluidSettings fluid;
  ParticleSettings particles;
  KaleidoSettings kaleido;
  LaserSettings lasers;
  StrobeSettings strobe;
  SparkleSettings sparkles;
  RippleSettings ripples;
  RibbonSettings ribbons;
  GeometrySettings geometry;
  TunnelSettings tunnel;
  VideoSettings video;
  PlexusSettings plexus;
  FireworkSettings fireworks;
  StarfieldSettings starfield;
  SpectrumSettings spectrum;
  GridSettings grid;
};

// Background layer: a second effect behind the one played with the fingers. It moves by itself (and with
// the music); it never fades on release.
// What moves the background layer
enum BgSource { BGSRC_AUTO, BGSRC_TOUCH, BGSRC_BOTH, BGSRC_COUNT };

struct BgLayer {
  bool on = false;
  int effect = FX_STARFIELD;
  float level = 0.6f;
  bool followTouch = false;  // old files (0.9.1 and before); source replaces it
  int source = BGSRC_AUTO;   // BgSource; followTouch is kept in step (on for TOUCH / BOTH)
  int blend = BLEND_ADD;
  int mirror = MIRROR_OFF;
  bool ownColors = false;    // own palette / colour mode instead of the front layer's
  int palette = 0;
  int colorMode = COLOR_GRADIENT;
  int speedMult = 2;
  float motion = 0.4f;       // how fast its automatic points move
  FxParams fx;
};

// Everything a scene stores.
// Output effects: a chain of slots applied to the final picture (every output and the preview).
enum OutFxType { OFX_PIXELATE, OFX_RGBSPLIT, OFX_MIRROR, OFX_BLUR, OFX_COLOR, OFX_TRAILS, OFX_WAVE, OFX_SCANLINES,
                 OFX_POSTERIZE, OFX_EDGE, OFX_COUNT };
struct OutFxSlot {
  bool on = false;
  int type = OFX_PIXELATE;
  int mode = 0;        // the effect's own choice (pixel shape, mirror kind, colour mode, wave kind)
  float amount = 0.5f;
  float a = 0.5f, b = 0.5f;  // the effect's two settings
  bool beat = false;   // the amount pulses on the beat
};
constexpr int kOutFxSlots = 4;
struct OutputFxSettings {
  std::vector<OutFxSlot> slots = std::vector<OutFxSlot>(kOutFxSlots);
};

// The media layers (0.9.8): 4 layers, layer 1 on top. Each plays its own clip.
enum MediaBlend { MBLEND_NORMAL, MBLEND_ADD, MBLEND_SCREEN, MBLEND_MULTIPLY, MBLEND_COUNT };
constexpr int kMediaLayers = 4;
struct MediaLayerState {
  std::string clip;  // "" = nothing, "@live" = the video input
  float opacity = 1.f;
  int blend = MBLEND_NORMAL;
  bool bypass = false;  // hidden (keeps playing)
};

// VIDEO / VIDEO MASK colour modes: where the colours come from (0.9.8.2)
enum ColorSource { CSRC_AUTO, CSRC_INPUT, CSRC_MEDIA, CSRC_COUNT };

struct Look {
  int effect = FX_FLUID;
  FluidSettings fluid;
  ParticleSettings particles;
  KaleidoSettings kaleido;
  LaserSettings lasers;
  StrobeSettings strobe;
  SparkleSettings sparkles;
  RippleSettings ripples;
  RibbonSettings ribbons;
  GeometrySettings geometry;
  TunnelSettings tunnel;
  VideoSettings video;
  PlexusSettings plexus;
  FireworkSettings fireworks;
  StarfieldSettings starfield;
  SpectrumSettings spectrum;
  GridSettings grid;
  PostSettings post;
  int mirror = MIRROR_LR;
  int release = RELEASE_FADE;    // v0.5 and older (migrated into releaseFx / fadeFx)
  float fadeTime = 1.5f;
  std::vector<int> releaseFx = std::vector<int>(FX_COUNT, RELEASE_FADE);  // per effect: fade / snap
  std::vector<float> fadeFx = std::vector<float>(FX_COUNT, 1.5f);         // per effect: fade time (s)
  bool useCustom = false;        // quick colours from the LIVE tab override the palette
  Palette custom;
  int colorMode = COLOR_GRADIENT;
  int palette = 0;
  float brightness = 1.0f;
  float bpm = 120.0f;
  int speedMult = 2;
  BgLayer bg;
  std::string mediaClip;  // before 0.9.8 (one layer): moved into mediaLayers[0] when loaded
  std::vector<MediaLayerState> mediaLayers = std::vector<MediaLayerState>(kMediaLayers);
  OutputFxSettings outFx;
  int colorSource = CSRC_AUTO;  // AUTO = the media while a clip plays (shown or not), else the video input
  bool playsClip(const std::string& id) const {
    for (const MediaLayerState& m : mediaLayers)
      if (!id.empty() && m.clip == id) return true;
    return false;
  }
  bool anyClip() const {
    for (const MediaLayerState& m : mediaLayers)
      if (!m.clip.empty()) return true;
    return false;
  }
  void stopClip(const std::string& id) {  // a deleted clip: off every layer
    for (MediaLayerState& m : mediaLayers)
      if (m.clip == id) m.clip.clear();
  }
};

// Copies the effect settings between a look and a background layer.
void paramsToLook(const FxParams& p, Look& l);
void lookToParams(const Look& l, FxParams& p);

struct Scene {
  bool used = false;
  bool flash = false;  // FLASH: on only while its button is held, then everything goes back as it was
  std::string name;  // shown on the scene button ("" = effect name)
  Look look;
};

enum CueFollow { FOLLOW_NONE, FOLLOW_SECONDS, FOLLOW_BARS, FOLLOW_COUNT };
struct Cue {
  float number = 0;     // cue number shown and used to sort (1, 2, 2.5...), like a console cue list
  std::string name;
  Look look;            // the full look (BPM is never recalled)
  float fade = 1.0f;    // seconds
  int follow = FOLLOW_NONE;
  float followValue = 4.f;  // seconds or bars
};
enum CueEnd { END_STOP, END_LOOP, END_NEXT_SONG, END_COUNT };  // GO on the last cue
struct CueList {  // one per song
  std::string name = "Song";
  int endAction = END_STOP;
  std::vector<Cue> cues;
};

struct OutputSettings {
  int width = 1920, height = 1080, fps = 60;
  bool ndiEnabled = true;
  std::string ndiName = "TouchFX";
  std::string ndiAdapter;       // network card for NDI ("" = automatic, all cards)
  std::string ndiAdapterLabel;  // its name / IP, shown if it is missing
  bool spout = false;          // Spout output (Windows, same PC)
  std::string spoutName = "TouchFX";
  bool alpha = false;          // send an alpha channel (transparent background)
  bool premultiplied = false;  // premultiplied instead of straight alpha
};

enum FitMode { FIT_FIT, FIT_FILL, FIT_STRETCH, FIT_COUNT };
struct ExternalSettings {
  bool enabled = false;
  int display = 1;
  int fit = FIT_FIT;
  bool windowed = false;  // a movable window instead of fullscreen (handy with one screen)
  // geometry for this screen / projector (NDI and Spout stay clean)
  float scale = 1.f, scaleX = 1.f, scaleY = 1.f;
  float posX = 0.f, posY = 0.f;  // -1..1 from the centre
  // keystone: where the picture's corners go on the screen (0..1, y up): bottom left, bottom right, top right, top left
  std::vector<float> corners = {0.f, 0.f, 1.f, 0.f, 1.f, 1.f, 0.f, 1.f};
  float maskL = 0.f, maskR = 0.f, maskT = 0.f, maskB = 0.f;  // dark edges (fraction of the picture)
  float maskSoft = 0.5f;                                    // 0 = hard cut .. 1 = a soft fade over the whole edge
  bool guides = false;                                      // alignment grid on the screen (while adjusting)
};
// Test pattern: which outputs show it (it is switched on in the MEDIA window's OUTPUT page; never saved on)
struct TestPatternSettings {
  bool external = true, ndi = false, spout = false;
};

struct AudioSettings {
  bool enabled = false;
  std::string device;        // "" = default input, "@loopback" = system audio, "@test" = test beat
  float sensitivity = 0.6f;
  bool autoBpm = true;       // follow the detected tempo
  bool autoPlay = true;      // virtual fingers driven by the music (no touch needed)
  int points = 2;            // number of virtual fingers 1..4
  float motion = 0.5f;       // how fast they move
  float reactivity = 0.7f;   // how strongly the audio drives the effects
  // Frequency range the hits, pulse and motion listen to
  int range = 1;             // AudioRange; RANGE_CUSTOM uses rangeLo / rangeHi
  float rangeLo = 40.f, rangeHi = 250.f;  // Hz
};
enum AudioRange { RANGE_KICK, RANGE_BASS, RANGE_LOWMID, RANGE_VOCALS, RANGE_HATS, RANGE_FULL, RANGE_CUSTOM, RANGE_COUNT };
extern const char* const kAudioRangeNames[RANGE_COUNT];
void audioRange(const AudioSettings& as, float& lo, float& hi);

struct DmxSettings {
  int protocol = 1;          // 0 off, 1 sACN, 2 Art-Net
  int sacnUniverse = 100;    // 1..63999
  int artnetUniverse = 99;   // Art-Net port-address 0..32767 (counts from 0: MA universe 100 = Art-Net 99)
  int address = 1;           // 1..512
  int mode = 1;              // 0 Basic, 1 Advanced
  bool lock = false;         // DMX always wins over the panel
  // TouchFX Media: the media server's own fixture (same universe, its own address)
  bool mediaOn = false;
  int mediaAddress = 101;    // 1..512
};

enum VideoSourceType { VSRC_OFF, VSRC_NDI, VSRC_CAPTURE, VSRC_SPOUT, VSRC_DECKLINK, VSRC_AJA, VSRC_TEST, VSRC_COUNT };
struct VideoInSettings {  // belongs to the PC
  int type = VSRC_OFF;
  std::string source;      // NDI source name / device name ("" = first one found)
};

struct LayoutSettings {
  bool panelLeft = false;
  float panelWidth = 1.0f;  // multiplier
  bool sceneStrip = true;   // scenes bar under the canvas (otherwise in the LIVE tab)
  bool effectStrip = true;  // effect buttons under the canvas (otherwise in the LIVE tab)
  // the MEDIA window (its own window, so TouchFX stays usable): where it was last
  int mediaX = -1, mediaY = -1, mediaW = 1280, mediaH = 800;
  bool mediaFull = false;
  int mediaDisplay = -1;  // MEDIA window: the screen it goes fullscreen on (-1 = wherever it is)
  // its sections (dragged to resize): files width, settings width, monitors height, places / groups lists
  float mFilesW = 0.27f, mSetW = 0.24f, mMonH = 0.4f, mNavW = 0.34f, mTreeW = 0.22f;
  int mFilesView = 0, mClipsView = 0;  // 0 large icons, 1 details
};

constexpr int kNumPalettes = 10;
constexpr int kNumScenes = 12;
constexpr int kMaxOutW = 1920, kMaxOutH = 1080;
constexpr int kMaxTouches = 10;
constexpr int kMaxAutoPoints = 10;  // audio auto-play points

// ---- media server ----
enum ClipPlay { PLAY_LOOP, PLAY_ONCE_HOLD, PLAY_ONCE_BLACK, PLAY_BOUNCE, PLAY_COUNT };
enum MediaTrans { MTRANS_CUT, MTRANS_XFADE, MTRANS_BLACK, MTRANS_COUNT };
enum ClipStatus { CLIP_READY, CLIP_CONVERTING, CLIP_FAILED };
constexpr int kNumClipLabels = 9;  // colour tags: none, red, orange, yellow, green, cyan, blue, purple, pink
constexpr int kBeatChoices[7] = {1, 2, 4, 8, 16, 32, 64};
constexpr const char* kMediaLive = "@live";  // the clip slot that plays the video input

// Settings stored with each clip (they follow the clip wherever it is played).
struct ClipSettings {
  int play = PLAY_LOOP;
  float in = 0.f, out = 1.f;  // trim, 0..1 of the clip
  float speed = 1.f;          // 0..4 (x normal speed)
  bool reverse = false;
  bool beatSync = false;      // the loop lasts `beats` beats at the current BPM (lands on the beat)
  int beats = 16;
  float scale = 1.f, scaleX = 1.f, scaleY = 1.f;
  float posX = 0.f, posY = 0.f;  // -1..1 (fraction of the output, from the centre)
  float rotation = 0.f;          // degrees
  bool flipH = false, flipV = false;
  float cropL = 0.f, cropR = 0.f, cropT = 0.f, cropB = 0.f;
  float gamma = 1.f, hue = 0.f /*degrees*/, saturation = 1.f, blur = 0.f;
  int transition = -1;           // -1 = the media layer's transition, else MediaTrans
  float transTime = 1.f;
};
struct MediaClip {
  std::string id;      // its files in the project's media folder: <id>.mov and <id>.ppm (thumbnail)
  std::string name;
  std::string source;  // the original file (to convert again if the import was interrupted)
  int label = 0;
  int width = 0, height = 0, frames = 0;
  float fps = 0.f;
  bool alpha = false, still = false;
  int status = CLIP_CONVERTING;
  std::string error;
  ClipSettings set;
};
struct MediaGroup {
  std::string name;
  std::vector<MediaClip> clips;
};
struct MediaLibrary {
  std::vector<MediaGroup> groups;
  int transition = MTRANS_XFADE;  // when the playing clip changes
  float transTime = 1.0f;
  int activeGroup = 0;
  ClipSettings liveSet;  // the LIVE slot (video input) has settings too
};
MediaClip* findClip(MediaLibrary& m, const std::string& id);
const MediaClip* findClip(const MediaLibrary& m, const std::string& id);

struct AppState {
  Look look;
  MediaLibrary media;  // the project's clips (the files are in the project folder)
  std::array<Palette, kNumPalettes> palettes;
  std::array<Scene, kNumScenes> scenes;
  std::vector<CueList> cueLists;  // songs, each with its own cues
  int activeList = 0;
  OutputSettings output;
  ExternalSettings external;
  TestPatternSettings pattern;
  LayoutSettings layout;
  AudioSettings audio;
  VideoInSettings videoIn;
  DmxSettings dmx;
  std::string dmxAdapter;       // network card DMX listens on ("" = all) - belongs to the PC, not the show
  std::string dmxAdapterLabel;
  float effectFade = 0.5f;  // seconds to fade out the old effect when switching (0 = cut)
  int maxTouches = 4;  // 1..10
  bool blockGestures = true;  // turn off Windows 3/4-finger gestures while running
  int gestureRestore = -1;    // original Windows value to put back (-1 = nothing to restore)
  bool showTouches = true;
  int settingsTab = 0;
  bool showMode = false;  // locks settings and editing during a show
  std::string lastShow;   // name of the last opened show (highlighted in the launcher)
  float uiScale = 1.0f;  // multiplier on top of the monitor DPI scale
  bool fullscreen = false;
  int tab = 0;
};

Palette defaultPalette(int i);
AppState defaultState();
void sanitize(AppState& s);
// The show file holds the creative data; settings.json holds what belongs to this PC.
std::string serializeShow(const AppState& s);
std::string serializeMachine(const AppState& s);
bool loadShow(const std::string& path, AppState& s);     // replaces the show part of s
bool loadMachine(const std::string& path, AppState& s);  // replaces the PC part of s
bool fileHasShowData(const std::string& path);           // settings.json from before show files
bool loadState(const std::string& path, AppState& s);    // everything (old settings.json)
bool saveStateText(const std::string& path, const std::string& text);

// Look helpers for the cue engine
std::string lookToText(const Look& l);
bool lookFromText(const std::string& text, Look& l);
std::string lookBlendText(const std::string& from, const std::string& to, float t);  // floats glide, rest = 'to'
std::string lookFingerprint(const Look& l);  // look without BPM, for comparisons
