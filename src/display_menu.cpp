// Display preferences that the launcher can hand over to the game.
#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <strings.h>
#include <unistd.h>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif
#if TARGET_OS_OSX
#include "runtime/hle/user32_window.h"
#include "runtime/hle/input_state.h"
#include "runtime/hle/xinput.h"
#endif

#include "hook_util.h"
#include "option.h"
#include "seasonal_events.h"
#include "runtime/hle/kernel32_state.h"
#include "runtime/log.h"

namespace recomp::gen {

void GtaivWinterSurfaceFrame();  // winter_surface_effects.cpp
void GtaivWinterPedestrianFrame();  // winter_pedestrian_reactions.cpp

gaddr GtaivUpdateText(uint32_t hash);  // update_folder.cpp
void GtaivResetExtendedSniper();
void GtaivClearTurnIndicators();  // vehicles_misc.cpp
void GtaivSetPauseOnFocusLoss(bool pause);  // community_fixes.cpp

namespace {
namespace fs = std::filesystem;

bool LogTimecycle() {
  const char* log = std::getenv("GTAIV_LOAD_LOG");
  return log && *log && *log != '0';
}

struct DisplaySpec {
  uint32_t id;
  const char* key;
  const char* label;
  const char* filename;
  const char* owner_env;
  std::span<const char* const> choices;
  bool reload_timecycle = true;
  const char* menu_name = "Display menu";
};

constexpr std::array kCutsceneAudioModes{"off", "alternative", "on"};
constexpr std::array kCutsceneAudioLabels{"MO_OFF", "Alternative", "MO_ON"};
constexpr std::array kToggleChoices{"off", "on"};
constexpr std::array kExtraNightShadowChoices{"MO_DEF", "MO_OFF", "Lamps", "Lamps + Beams", "Lamps+Beams+Car"};
constexpr std::array kFilterChoices{"Default", "Off", "GTA IV", "TLAD", "TBoGT"};
constexpr std::array kFilterLabels{"MO_DEF", "MO_OFF", "GTA IV", "TLAD", "TBoGT"};
constexpr std::array kFrameChoices{"Off", "Custom", "30", "40", "50", "60", "75", "100",
                                   "120", "144", "165", "200", "240"};
constexpr std::array kFrameRates{0, 0, 30, 40, 50, 60, 75, 100, 120, 144, 165, 200, 240};
constexpr std::array kFovChoices{"+0", "+5", "+10", "+15", "+20", "+25", "+30", "+35", "+40", "+45"};
constexpr float kFovStep = 5.0f;
static_assert(kFrameChoices.size() == kFrameRates.size());
constexpr DisplaySpec kBloom{0xA5, "PREF_BLOOM", "Bloom", "bloom",
                             "GTAIV_BLOOM_OWNER", kToggleChoices};
constexpr DisplaySpec kFilter{0xA6, "PREF_TIMECYC", "Screen Filter", "screen-filter",
                              "GTAIV_FF_SCREEN_FILTER_OWNER", kFilterChoices};
constexpr DisplaySpec kTaxi{0xA7, "PREF_STOPTAXI", "Stop Taxi", "instant-stop-taxi",
                            "GTAIV_FF_INSTANT_TAXI_STOP_OWNER", kToggleChoices, false, "Controls menu"};
constexpr DisplaySpec kWardrobe{0xA8, "PREF_NOWARDROBEFADING", "No Outfit Fade", "no-wardrobe-fade",
                               "GTAIV_FF_NO_WARDROBE_FADE_OWNER", kToggleChoices, false, "Controls menu"};
constexpr DisplaySpec kFrameLimit{0xA9, "PREF_FPS_LIMIT_PRESET", "FPS Limiter", "frame-limit",
                                  "GTAIV_FPS_LIMIT_OWNER", kFrameChoices, false, "Graphics menu"};
constexpr DisplaySpec kCarCamera{0xAA, "PREF_CENTEREDCAMERA", "Center Car Cam", "centered-car-camera",
                                 "GTAIV_CENTERED_CAR_CAMERA_OWNER", kToggleChoices, false, "Controls menu"};
constexpr DisplaySpec kFootCamera{0xAB, "PREF_CENTEREDCAMERAFOOT", "Center Foot Cam", "centered-foot-camera",
                                  "GTAIV_CENTERED_FOOT_CAMERA_OWNER", kToggleChoices, false, "Controls menu"};
constexpr DisplaySpec kFieldOfView{0xAC, "PREF_CUSTOMFOV", "Field of View", "field-of-view",
                                   "GTAIV_FOV_OWNER", kFovChoices, false};
constexpr DisplaySpec kAlwaysRun{0xAD, "PREF_ALWAYSRUN", "Always Run", "always-run",
                                 "GTAIV_ALWAYS_RUN_OWNER", kToggleChoices, false, "Controls menu"};
constexpr DisplaySpec kAutoClimbLadders{0xAE, "PREF_AUTOCLIMBLADDERS", "Auto Ladders", "auto-climb-ladders",
                                       "GTAIV_AUTO_LADDERS_OWNER", kToggleChoices, false, "Controls menu"};
constexpr DisplaySpec kScopedMovement{0xAF, "PREF_ZOOMEDMOVEMENT", "Scoped Movement", "scoped-movement",
                                     "GTAIV_SNIPER_MOVEMENT_OWNER", kToggleChoices, false, "Controls menu"};
constexpr DisplaySpec kExtendedSniper{0xB0, "PREF_EXTENDEDSNIPERCONTROLS", "Extended Scope", "extended-sniper",
                                     "GTAIV_EXTENDED_SNIPER_OWNER", kToggleChoices, false, "Controls menu"};

constexpr DisplaySpec kCameraShake{0xB1, "PREF_CAMERASHAKE", "Camera Shake", "camera-shake",
                                   "GTAIV_CAMERA_SHAKE_OWNER", kToggleChoices, false};

constexpr DisplaySpec kActionCamera{0xB2, "PREF_ACTIONCAM", "Action Camera", "action-camera",
                                    "GTAIV_ACTION_CAMERA_OWNER", kToggleChoices, false};

constexpr DisplaySpec kStuntJumpCamera{0xB3, "PREF_STUNTJUMPCAM", "Stunt Jump Camera", "stunt-jump-camera",
                                       "GTAIV_STUNT_JUMP_CAMERA_OWNER", kToggleChoices, false};

constexpr DisplaySpec kTurnIndicators{0xB4, "PREF_TURNINDICATORS", "Turn Indicators", "turn-indicators",
                                      "GTAIV_TURN_INDICATORS_OWNER", kToggleChoices, false, "Controls menu"};

constexpr DisplaySpec kBulletTracers{0xB5, "PREF_BULLETTRACES", "Bullet Traces", "bullet-traces",
                                     "GTAIV_BULLET_TRACERS_OWNER", kToggleChoices, false, "Controls menu"};

constexpr DisplaySpec kSkipIntro{0xB6, "PREF_SKIP_INTRO", "Skip Intro", "skip-intro",
                                 "GTAIV_SKIP_INTRO_OWNER", kToggleChoices, false, "Game menu"};

constexpr DisplaySpec kSkipMenu{0xB7, "PREF_SKIP_MENU", "Skip Menu", "skip-menu",
                                 "GTAIV_CONTINUE_OWNER", kToggleChoices, false, "Game menu"};

constexpr DisplaySpec kFocusPause{0xB8, "PREF_BLOCKONLOSTFOCUS", "Focus Loss", "pause-on-focus-loss",
                                   "GTAIV_RUN_IN_BACKGROUND_OWNER", kToggleChoices, false, "Game menu"};

constexpr DisplaySpec kLetterbox{0xB9, "PREF_LETTERBOX", "Letterbox", "cutscene-letterbox",
                                 "GTAIV_CUTSCENE_LETTERBOX_OWNER", kToggleChoices, false, "Game menu"};

constexpr DisplaySpec kPillarbox{0xBA, "PREF_PILLARBOX", "Pillarbox", "pillarbox",
                                  "GTAIV_CUTSCENE_PILLARS_OWNER", kToggleChoices, false, "Game menu"};

constexpr DisplaySpec kTransparentMap{0xBB, "PREF_TRANSPARENTMAPMENU", "Transparent Map", "transparent-map",
                                       "GTAIV_TRANSPARENT_MAP_OWNER", kToggleChoices, false, "Game menu"};

constexpr DisplaySpec kFpsCounter{0xBC, "PREF_FPSCOUNTER", "FPS Counter", "fps-counter",
                                  "GTAIV_FPS_COUNTER_OWNER", kToggleChoices, false, "Game menu"};

constexpr DisplaySpec kWindowMode{0xBD, "PREF_WINDOWED", "Windowed", "windowed",
                                   "GTAIV_WINDOWED_OWNER", kToggleChoices, false, "Game menu"};
constexpr DisplaySpec kBorderless{0xBE, "PREF_BORDERLESS", "Borderless", "borderless",
                                   "GTAIV_WINDOW_BORDERLESS_OWNER", kToggleChoices, false, "Game menu"};
constexpr DisplaySpec kExtraNightShadows{0xBF, "PREF_EXTRANIGHTSHADOWS", "Night Shadows+",
                                         "extra-night-shadows", "GTAIV_EXTRA_NIGHT_SHADOWS_OWNER",
                                         kExtraNightShadowChoices, false, "Game menu"};

constexpr DisplaySpec kSeasonalEvents{0xC0, "PREF_TIMEDEVENTS", "Seasonal Events", "seasonal-events",
                                     "GTAIV_SEASONAL_EVENTS_OWNER", kToggleChoices, false, "Game menu"};

constexpr DisplaySpec kAltDialogue{0xC1, "PREF_ALTDIALOGUE", "Alt. Dialogues", "alternative-dialogues",
                                   "GTAIV_ALT_DIALOGUE_OWNER", kToggleChoices, false, "Audio menu"};

constexpr DisplaySpec kCutsceneAudioSync{0xC2, "PREF_CUTSCENEAUDIOSYNC", "Cutscene Audio Sync",
                                         "cutscene-audio-sync", "GTAIV_CUTSCENE_SYNC_OWNER",
                                         kCutsceneAudioModes, false, "Audio menu"};

constexpr gaddr kWindowed = 0x01745F23;  // grcWindow::ms_bWindowed
constexpr gaddr kGameWindow = 0x01752060;
constexpr gaddr kModeChangePending = 0x01745579;

double g_custom_frame_rate = 0;

bool MenuOwns(const DisplaySpec& spec) {
#if TARGET_OS_OSX
  const char* owner = std::getenv(spec.owner_env);
  return owner && std::strcmp(owner, "menu") == 0;
#else
  return false;
#endif
}

uint32_t ParseChoice(std::string_view text, uint32_t count, uint32_t fallback) {
  uint32_t value;
  const auto end = text.data() + text.size();
  const auto result = std::from_chars(text.data(), end, value);
  return result.ec == std::errc{} && result.ptr == end && value < count ? value : fallback;
}

void ApplyBorderlessWindow();

struct DisplaySetting {
  const DisplaySpec& spec;
  const bool menu_owned;
  fs::path path;
  std::atomic<uint32_t> value;
  std::atomic<bool> reload{false};

