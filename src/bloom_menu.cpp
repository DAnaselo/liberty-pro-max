// Optional FusionFix menu rows. The launcher chooses who may change them.
#include <array>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <strings.h>
#include <unistd.h>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#include "hook_util.h"
#include "option.h"
#include "runtime/hle/kernel32_state.h"
#include "runtime/log.h"
#if TARGET_OS_OSX
#include "runtime/hle/input_state.h"
#include "runtime/hle/user32_window.h"
#include "runtime/hle/xinput.h"
#endif

namespace recomp::gen {
gaddr GtaivUpdateText(uint32_t hash);  // update_folder.cpp

namespace {
namespace fs = std::filesystem;

struct PreferenceSpec {
  uint32_t id;
  const char* key;
  const char* label;
  const char* owner;
  const char* file;
  const char* menu;
  uint32_t choices;
};

constexpr PreferenceSpec kBloom{0xA5, "PREF_BLOOM", "Bloom", "GTAIV_BLOOM_OWNER",
                                  "bloom", "Display menu", 2};
constexpr PreferenceSpec kDialogue{0xC1, "PREF_ALTDIALOGUE", "Alt. Dialogues", "GTAIV_ALT_DIALOGUE_OWNER",
                                     "alternative-dialogues", "Audio menu", 2};
constexpr PreferenceSpec kCutscene{0xC2, "PREF_CUTSCENEAUDIOSYNC", "Cutscene Audio Sync",
                                    "GTAIV_CUTSCENE_SYNC_OWNER", "cutscene-audio-sync", "Audio menu", 3};
constexpr std::array kCutsceneAudioModes{"off", "alternative", "on"};

bool MenuOwns(const PreferenceSpec& spec) {
#if TARGET_OS_OSX
  const char* owner = std::getenv(spec.owner);
  return owner && std::strcmp(owner, "menu") == 0;
#else
  (void)spec;
  return false;
#endif
}

bool LogTimecycle() {
  const char* log = std::getenv("GTAIV_LOAD_LOG");
  return log && *log && *log != '0';
}

struct MenuSetting {
  const PreferenceSpec& spec;
  const bool menu_owned;
  fs::path path;
  std::atomic<uint32_t> value;

  MenuSetting(const PreferenceSpec& spec, uint32_t initial)
      : spec(spec), menu_owned(MenuOwns(spec)), value(initial) {
    if (menu_owned) {
      path = fs::path(DataDir()) / "menu-settings" / spec.file;
      std::ifstream input(path);
      std::string saved, extra;
      if (input >> saved && saved.size() == 1 && saved[0] >= '0' &&
          uint32_t(saved[0] - '0') < spec.choices && !(input >> extra))
        value.store(saved[0] - '0', std::memory_order_relaxed);
    }
    if (LogTimecycle() && (menu_owned || spec.id != kCutscene.id)) {
      const uint32_t current = Value();
      WarnF("gtaiv: %s %s from %s\n", spec.label,
            spec.id == kCutscene.id ? kCutsceneAudioModes[current] : current ? "on" : "off",
            menu_owned ? spec.menu : "launcher");
    }
  }

  uint32_t Value() const { return value.load(std::memory_order_relaxed); }

  bool Save(uint32_t choice) const {
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    if (ec) return false;
    std::string temporary = path.string() + ".XXXXXX";
    const int fd = mkstemp(temporary.data());
    if (fd < 0) return false;
    const char bytes[] = {char('0' + choice), '\n'};
    const bool wrote = write(fd, bytes, sizeof(bytes)) == sizeof(bytes);
    const bool closed = close(fd) == 0;
    if (wrote && closed && std::rename(temporary.c_str(), path.c_str()) == 0) return true;
    std::remove(temporary.c_str());
    return false;
  }