  DisplaySetting(const DisplaySpec& spec, uint32_t initial)
      : spec(spec), menu_owned(MenuOwns(spec)), value(initial) {
    if (menu_owned) {
      path = fs::path(DataDir()) / "menu-settings" / spec.filename;
      std::ifstream input(path);
      std::string saved, extra;
      if (input >> saved && !(input >> extra))
        value.store(ParseChoice(saved, spec.choices.size(), initial), std::memory_order_relaxed);
    }
    if ((menu_owned || (spec.id != kFrameLimit.id && spec.id != kCutsceneAudioSync.id)) && LogTimecycle())
      WarnF("gtaiv: %s %s from %s\n", spec.label, spec.choices[Value()],
            menu_owned ? spec.menu_name : "launcher");
  }

  uint32_t Value() const { return value.load(std::memory_order_relaxed); }

  bool Save(uint32_t choice) const {
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    if (ec) return false;
    std::string temporary = path.string() + ".XXXXXX";
    const int fd = mkstemp(temporary.data());
    if (fd < 0) return false;
    const std::string contents = std::to_string(choice) + "\n";
    const bool wrote = write(fd, contents.data(), contents.size()) == ssize_t(contents.size());
    const bool closed = close(fd) == 0;
    if (wrote && closed && std::rename(temporary.c_str(), path.c_str()) == 0) return true;
    std::remove(temporary.c_str());
    return false;
  }