  bool Set(uint32_t choice) {
    if (!menu_owned || choice >= spec.choices || Value() == choice) return false;
    if (!Save(choice)) {
      WarnF("gtaiv: could not save %s from the %s\n", spec.label, spec.menu);
      return false;
    }
    value.store(choice, std::memory_order_relaxed);
    return true;
  }
};

MenuSetting& Bloom() {
  static MenuSetting setting{kBloom, OptionOn("GTAIV_BLOOM", true)};
  return setting;
}

MenuSetting& AlternativeDialogues() {
  static MenuSetting setting{kDialogue, OptionOn("GTAIV_ALT_DIALOGUE", false)};
  return setting;
}

MenuSetting& CutsceneSync() {
  static MenuSetting setting{kCutscene, 0};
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

MenuSetting* CustomSetting(uint32_t id) {
  if (id == kBloom.id) return &Bloom();
  if (id == kDialogue.id) return &AlternativeDialogues();
  if (id == kCutscene.id) return &CutsceneSync();
  return nullptr;
}

std::atomic<bool> g_reload_bloom{false};
constexpr uint32_t kPreferences = 0x010FC0B8;
constexpr uint32_t kScalers = 0x010FC3A8;

uint32_t ReadPreference(uint32_t id) {
  if (const auto* setting = CustomSetting(id))
    return setting->Value();
  return Rd32(kPreferences + id * 4);
}
void WritePreference(uint32_t id, uint32_t value) {
  if (auto* setting = CustomSetting(id)) {
    if (setting->Set(setting->spec.choices == 2 ? value != 0 : value) && id == kBloom.id)
      g_reload_bloom.store(true, std::memory_order_release);
    return;
  }
  Wr32(kPreferences + id * 4, value);
}
void WriteScaler(uint32_t id, uint32_t value) {
  if (!CustomSetting(id)) Wr32(kScalers + id * 4, value);
}

struct FrontendFiles {
  std::map<std::string, std::string> paths;
  fs::path directory;
  ~FrontendFiles() {
    if (directory.empty()) return;
    std::error_code ec;
    fs::remove_all(directory, ec);
  }
};

// Keep each game's own layout. Only insert before the end marker of the two
// menu pages. A custom layout that already supplies the row stays intact.
bool InsertMenuRow(std::string& xml, std::string_view page, const PreferenceSpec& spec,
                   std::string_view display = "MENU_DISPLAY_ON_OFF") {
  const std::string selector = "enum=\"" + std::string(page) + "\"";
  const size_t start = xml.find(selector);
  if (start == std::string::npos) return false;
  const size_t next = xml.find("</menu", start);
  const size_t end = xml.find("action=\"END_OF_MENU_OPTIONS\"", start);
  if (next == std::string::npos || end >= next) return false;
  const std::string value = std::string("value=\"") + spec.key + "\"";
  const size_t row = xml.find(value, start);
  if (row < next) return false;
  xml.insert(xml.rfind('<', end),
             std::string("<optionspc action=\"MENUOPT_ADJUST\" label=\"") + spec.label + "\" " + value +
             " scaler=\"" + std::to_string(spec.choices) + "\" displayValue=\"" +
             std::string(display) + "\"/>\n");
  return true;
}

bool InsertCutsceneRows(std::string& xml) {
  if (xml.find("</sMenuDisplayValue>") == std::string::npos) return false;
  auto spec = kCutscene;
  spec.label = GtaivUpdateText(0xEE525EAD) ? "CutscAudioSync" : "Cutscene Sync";
  const std::array labels{"MO_OFF", GtaivUpdateText(0x0FD3F942) ? "MO_ALT" : "Alternative", "MO_ON"};
  // Patch 8 reserves eleven additional display tables. Keep those already supplied by mods.
  for (int i = 0; i < 11; ++i) {
    const std::string slot = "MENU_DISPLAY_EXTRA_" + std::to_string(i);
    if (xml.find(slot + '"') != std::string::npos || xml.find(slot + '\'') != std::string::npos)
      continue;
    const bool pause = InsertMenuRow(xml, "SCR_AUDIO", spec, slot);
    const bool title = InsertMenuRow(xml, "SCR_TAUDIO", spec, slot);
    if (!pause && !title) return false;
    std::string table = "<menupc enum=\"" + slot + "\">\n";
    for (size_t choice = 0; choice < labels.size(); ++choice)
      table += "<options text=\"" + std::string(labels[choice]) + "\" action=\"ACTION_NONE\" value=\"" +
               std::to_string(choice) + "\"/>\n";
    table += "</menupc>\n";
    xml.insert(xml.find("</sMenuDisplayValue>"), table);
    return true;
  }
  return false;
}
}  // namespace

bool GtaivBloomEnabled() { return Bloom().Value() != 0; }
bool GtaivAlternativeDialogues() { return AlternativeDialogues().Value() != 0; }

CutsceneAudioSync GtaivCutsceneAudioSync() {
  if (CutsceneSync().menu_owned) return CutsceneAudioSync(CutsceneSync().Value());
  static const auto mode = [] {
    const char* value = std::getenv("GTAIV_CUTSCENE_SYNC_MODE");
    if (value && *value >= '0' && *value <= '3' && !value[1])
      return CutsceneAudioSync(*value - '0');
    return CutsceneAudioSync::Default;
  }();
  return mode;
}

std::string SettingsMenuRedirect(const std::string& guest_path, const std::string& redirected) {
  static thread_local bool resolving = false;
  if (resolving) return {};
  constexpr std::string_view suffix = "\\common\\data\\frontend_menus.xml";
  if (guest_path.size() < suffix.size() ||
      strcasecmp(guest_path.c_str() + guest_path.size() - suffix.size(), suffix.data()) != 0)
    return {};
  const bool bloom = Bloom().menu_owned, dialogue = AlternativeDialogues().menu_owned;
  const bool cutscene = CutsceneSync().menu_owned;
  if (!bloom && !dialogue && !cutscene) return {};
  // Resolve the real source through the normal install/overlay logic. The
  // nested redirect must not enter this function again.
  resolving = true;
  const auto source = HostPath(redirected.empty() ? guest_path : redirected);
  resolving = false;
  static std::mutex mutex;
  const std::lock_guard lock(mutex);
  static FrontendFiles files;
  auto [it, added] = files.paths.try_emplace(source);
  if (!added) return it->second;

  std::ifstream in(source, std::ios::binary);
  if (!in) return {};
  std::string xml((std::istreambuf_iterator<char>(in)), {});
  bool changed = false;
  if (bloom) {
    changed |= InsertMenuRow(xml, "SCR_DISPLAY", kBloom);
    changed |= InsertMenuRow(xml, "SCR_TDISPLAY", kBloom);
  }
  if (dialogue) {
    changed |= InsertMenuRow(xml, "SCR_AUDIO", kDialogue);
    changed |= InsertMenuRow(xml, "SCR_TAUDIO", kDialogue);
  }
  if (cutscene) changed |= InsertCutsceneRows(xml);
  if (!changed) return {};

  if (files.directory.empty()) {
    const auto drive = fs::path(DataDir()) / "drive_c";
    std::error_code ec;
    fs::create_directories(drive, ec);
    if (ec) return {};
    std::string directory = (drive / ".liberty-menu-XXXXXX").string();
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

void GtaivSettingsFrame(Ctx& c) {
  CycleCutsceneAudioSync(c);
  if (!g_reload_bloom.load(std::memory_order_acquire) ||
      !Rd32(0x00F488EC) || Rd8(0x018CB06C)) return;
  if (!g_reload_bloom.exchange(false, std::memory_order_acq_rel)) return;
  hook::KeepRegs keep(c);
  CallGuest(c, 0x00A3B450, {});  // reload the active episode's timecycle
  if (LogTimecycle())
    WarnF("gtaiv: Bloom %s; reloaded timecycle\n", GtaivBloomEnabled() ? "on" : "off");
}

void f_0049BD90_lifted(Ctx& c);
void f_0049BD90(Ctx& c) {
  if (c.edi) {
    const auto* key = reinterpret_cast<const char*>(GPtr(c.edi));
    for (const auto* setting : {&Bloom(), &AlternativeDialogues(), &CutsceneSync()}) {
      if (setting->menu_owned && strcasecmp(key, setting->spec.key) == 0) {
        c.eax = setting->spec.id;
        c.esp += 4;
        return;
      }
    }
  }
  f_0049BD90_lifted(c);
}

void hook_0048DB56(Ctx& c) { WriteScaler(c.ecx, c.edx); }
void hook_0048E4B7(Ctx& c) { WriteScaler(c.ebp, c.edi); }
void hook_0049BD38(Ctx& c) { WriteScaler(c.ecx, c.eax); }
void hook_007BEF34(Ctx& c) {
  const auto* setting = CustomSetting(c.eax);
  c.eax = setting ? setting->spec.choices : Rd32(kScalers + c.eax * 4);
}
void hook_007C3F0F(Ctx& c) { c.ecx = ReadPreference(c.ecx); }
void hook_007C4785(Ctx& c) { hook::SetLane0(c.xmm[1], float(int32_t(ReadPreference(c.eax)))); }
void hook_007C9CE4(Ctx& c) { c.ebx = ReadPreference(c.ecx); }
void hook_007C9DDB(Ctx& c) { hook::CmpFlags<4>(c, ReadPreference(c.edx), 0); }
void hook_007C9E47(Ctx& c) { WritePreference(c.ecx, c.ebx); }
void hook_007CA193(Ctx& c) { hook::CmpFlags<4>(c, c.edx, ReadPreference(c.edi)); }
void hook_007CA1A0(Ctx& c) { WritePreference(c.edi, c.edx); }
}  // namespace recomp::gen