  void Set(uint32_t choice) {
    if (!menu_owned || choice >= spec.choices.size() || Value() == choice) return;
    if (!Save(choice)) {
      WarnF("gtaiv: could not save the menu's %s setting\n", spec.label);
      return;
    }
    value.store(choice, std::memory_order_relaxed);
    if (spec.id == kExtendedSniper.id) GtaivResetExtendedSniper();
    if (spec.id == kTurnIndicators.id && !choice) GtaivClearTurnIndicators();
    if (spec.id == kFocusPause.id) GtaivSetPauseOnFocusLoss(choice != 0);
    if (spec.id == kBorderless.id) ApplyBorderlessWindow();
    if (spec.reload_timecycle) reload.store(true, std::memory_order_release);
    if (spec.id == kFrameLimit.id && LogTimecycle())
      WarnF("gtaiv: FPS Limiter changed to %s\n", spec.choices[choice]);
  }
};

DisplaySetting& Bloom() {
  static DisplaySetting setting{kBloom, OptionOn("GTAIV_BLOOM", true)};
  return setting;
}

DisplaySetting& ScreenFilter() {
  static DisplaySetting setting{kFilter, [] {
    const char* selected = std::getenv("GTAIV_FF_SCREEN_FILTER");
    return selected ? ParseChoice(selected, kFilterChoices.size(), 0) : 0;
  }()};
  return setting;
}

DisplaySetting& InstantStopTaxi() {
  static DisplaySetting setting{kTaxi, OptionOn("GTAIV_FF_INSTANT_TAXI_STOP", false)};
  return setting;
}

DisplaySetting& DisableWardrobeTransition() {
  static DisplaySetting setting{kWardrobe, OptionOn("GTAIV_FF_NO_WARDROBE_FADE", false)};
  return setting;
}

DisplaySetting& FrameLimit() {
  static DisplaySetting setting{kFrameLimit, []() -> uint32_t {
    if (g_custom_frame_rate <= 0) return 0;
    for (uint32_t i = 2; i < kFrameRates.size(); ++i)
      if (g_custom_frame_rate == kFrameRates[i]) return i;
    return 1;
  }()};
  return setting;
}

DisplaySetting& CarCamera() {
  static DisplaySetting setting{kCarCamera, OptionOn("GTAIV_CENTERED_CAR_CAMERA", false)};
  return setting;
}

DisplaySetting& FootCamera() {
  static DisplaySetting setting{kFootCamera, OptionOn("GTAIV_CENTERED_FOOT_CAMERA", false)};
  return setting;
}

DisplaySetting& AlwaysRun() {
  static DisplaySetting setting{kAlwaysRun, OptionOn("GTAIV_ALWAYS_RUN", false)};
  return setting;
}

DisplaySetting& AutoClimbLadders() {
  static DisplaySetting setting{kAutoClimbLadders, OptionOn("GTAIV_AUTO_LADDERS", false)};
  return setting;
}

DisplaySetting& ScopedMovement() {
  static DisplaySetting setting{kScopedMovement, OptionOn("GTAIV_SNIPER_MOVEMENT", true)};
  return setting;
}

DisplaySetting& ExtendedSniper() {
  static DisplaySetting setting{kExtendedSniper, OptionOn("GTAIV_EXTENDED_SNIPER", false)};
  return setting;
}

DisplaySetting& CameraShake() {
  static DisplaySetting setting{kCameraShake, OptionOn("GTAIV_CAMERA_SHAKE", true)};
  return setting;
}

DisplaySetting& ActionCamera() {
  static DisplaySetting setting{kActionCamera, OptionOn("GTAIV_ACTION_CAMERA", true)};
  return setting;
}

DisplaySetting& StuntJumpCamera() {
  static DisplaySetting setting{kStuntJumpCamera, OptionOn("GTAIV_STUNT_JUMP_CAMERA", true)};
  return setting;
}

DisplaySetting& TurnIndicators() {
  static DisplaySetting setting{kTurnIndicators, OptionOn("GTAIV_TURN_INDICATORS", false)};
  return setting;
}

DisplaySetting& BulletTracers() {
  static DisplaySetting setting{kBulletTracers, OptionOn("GTAIV_BULLET_TRACERS", false)};
  return setting;
}

// The startup switches have always required a leading '1' in the environment.
bool StartupOption(const char* env) {
  const char* launcher = std::getenv(env);
  return launcher && *launcher == '1';
}

DisplaySetting& SkipIntro() {
  static DisplaySetting setting{kSkipIntro, StartupOption("GTAIV_SKIP_INTRO")};
  return setting;
}

DisplaySetting& SkipMenu() {
  static DisplaySetting setting{kSkipMenu, StartupOption("GTAIV_CONTINUE")};
  return setting;
}

DisplaySetting& FocusPause() {
  static DisplaySetting setting{kFocusPause, !OptionOn("GTAIV_RUN_IN_BACKGROUND", false)};
  return setting;
}

DisplaySetting& Letterbox() {
  static DisplaySetting setting{kLetterbox, [] {
    const char* choice = std::getenv("GTAIV_CUTSCENE_LETTERBOX");
    return choice && std::strcmp(choice, "1") == 0;
  }()};
  return setting;
}

DisplaySetting& Pillarbox() {
  static DisplaySetting setting{kPillarbox, OptionOn("GTAIV_CUTSCENE_PILLARS", true)};
  return setting;
}

DisplaySetting& TransparentMap() {
  static DisplaySetting setting{kTransparentMap, OptionOn("GTAIV_TRANSPARENT_MAP", false)};
  return setting;
}

DisplaySetting& FpsCounter() {
  static DisplaySetting setting{kFpsCounter, OptionOn("GTAIV_FPS_COUNTER", false)};
  return setting;
}

DisplaySetting& WindowMode() {
  static DisplaySetting setting{kWindowMode, OptionOn("GTAIV_WINDOWED", false)};
  return setting;
}

DisplaySetting& Borderless() {
  static DisplaySetting setting{kBorderless, OptionOn("GTAIV_WINDOW_BORDERLESS", false)};
  return setting;
}

DisplaySetting& SeasonalEvents() {
  static DisplaySetting setting{kSeasonalEvents, OptionOn("GTAIV_SEASONAL_EVENTS", false)};
  return setting;
}

DisplaySetting& CutsceneSync() {
  static DisplaySetting setting{kCutsceneAudioSync, 0};
  return setting;
}

void CycleCutsceneAudioSync(Ctx& c) {
#if TARGET_OS_OSX
  auto& setting = CutsceneSync();
  if (!setting.menu_owned) return;
  constexpr gaddr kCutsceneState = 0x011515D0;
  static bool was_playing = false, key_held = false, pad_held = false;
  if (Rd32(kCutsceneState) != 8 || Rd8(0x010FC63F)) {
    was_playing = false;
    return;
  }
  const bool key = g_key_down[0x26].load(std::memory_order_relaxed);  // VK_UP
  hle::PadState pad_state{};
  const bool pad = hle::ReadPad(0, &pad_state) && pad_state.button[SDL_GAMEPAD_BUTTON_DPAD_UP];
  const bool pressed = was_playing && ((key && !key_held) || (pad && !pad_held));
  was_playing = true;
  key_held = key;
  pad_held = pad;
  if (!pressed) return;
  const uint32_t next = (setting.Value() + 1) % kCutsceneAudioModes.size();
  setting.Set(next);
  if (setting.Value() != next) return;
  // PRINT_BIG's 1.0.8.0 wrapper at 00B52B90 queues a translated message
  // here. Use the same HUD path to show the mode during the cutscene.
  constexpr std::array kNotices{0x0DDFD94Au, 0x482CCDE3u, 0x5472E66Fu};
  if (const gaddr text = GtaivUpdateText(kNotices[next])) {
    const hook::KeepRegs saved(c);
    constexpr uint32_t unset = UINT32_MAX;
    CallGuest(c, 0x008AAD50, {text, Rd32(0x011FB724), 1000, 1, 1, unset, unset, unset, unset, unset, unset});
  }
#else
  (void)c;
#endif
}

DisplaySetting& AlternativeDialogues() {
  static DisplaySetting setting{kAltDialogue, OptionOn("GTAIV_ALT_DIALOGUE", false)};
  return setting;
}

DisplaySetting& NightShadowPreset() {
  static const DisplaySpec spec = [] {
    DisplaySpec available = kExtraNightShadows;
    if (!GtaivVehicleNightShadowsAvailable())
      available.choices = available.choices.first(size_t(ExtraNightShadows::LampsHeadlightsAndVehicles));
    return available;
  }();
  static DisplaySetting setting{spec, [] {
    const char* selected = std::getenv("GTAIV_EXTRA_NIGHT_SHADOWS");
    return selected ? ParseChoice(selected, spec.choices.size(), 0) : 0;
  }()};
  return setting;
}

#if TARGET_OS_OSX
void FitBorderlessWindow(SDL_Window* window) {
  if (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) return;
  SDL_Rect bounds{};
  int x, y, w, h;
  if (!SDL_GetDisplayBounds(SDL_GetDisplayForWindow(window), &bounds) ||
      !SDL_GetWindowPosition(window, &x, &y) || !SDL_GetWindowSize(window, &w, &h) ||
      bounds.w <= 0 || bounds.h <= 0 || w <= 0 || h <= 0) return;
  if (x >= bounds.x && y >= bounds.y && x + w <= bounds.x + bounds.w &&
      y + h <= bounds.y + bounds.h) return;

  // The runtime applies the guest's size to SDL, but the host can still be
  // at the old position. Keep a large window on its current display.
  const double scale = std::min(double(bounds.w) / w, double(bounds.h) / h);
  if (scale < 1.0) {
    w = std::max(1, int(w * scale));
    h = std::max(1, int(h * scale));
    SDL_SetWindowSize(window, w, h);
  }
  SDL_SetWindowPosition(window, bounds.x + (bounds.w - w) / 2, bounds.y + (bounds.h - h) / 2);
}
#endif

void ApplyBorderlessWindow() {
#if TARGET_OS_OSX
  // SDL remembers the windowed style across a macOS fullscreen transition.
  // Apply it on the video thread without activating or showing the window.
  const bool queued = SDL_RunOnMainThread([](void*) {
    SDL_Window* window = SdlWindowFor(Rd32(kGameWindow));
    if (!window) return;
    const bool borderless = Borderless().Value();
    if (!SDL_SetWindowBordered(window, !borderless))
      WarnF("gtaiv: could not set the window frame: %s\n", SDL_GetError());
    else if (borderless)
      FitBorderlessWindow(window);
  }, nullptr, false);
  if (!queued) WarnF("gtaiv: could not queue the window frame change: %s\n", SDL_GetError());
#endif
}

float LauncherFov() {
  static const float degrees = [] {
    const char* text = std::getenv("GTAIV_FOV");
    return text ? float(std::atof(text)) : 0.0f;
  }();
  return degrees;
}

DisplaySetting& FieldOfView() {
  static DisplaySetting setting{kFieldOfView, []() -> uint32_t {
    const float degrees = LauncherFov();
    if (!std::isfinite(degrees)) return 0;
    const float max_step = kFovChoices.size() - 1;
    return std::round(std::clamp(degrees / kFovStep, 0.0f, max_step));
  }()};
  return setting;
}

DisplaySetting* CustomSetting(uint32_t id) {
  if (id == kBloom.id) return &Bloom();
  if (id == kFilter.id) return &ScreenFilter();
  if (id == kTaxi.id) return &InstantStopTaxi();
  if (id == kWardrobe.id) return &DisableWardrobeTransition();
  if (id == kFrameLimit.id) return &FrameLimit();
  if (id == kCarCamera.id) return &CarCamera();
  if (id == kFootCamera.id) return &FootCamera();
  if (id == kFieldOfView.id) return &FieldOfView();
  if (id == kAlwaysRun.id) return &AlwaysRun();
  if (id == kAutoClimbLadders.id) return &AutoClimbLadders();
  if (id == kScopedMovement.id) return &ScopedMovement();
  if (id == kExtendedSniper.id) return &ExtendedSniper();
  if (id == kCameraShake.id) return &CameraShake();
  if (id == kActionCamera.id) return &ActionCamera();
  if (id == kStuntJumpCamera.id) return &StuntJumpCamera();
  if (id == kTurnIndicators.id) return &TurnIndicators();
  if (id == kBulletTracers.id) return &BulletTracers();
  if (id == kSkipIntro.id) return &SkipIntro();
  if (id == kSkipMenu.id) return &SkipMenu();
  if (id == kFocusPause.id) return &FocusPause();
  if (id == kLetterbox.id) return &Letterbox();
  if (id == kPillarbox.id) return &Pillarbox();
  if (id == kTransparentMap.id) return &TransparentMap();
  if (id == kFpsCounter.id) return &FpsCounter();
  if (id == kWindowMode.id) return &WindowMode();
  if (id == kBorderless.id) return &Borderless();
  if (id == kExtraNightShadows.id) return &NightShadowPreset();
  if (id == kSeasonalEvents.id) return &SeasonalEvents();
  if (id == kAltDialogue.id) return &AlternativeDialogues();
  if (id == kCutsceneAudioSync.id) return &CutsceneSync();
  return nullptr;
}

constexpr uint32_t kPreferences = 0x010FC0B8;
constexpr uint32_t kScalers = 0x010FC3A8;

uint32_t ReadPreference(uint32_t id) {
  if (id == kWindowMode.id && WindowMode().menu_owned) return Rd8(kWindowed) != 0;
  if (const auto* setting = CustomSetting(id)) return setting->Value();
  return Rd32(kPreferences + id * 4);
}
void SetWindowMode(Ctx& c, bool windowed) {
  DisplaySetting& setting = WindowMode();
  if (!setting.menu_owned) return;
  if (windowed == (Rd8(kWindowed) != 0)) {
    setting.Set(windowed);
    return;
  }

  const uint32_t hwnd = Rd32(kGameWindow);
  if (!hwnd) return;
  const uint32_t previous = setting.Value();
  setting.Set(windowed);
  if (setting.Value() != windowed) return;

  // The game's existing Alt+Enter path saves the window rectangle and
  // asks the render thread for a device reset. Deliver it just as the game
  // receives Alt+Enter so the host and guest follow the same transition.
  constexpr gaddr kSendMessageA = 0x00D6B468;
  constexpr uint32_t kWmSysKeyDown = 0x0104, kVkReturn = 0x0D;
  const hook::KeepRegs saved(c);
  CallGuest(c, Rd32(kSendMessageA), {hwnd, kWmSysKeyDown, kVkReturn, 0});
  if (windowed != (Rd8(kWindowed) != 0)) setting.Set(previous);
}

void WritePreference(Ctx& c, uint32_t id, uint32_t value) {
  if (id == kWindowMode.id) return SetWindowMode(c, value != 0);
  if (auto* setting = CustomSetting(id)) setting->Set(setting->spec.choices.size() == 2 ? value != 0 : value);
  else Wr32(kPreferences + id * 4, value);
}
void WriteScaler(uint32_t id, uint32_t value) {
  if (!CustomSetting(id)) Wr32(kScalers + id * 4, value);
}

struct FrontendFiles {
  std::map<std::pair<std::string, bool>, std::string> paths;
  fs::path directory;
  ~FrontendFiles() {
    if (directory.empty()) return;
    std::error_code ec;
    fs::remove_all(directory, ec);
  }
};

// Keep each game's own layout. Only insert before the end marker of the two
// pages that show the setting. A custom layout that already supplies the row stays intact.
bool InsertMenuRow(std::string& xml, std::string_view page, const DisplaySpec& spec,
                   std::string_view display) {
  const std::string selector = "enum=\"" + std::string(page) + "\"";
  const size_t start = xml.find(selector);
  if (start == std::string::npos) return false;
  const size_t next = xml.find("</menu", start);
  const size_t end = xml.find("action=\"END_OF_MENU_OPTIONS\"", start);
  if (next == std::string::npos || end >= next) return false;
  const size_t row = xml.find("value=\"" + std::string(spec.key) + "\"", start);
  if (row < next) return false;
  xml.insert(xml.rfind('<', end),
             "<optionspc action=\"MENUOPT_ADJUST\" label=\"" + std::string(spec.label) +
                 "\" value=\"" + spec.key + "\" scaler=\"" + std::to_string(spec.choices.size()) +
                 "\" displayValue=\"" + std::string(display) + "\"/>\n");
  return true;
}

bool InsertDisplayRows(std::string& xml, const DisplaySpec& spec, std::string_view display) {
  const bool pause = InsertMenuRow(xml, "SCR_DISPLAY", spec, display);
  const bool title = InsertMenuRow(xml, "SCR_TDISPLAY", spec, display);
  return pause || title;
}

bool InsertControlsToggle(std::string& xml, const DisplaySpec& spec) {
  const bool pause = InsertMenuRow(xml, "SCR_CONTROLS", spec, "MENU_DISPLAY_ON_OFF");
  const bool title = InsertMenuRow(xml, "SCR_TCONTROL", spec, "MENU_DISPLAY_ON_OFF");
  return pause || title;
}

bool InsertGameToggle(std::string& xml, const DisplaySpec& spec) {
  const bool pause = InsertMenuRow(xml, "SCR_GAME", spec, "MENU_DISPLAY_ON_OFF");
  const bool title = InsertMenuRow(xml, "SCR_TGAME", spec, "MENU_DISPLAY_ON_OFF");
  return pause || title;
}

bool InsertChoiceRows(std::string& xml, const DisplaySpec& spec, std::string_view pause,
                      std::string_view title, std::span<const char* const> labels) {
  if (xml.find("</sMenuDisplayValue>") == std::string::npos) return false;
  // Patch 8 reserves eleven additional display tables. Leave modded tables alone.
  for (int i = 0; i < 11; ++i) {
    const std::string slot = "MENU_DISPLAY_EXTRA_" + std::to_string(i);
    if (xml.find(slot + '"') != std::string::npos || xml.find(slot + '\'') != std::string::npos)
      continue;
    const bool inserted_pause = InsertMenuRow(xml, pause, spec, slot);
    const bool inserted_title = InsertMenuRow(xml, title, spec, slot);
    if (!inserted_pause && !inserted_title) return false;
    std::string table = "<menupc enum=\"" + slot + "\">\n";
    for (size_t choice = 0; choice < labels.size(); ++choice) {
      table += "<options text=\"" + std::string(labels[choice]) + "\" action=\"ACTION_NONE\" value=\"" +
               std::to_string(choice) + "\"/>\n";
    }
    table += "</menupc>\n";
    xml.insert(xml.find("</sMenuDisplayValue>"), table);
    return true;
  }
  return false;
}
}  // namespace

bool GtaivBloomEnabled() { return Bloom().Value() != 0; }
ExtraNightShadows GtaivExtraNightShadows() {
  return static_cast<ExtraNightShadows>(NightShadowPreset().Value());
}
uint32_t GtaivScreenFilter() { return ScreenFilter().Value(); }
bool GtaivInstantStopTaxi() { return InstantStopTaxi().Value() != 0; }
bool GtaivDisableWardrobeTransition() { return DisableWardrobeTransition().Value() != 0; }
bool GtaivCenteredCarCamera() { return CarCamera().Value() != 0; }
bool GtaivCenteredFootCamera() { return FootCamera().Value() != 0; }
CutsceneAudioSync GtaivCutsceneAudioSync() {
  if (CutsceneSync().menu_owned) return CutsceneAudioSync(CutsceneSync().Value());
  static const auto mode = [] {
    const char* value = std::getenv("GTAIV_CUTSCENE_SYNC_MODE");
    return value ? CutsceneAudioSync(ParseChoice(value, 4, uint32_t(CutsceneAudioSync::Default)))
                 : CutsceneAudioSync::Default;
  }();
  return mode;
}

bool GtaivAlternativeDialogues() { return AlternativeDialogues().Value() != 0; }
bool GtaivAlwaysRun() { return AlwaysRun().Value() != 0; }
bool GtaivAutoClimbLadders() { return AutoClimbLadders().Value() != 0; }
bool GtaivScopedMovement() { return ScopedMovement().Value() != 0; }
bool GtaivExtendedSniper() { return ExtendedSniper().Value() != 0; }
bool GtaivCameraShake() { return CameraShake().Value() != 0; }
bool GtaivActionCamera() { return ActionCamera().Value() != 0; }
bool GtaivStuntJumpCamera() { return StuntJumpCamera().Value() != 0; }
bool GtaivTurnIndicators() { return TurnIndicators().Value() != 0; }
bool GtaivBulletTracers() { return BulletTracers().Value() != 0; }
bool GtaivSkipIntro() { return SkipIntro().Value() != 0; }
bool GtaivSkipMenu() { return SkipMenu().Value() != 0; }
bool GtaivApplyMenuFocusPause() {
  auto& setting = FocusPause();
  if (!setting.menu_owned) return false;
  GtaivSetPauseOnFocusLoss(setting.Value() != 0);
  return true;
}
CutsceneLetterbox GtaivCutsceneLetterbox() {
  auto& setting = Letterbox();
  if (setting.menu_owned) return setting.Value() ? CutsceneLetterbox::On : CutsceneLetterbox::Off;
  static const auto launcher = [] {
    const char* value = std::getenv("GTAIV_CUTSCENE_LETTERBOX");
    if (value && std::strcmp(value, "1") == 0) return CutsceneLetterbox::On;
    if (value && std::strcmp(value, "0") == 0) return CutsceneLetterbox::Off;
    return CutsceneLetterbox::Stock;
  }();
  return launcher;
}

bool GtaivPillarboxEnabled() { return Pillarbox().Value() != 0; }
bool GtaivPillarboxMenuOwned() { return Pillarbox().menu_owned; }
bool GtaivTransparentMapEnabled() { return TransparentMap().Value() != 0; }

bool GtaivFpsCounterVisible() {
  const DisplaySetting& setting = FpsCounter();
  if (setting.Value()) return true;
  if (!setting.menu_owned || Rd32(0x00F2DFC8) != 1 || Rd8(0x010FC3A0)) return false;
  constexpr gaddr kMenuTab = 0x010FBF24;
  const uint32_t tab = Rd32(kMenuTab);
  // SCR_DISPLAY, SCR_TDISPLAY, and the graphics calibration page.
  if (tab == 8 || tab == 61 || tab == 49) return true;

  // CMenu's selected row (FUN_008647B0) and the frontend's rows
  // (FUN_007C9970). Read the row's preference ID, since other options or
  // episode layouts can change its index.
  constexpr gaddr kMenuId = 0x010FBBBC;
  constexpr gaddr kMenuObjects = 0x011D8A94;
  constexpr gaddr kMenuObjectActive = 0x011D8A90;
  constexpr gaddr kMenuRows = 0x018F1B88;
  if (tab != 0 && tab != 63) return false;  // SCR_GAME and SCR_TGAME
  const uint32_t menu = Rd32(kMenuId);
  if (menu >= 32 || !Rd8(kMenuObjectActive + menu)) return false;
  const uint32_t object = Rd32(kMenuObjects + 4 * menu);
  const gaddr menu_rows = kMenuRows + 24 * tab;
  const uint32_t rows = Rd32(menu_rows);
  if (!object || !rows) return false;
  const uint32_t selected = Rd32(object + 0x361C);
  const uint32_t count = Rd16(menu_rows + 4);
  return selected < count && Rd16(rows + 22 * selected + 0x12) == kFpsCounter.id;
}

float GtaivExtraFieldOfView() {
  static const bool menu_owned = MenuOwns(kFieldOfView);
  return menu_owned ? FieldOfView().Value() * kFovStep : LauncherFov();
}

void GtaivPrepareFrameLimit() {
  if (!MenuOwns(kFrameLimit)) return;
  if (const char* text = std::getenv("GTAIV_FPS_LIMIT"); text && *text) {
    char* end = nullptr;
    const double rate = std::strtod(text, &end);
    if (!*end && std::isfinite(rate) && rate >= 1.0) g_custom_frame_rate = rate;
  }
  // The game timer owns pacing in this mode, so the present limiter must
  // see an unset variable before it caches its startup value.
  unsetenv("GTAIV_FPS_LIMIT");
}

double GtaivGraphicsFrameLimit() {
  static const bool menu_owned = MenuOwns(kFrameLimit);
  if (!menu_owned) return 0;
  constexpr gaddr kLoadscreenShown = 0x018CB06C, kMenuActive = 0x010FC63F;
  if (Rd8(kLoadscreenShown) && !Rd8(kMenuActive)) return 0;
  const uint32_t choice = FrameLimit().Value();
  if (choice != 1) return kFrameRates[choice];
  if (g_custom_frame_rate > 0) return g_custom_frame_rate;
  constexpr gaddr kActiveRefreshRate = 0x018CAD10;
  const uint32_t refresh = Rd32(kActiveRefreshRate);
  return (refresh > 2 ? refresh : 60) - 2;
}

std::string DisplayMenuRedirect(const std::string& guest_path, const std::string& redirected) {
  static thread_local bool resolving = false;
  if (resolving) return {};
  constexpr std::string_view suffix = "\\common\\data\\frontend_menus.xml";
  if (guest_path.size() < suffix.size() ||
      strcasecmp(guest_path.c_str() + guest_path.size() - suffix.size(), suffix.data()) != 0)
    return {};
  constexpr gaddr kStartingEpisode = 0x0112D788;
  const bool wardrobe_owned = DisableWardrobeTransition().menu_owned && Rd32(kStartingEpisode) != 1;
  if (!Bloom().menu_owned && !ScreenFilter().menu_owned && !InstantStopTaxi().menu_owned &&
      !wardrobe_owned && !FrameLimit().menu_owned && !CarCamera().menu_owned && !FootCamera().menu_owned &&
      !MenuOwns(kFieldOfView) && !AlwaysRun().menu_owned && !AutoClimbLadders().menu_owned &&
      !ScopedMovement().menu_owned && !ExtendedSniper().menu_owned && !CameraShake().menu_owned &&
      !ActionCamera().menu_owned && !StuntJumpCamera().menu_owned && !TurnIndicators().menu_owned &&
      !BulletTracers().menu_owned && !SkipIntro().menu_owned && !SkipMenu().menu_owned &&
      !FocusPause().menu_owned && !Letterbox().menu_owned && !Pillarbox().menu_owned &&
      !TransparentMap().menu_owned && !FpsCounter().menu_owned && !WindowMode().menu_owned &&
      !Borderless().menu_owned && !NightShadowPreset().menu_owned && !SeasonalEvents().menu_owned &&
      !AlternativeDialogues().menu_owned && !CutsceneSync().menu_owned)
    return {};
  // Resolve the real source through the normal install/overlay logic. The
  // nested redirect must not enter this function again.
  resolving = true;
  const auto source = HostPath(redirected.empty() ? guest_path : redirected);
  resolving = false;
  static std::mutex mutex;
  const std::lock_guard lock(mutex);
  static FrontendFiles files;
  auto [it, added] = files.paths.try_emplace(std::pair(source, wardrobe_owned));
  if (!added) return it->second;

  std::ifstream in(source, std::ios::binary);
  if (!in) return {};
  std::string xml((std::istreambuf_iterator<char>(in)), {});
  const bool bloom = Bloom().menu_owned && InsertDisplayRows(xml, kBloom, "MENU_DISPLAY_ON_OFF");
  const bool filter = ScreenFilter().menu_owned &&
                      InsertChoiceRows(xml, kFilter, "SCR_DISPLAY", "SCR_TDISPLAY", kFilterLabels);
  const bool taxi = InstantStopTaxi().menu_owned && InsertControlsToggle(xml, kTaxi);
  const bool wardrobe = wardrobe_owned && InsertControlsToggle(xml, kWardrobe);
  const bool car = CarCamera().menu_owned && InsertControlsToggle(xml, kCarCamera);
  const bool foot = FootCamera().menu_owned && InsertControlsToggle(xml, kFootCamera);
  const bool run = AlwaysRun().menu_owned && InsertControlsToggle(xml, kAlwaysRun);
  const bool ladders = AutoClimbLadders().menu_owned && InsertControlsToggle(xml, kAutoClimbLadders);
  const bool scoped = ScopedMovement().menu_owned && InsertControlsToggle(xml, kScopedMovement);
  const bool sniper = ExtendedSniper().menu_owned && InsertControlsToggle(xml, kExtendedSniper);
  const bool indicators = TurnIndicators().menu_owned && InsertControlsToggle(xml, kTurnIndicators);
  const bool traces = BulletTracers().menu_owned && InsertControlsToggle(xml, kBulletTracers);
  const bool skip_intro = SkipIntro().menu_owned && InsertGameToggle(xml, kSkipIntro);
  const bool skip_menu = SkipMenu().menu_owned && InsertGameToggle(xml, kSkipMenu);
  const bool focus_pause = FocusPause().menu_owned && InsertGameToggle(xml, kFocusPause);
  const bool letterbox = Letterbox().menu_owned && InsertGameToggle(xml, kLetterbox);
  const bool pillarbox = Pillarbox().menu_owned && InsertGameToggle(xml, kPillarbox);
  const bool transparent_map = TransparentMap().menu_owned && InsertGameToggle(xml, kTransparentMap);
  const bool fps_counter = FpsCounter().menu_owned && InsertGameToggle(xml, kFpsCounter);
  const bool window_mode = WindowMode().menu_owned && InsertGameToggle(xml, kWindowMode);
  const bool borderless = Borderless().menu_owned && InsertGameToggle(xml, kBorderless);
  const bool seasonal = SeasonalEvents().menu_owned && InsertGameToggle(xml, kSeasonalEvents);
  bool dialogue = false;
  if (AlternativeDialogues().menu_owned) {
    const bool pause = InsertMenuRow(xml, "SCR_AUDIO", kAltDialogue, "MENU_DISPLAY_ON_OFF");
    const bool title = InsertMenuRow(xml, "SCR_TAUDIO", kAltDialogue, "MENU_DISPLAY_ON_OFF");
    dialogue = pause || title;
  }
  bool cutscene_audio = false;
  if (CutsceneSync().menu_owned) {
    // The stock frontend's label field holds 15 characters plus its terminator.
    auto spec = kCutsceneAudioSync;
    spec.label = GtaivUpdateText(0xEE525EAD) ? "CutscAudioSync" : "Cutscene Sync";
    auto labels = kCutsceneAudioLabels;
    if (GtaivUpdateText(0x0FD3F942)) labels[1] = "MO_ALT";
    cutscene_audio = InsertChoiceRows(xml, spec, "SCR_AUDIO", "SCR_TAUDIO", labels);
  }
  const auto& night_preset = NightShadowPreset();
  const bool night_shadows = night_preset.menu_owned &&
      InsertChoiceRows(xml, night_preset.spec, "SCR_GAME", "SCR_TGAME", night_preset.spec.choices);
  const bool shake = CameraShake().menu_owned && InsertDisplayRows(xml, kCameraShake, "MENU_DISPLAY_ON_OFF");
  const bool action_camera = ActionCamera().menu_owned &&
                             InsertDisplayRows(xml, kActionCamera, "MENU_DISPLAY_ON_OFF");
  const bool stunt_jump = StuntJumpCamera().menu_owned &&
                           InsertDisplayRows(xml, kStuntJumpCamera, "MENU_DISPLAY_ON_OFF");
  const bool fov = MenuOwns(kFieldOfView) && InsertDisplayRows(xml, kFieldOfView, "MENU_DISPLAY_SLIDERBAR");
  auto frame_labels = kFrameChoices;
  frame_labels[0] = "MO_OFF";
  const bool fps = FrameLimit().menu_owned &&
                   InsertChoiceRows(xml, kFrameLimit, "SCR_ADVANCED", "SCR_TGRAPHICS", frame_labels);
  if (!bloom && !filter && !taxi && !wardrobe && !car && !foot && !run && !ladders &&
      !scoped && !sniper && !indicators && !traces && !skip_intro && !skip_menu && !focus_pause &&
      !letterbox && !pillarbox && !transparent_map && !fps_counter && !window_mode && !borderless &&
      !seasonal && !dialogue && !cutscene_audio && !night_shadows && !shake && !action_camera &&
      !stunt_jump && !fov && !fps)
    return {};

  if (files.directory.empty()) {
    const auto drive = fs::path(DataDir()) / "drive_c";
    std::error_code ec;
    fs::create_directories(drive, ec);
    if (ec) return {};
    std::string directory = (drive / ".liberty-display-XXXXXX").string();
    if (!mkdtemp(directory.data())) return {};
    files.directory = directory;
  }
  const std::string name = std::to_string(files.paths.size()) + ".xml";
  std::ofstream out(files.directory / name, std::ios::binary);
  out << xml;
  out.close();
  if (!out) return {};
  it->second = "C:\\" + files.directory.filename().string() + "\\" + name;
  return it->second;
}

void GtaivDisplaySettingsFrame(Ctx& c) {
  auto& bloom = Bloom();
  auto& filter = ScreenFilter();
  const bool world = Rd32(0x00F488EC) && !Rd8(0x018CB06C);
  const bool playing = world && !Rd8(0x010FC63F);
  GtaivSeasonalKeyboard(playing);
  CycleCutsceneAudioSync(c);
  if (!world) return;
  const auto change = GtaivSelectSeasonalTimecycle(SeasonalEvents().Value() != 0);
  GtaivWinterSurfaceFrame();
  GtaivWinterPedestrianFrame();
  static const char* pending_notice = nullptr;
  if (change.changed) pending_notice = change.notice;
  if (change.changed || bloom.reload.load(std::memory_order_acquire) ||
      filter.reload.load(std::memory_order_acquire)) {
    const bool bloom_changed = bloom.reload.exchange(false, std::memory_order_acq_rel);
    const bool filter_changed = filter.reload.exchange(false, std::memory_order_acq_rel);
    hook::KeepRegs keep(c);
    CallGuest(c, 0x00A3B450, {});  // reload the active episode's timecycle
    if (LogTimecycle()) {
      if (change.changed)
        WarnF("gtaiv: Seasonal Events: %s; reloaded timecycle\n", SeasonalEventName(GtaivSeasonalEvent()));
      if (bloom_changed) WarnF("gtaiv: Bloom %s; reloaded timecycle\n", kToggleChoices[bloom.Value()]);
      if (filter_changed)
        WarnF("gtaiv: Screen Filter %s; reloaded timecycle\n", kFilterChoices[filter.Value()]);
    }
  }
  if (playing && pending_notice) {
    GtaivShowSeasonalNotice(c, pending_notice);
    pending_notice = nullptr;
  }
}

void f_0049BD90_lifted(Ctx& c);
void f_0049BD90(Ctx& c) {
  if (c.edi) {
    const auto* key = reinterpret_cast<const char*>(GPtr(c.edi));
    for (auto* setting : {&Bloom(), &ScreenFilter(), &InstantStopTaxi(), &DisableWardrobeTransition(),
                          &FrameLimit(), &CarCamera(), &FootCamera(), &FieldOfView(), &AlwaysRun(),
                          &AutoClimbLadders(), &ScopedMovement(), &ExtendedSniper(), &CameraShake(),
                          &ActionCamera(), &StuntJumpCamera(), &TurnIndicators(), &BulletTracers(),
                          &SkipIntro(), &SkipMenu(), &FocusPause(), &Letterbox(), &Pillarbox(),
                          &TransparentMap(), &FpsCounter(), &WindowMode(), &Borderless(),
                          &NightShadowPreset(), &SeasonalEvents(), &AlternativeDialogues(),
                          &CutsceneSync()}) {
      if (setting->menu_owned && strcasecmp(key, setting->spec.key) == 0) {
        c.eax = setting->spec.id;
        c.esp += 4;
        return;
      }
    }
  }
  f_0049BD90_lifted(c);
}

// FUN_00855900 uses esi as the windowed argument's presence flag, and
// ebx as the fullscreen argument's flag. Let explicit game arguments win.
void hook_008559B1(Ctx& c) {
  hook::CmpFlags<4>(c, c.eax, c.edi);
  c.esi = c.eax != c.edi ? c.eax : 0;
  if (!c.esi && !c.ebx && WindowMode().menu_owned)
    c.esi = WindowMode().Value();
}

// FUN_00402EA0 centers a window with MoveWindow. Keep its requested back
// buffer dimensions in edi/esi, but fit the outer window inside the desktop
// so the runtime treats it as a window even at desktop render resolution.
void hook_00402F09(Ctx& c) {
  hook::Push(c, c.edx);
  hook::Push(c, c.eax);
  if (!WindowMode().menu_owned || !Rd8(kWindowed)) return;

  const int desktop_w = int32_t(c.ebx), desktop_h = int32_t(c.ebp);
  const int w = int32_t(Rd32(c.esp + 12)), h = int32_t(Rd32(c.esp + 16));
  constexpr int kDesktopMargin = 64;
  if (desktop_w <= kDesktopMargin || desktop_h <= kDesktopMargin || w <= 0 || h <= 0) return;
  const double scale = std::min(double(desktop_w - kDesktopMargin) / w,
                                double(desktop_h - kDesktopMargin) / h);
  if (scale >= 1.0) return;
  const int fit_w = std::max(1, int(w * scale)), fit_h = std::max(1, int(h * scale));
  Wr32(c.esp + 4, (desktop_w - fit_w) / 2);
  Wr32(c.esp + 8, (desktop_h - fit_h) / 2);
  Wr32(c.esp + 12, fit_w);
  Wr32(c.esp + 16, fit_h);
}

// FUN_00402EA0 has applied the windowed client size with MoveWindow.
void hook_00402F11(Ctx& c) {
  c.ecx = Rd32(c.esp + 0x2C);
  if (Borderless().Value()) ApplyBorderlessWindow();
}

// The window procedure has flipped ms_bWindowed and is queuing its reset.
void hook_00403079(Ctx&) {
  Wr8(kModeChangePending, 1);
  WindowMode().Set(Rd8(kWindowed) != 0);
}

// FUN_00406320 records the main window returned by FUN_00403130.
void hook_00406802(Ctx& c) {
  Wr32(kGameWindow, c.eax);
  if (c.eax && Borderless().Value()) ApplyBorderlessWindow();
}

// The display reset used SetWindowPos before clearing its pending flag.
void hook_00407586(Ctx& c) {
  Wr8(kModeChangePending, uint8_t(c.ebx));
  if (Borderless().Value()) ApplyBorderlessWindow();
}

void hook_0048DB56(Ctx& c) { WriteScaler(c.ecx, c.edx); }
void hook_0048E4B7(Ctx& c) { WriteScaler(c.ebp, c.edi); }
void hook_0049BD38(Ctx& c) { WriteScaler(c.ecx, c.eax); }
void hook_007BEF34(Ctx& c) {
  const auto* setting = CustomSetting(c.eax);
  c.eax = setting ? setting->spec.choices.size() : Rd32(kScalers + c.eax * 4);
}
void hook_007C3F0F(Ctx& c) { c.ecx = ReadPreference(c.ecx); }
void hook_007C4785(Ctx& c) { hook::SetLane0(c.xmm[1], float(int32_t(ReadPreference(c.eax)))); }
void hook_007C9CE4(Ctx& c) { c.ebx = ReadPreference(c.ecx); }
void hook_007C9DDB(Ctx& c) { hook::CmpFlags<4>(c, ReadPreference(c.edx), 0); }
void hook_007C9E47(Ctx& c) { WritePreference(c, c.ecx, c.ebx); }
void hook_007CA193(Ctx& c) { hook::CmpFlags<4>(c, c.edx, ReadPreference(c.edi)); }
void hook_007CA1A0(Ctx& c) { WritePreference(c, c.edi, c.edx); }
}  // namespace recomp::gen
