// Steam achievements for the PC game; see steam_achievements.h.
//
// How it talks to Steam: the Steam client's own steamclient.dylib exports
// CreateInterface and the Steam_* pipe functions. That is all the Steamworks
// library does underneath, so this opens the same pipe the same way: the app
// id comes from the SteamAppId / SteamGameId environment variables, the
// interface is ISteamClient ("SteamClient023") and the achievements are
// ISteamUserStats ("STEAMUSERSTATS_INTERFACE_VERSION013"). Methods are called
// by their position in the interface's table, in the order of Valve's public
// headers (isteamclient.h, isteamuserstats.h). Only these positions are used:
// ISteamClient 0 CreateSteamPipe, 1 BReleaseSteamPipe, 2 ConnectToGlobalUser,
// 13 GetISteamUserStats; ISteamUserStats 5 GetAchievement, 6 SetAchievement,
// 9 StoreStats, 13 GetNumAchievements. ClearAchievement (7) is never called.
//
// The reads (5, 8, 13, 14) were checked against a real client before this was
// written: the numbers of achievements and the unlock times came back right.
#include "steam_achievements.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "option.h"
#include "runtime/log.h"

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#define SLOG(...) ::recomp::WarnF("steam: " __VA_ARGS__)

namespace gtaiv::steam_ach {
namespace {

// The game's script index (the id XUserWriteAchievements carries) and the API
// name of the same achievement on Steam (Grand Theft Auto IV: The Complete
// Edition, app 12210). Indices 1-40 were checked against the GTAMods wiki
// (AWARD_ACHIEVEMENT) and match the Steam titles one to one. 41-50 are the
// ten Live multiplayer achievements, which Steam does not have. 51-65 are the
// two episodes (TLAD, then TBoGT) in the order the community documents; they
// are matched by title and not yet checked against a running episode.
struct Entry {
  uint32_t id;
  const char* api;
  const char* name;         // the title on Steam (English: the game has no other language there)
  const char* description;  // and its description
};
constexpr Entry kTable[] = {
    {1, "THETOUR", "Off The Boat",
     "Complete the first mission."},
    {2, "SCOREDARTGAME", "One Hundred And Eighty",
     "In a darts game score 180 with 3 darts."},
    {3, "POOLWIN", "Pool Shark",
     "Beat a friend at pool."},
    {4, "QUBBEAT", "King of QUB3D",
     "Beat the High Score in QUB3D."},
    {5, "MELEECOUNTER", "Finish Him",
     "Complete 10 melee counters in 4 minutes."},
    {6, "STREETRACE", "Genetically Superior",
     "Come first in 20 singleplayer street races."},
    {7, "BIKEWHEELIE", "Wheelie Rider",
     "Do a wheelie lasting at least 500 feet on a motorbike."},
    {8, "TURKEY", "Gobble Gobble",
     "Score 3 strikes in a row, a turkey, in 10-pin bowling."},
    {9, "SATAXI", "Driving Mr. Bellic",
     "Unlock the special ability of taxi."},
    {10, "CARROLLS", "Rolled Over",
     "Do 5 car rolls in a row from one crash."},
    {11, "LOSERATING", "Walk Free",
     "Lose a 4 star wanted rating by outrunning the cops."},
    {12, "DRUGDONE", "Courier Service",
     "Complete all 10 package delivery jobs."},
    {13, "SAGUNCAR", "Retail Therapy",
     "Unlock the special ability of buying guns from a friend."},
    {14, "CHAINREACTION", "Chain Reaction",
     "You must blow up 10 vehicles in 10 seconds."},
    {15, "WANTEDLEVEL6STARSURVIVAL", "One Man Army",
     "Survive 5 minutes on 6 star wanted level."},
    {16, "KEYMISSION1", "Lowest Point",
     "Complete mission \"Roman's Sorrow\"."},
    {17, "IMPORTDONE", "Order Fulfilled",
     "Complete all 10 Exotic Export orders."},
    {18, "WANTEDDONE", "Manhunt",
     "Complete the most wanted side missions from the police computer."},
    {19, "VIGILDONE", "Cleaned The Mean Streets",
     "Capture 20 criminals through the police computer."},
    {20, "KEYMISSION0", "Fed The Fish",
     "Complete the mission \"Uncle Vlad\"."},
    {21, "TAXIPASSANGER", "It'll Cost Ya",
     "Complete a taxi ride without skipping from one island to another."},
    {22, "ALLHELITOURTAKEN", "Sightseer",
     "Fly on all helicopter tours of Liberty City."},
    {23, "DATING", "Warm Coffee",
     "Successfully date a girl to be invited into her house."},
    {24, "SAHELI", "That's How We Roll!",
     "Unlock the special ability of helicopter."},
    {25, "HALFMILLION", "Half Million",
     "Reach a balance of $500,000."},
    {26, "KEYMISSION2", "Impossible Trinity",
     "Complete mission \"Museum Piece\"."},
    {27, "OPENEDALDERNEY", "Full Exploration",
     "Unlock all the islands."},
    {28, "SMSTHEFTDONE", "You Got The Message",
     "Deliver all 30 cars ordered through text message."},
    {29, "USJDONE", "Dare Devil",
     "Complete 100% of the unique stunt jumps."},
    {30, "ASSASSIN", "Assassin's Greed",
     "Complete all 9 assassin missions."},
    {31, "HIDDENPACKAGES", "Endangered Species",
     "Collect every hidden package in the game."},
    {32, "UNDERALLBRIDGES", "Under The Radar",
     "Fly underneath the main bridges in the game that cross water with a helicopter."},
    {33, "SABOMBCAR", "Dial B For Bomb",
     "Unlock the special ability of phoning for a bomb to be placed."},
    {34, "KEYMISSION3", "Gracefully Taken",
     "Complete mission \"I'll Take Her\"."},
    {35, "FRIENDSLIKEYOU", "Liberty City (5)",
     "After meeting all possible friends, the ones left alive all like you above 90%."},
    {36, "METRANDOM", "No More Strangers",
     "Meet all random characters."},
    {37, "KEYMISSION4", "That Special Someone",
     "Complete mission \"That Special Someone\"."},
    {38, "STORYDONE", "You Won!",
     "Complete the final mission."},
    {39, "STREETLIGHTSDOWN", "Liberty City Minute",
     "Complete the story missions in less than 30 hours."},
    {40, "GAMECOMPLETION100", "Key To The City",
     "Achieve 100% in \"Game progress\" statistic."},
    {51, "E1INTRO", "TLAD: One Percenter",
     "Help Billy get his bike back. (The Lost and Damned)"},
    {52, "E1BECOMELEADER", "TLAD: The Lost Boy",
     "Become leader of The Lost. (The Lost and Damned)"},
    {53, "E1FINISHSTORY", "TLAD: Easy Rider",
     "Finish the story. (The Lost and Damned)"},
    {54, "E1KNOCKOFF", "TLAD: Get Good Wood",
     "In the bike races, whack off 69 bikers with a bat. (The Lost and Damned)"},
    {55, "E1BUDDYSTAT", "TLAD: Full Chat",
     "Build Terry and Clay's toughness to 100%. (The Lost and Damned)"},
    {56, "E2BASEJUMP", "TBoGT: Gone Down",
     "Complete all base jumps. (The Ballad of Gay Tony)"},
    {57, "E2TRINITY", "TBoGT: Diamonds Forever",
     "Complete the Trinity. (The Ballad of Gay Tony)"},
    {58, "E2GOLF", "TBoGT: Four Play",
     "Hit a flag with a golf ball four times. (The Ballad of Gay Tony)"},
    {59, "E2FIGHTC", "TBoGT: Bear Fight",
     "Win the L.C. Cage Fighters championship. (The Ballad of Gay Tony)"},
    {60, "E2DANCE", "TBoGT: Catch the Bus",
     "Dance perfectly in both Tony's nightclubs. (The Ballad of Gay Tony)"},
    {61, "E2DRUGS", "TBoGT: Snow Queen",
     "Complete 25 drug wars. (The Ballad of Gay Tony)"},
    {62, "E2FREEFALL", "TBoGT: Adrenaline Junkie",
     "Freefall for the longest possible time. (The Ballad of Gay Tony)"},
    {63, "E2STORY", "TBoGT: Maestro",
     "Finish the Ballad. (The Ballad of Gay Tony)"},
    {64, "E2FAIRFLAIR", "TBoGT: Past the Velvet Rope",
     "Score 80% or above in all missions. (The Ballad of Gay Tony)"},
    {65, "E2ALLFLAIR", "TBoGT: Gold Star",
     "Score 100% in all missions. (The Ballad of Gay Tony)"},
};

const Entry* Find(uint32_t id) {
  for (const Entry& e : kTable)
    if (e.id == id) return &e;
  return nullptr;
}

const char* ApiName(uint32_t id) {
  const Entry* e = Find(id);
  return e ? e->api : nullptr;
}

// Ids the game reported that Steam has not confirmed yet, kept in a file so
// an unlock made while Steam was closed is sent the next time.
struct State {
  std::mutex mu;
  std::set<uint32_t> pending;
  std::atomic<bool> started{false};
};
State& St() {
  static State* s = new State;  // never destroyed: the worker may outlive main
  return *s;
}

std::filesystem::path PendingPath() {
  const char* home = std::getenv("HOME");
  if (!home || !*home) return {};
  return std::filesystem::path(home) / "Library/Application Support/gtaiv/steam_achievements_pending.txt";
}

void LoadPending() {
  const auto path = PendingPath();
  if (path.empty()) return;
  std::ifstream in(path);
  uint32_t id = 0;
  std::lock_guard<std::mutex> l(St().mu);
  while (in >> id)
    if (id) St().pending.insert(id);
}

// Caller holds the lock.
void SavePendingLocked() {
  const auto path = PendingPath();
  if (path.empty()) return;
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  if (St().pending.empty()) {
    std::filesystem::remove(path, ec);
    return;
  }
  std::ofstream out(path, std::ios::trunc);
  for (uint32_t id : St().pending) out << id << '\n';
}

}  // namespace

#if defined(__APPLE__) && TARGET_OS_OSX

}  // namespace gtaiv::steam_ach

#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>

extern char** environ;

namespace gtaiv::steam_ach {
namespace {

using HSteamPipe = int32_t;
using HSteamUser = int32_t;

// CallbackMsg_t of steam_api_common.h (8-byte packing).
struct CallbackMsg {
  int32_t user;
  int32_t callback;
  uint8_t* param;
  int32_t size;
};

using CreateInterfaceFn = void* (*)(const char*, int*);
using BGetCallbackFn = bool (*)(HSteamPipe, CallbackMsg*, void*);
using FreeLastCallbackFn = void (*)(HSteamPipe);
using BLoggedOnFn = bool (*)(HSteamUser, HSteamPipe);

// Position of a method in an interface's table (Itanium C++ ABI).
#define STEAM_SLOT(obj, i) ((*reinterpret_cast<void***>(obj))[i])

// ISteamClient, "SteamClient023".
constexpr int kClientCreateSteamPipe = 0;
constexpr int kClientReleaseSteamPipe = 1;
constexpr int kClientConnectToGlobalUser = 2;
constexpr int kClientGetUserStats = 13;
// ISteamUserStats, "STEAMUSERSTATS_INTERFACE_VERSION013".
constexpr int kStatsGetAchievement = 5;
constexpr int kStatsSetAchievement = 6;
constexpr int kStatsStoreStats = 9;
constexpr int kStatsGetNumAchievements = 13;

// Callbacks worth a line in the log (steam_api's k_iSteamUserStatsCallbacks).
constexpr int kCbUserStatsReceived = 1101;
constexpr int kCbUserStatsStored = 1102;
constexpr int kCbUserAchievementStored = 1103;

struct Session {
  void* lib = nullptr;
  CreateInterfaceFn createInterface = nullptr;
  BGetCallbackFn getCallback = nullptr;
  FreeLastCallbackFn freeLast = nullptr;
  BLoggedOnFn loggedOn = nullptr;

  void* client = nullptr;
  void* stats = nullptr;
  HSteamPipe pipe = 0;
  HSteamUser user = 0;
  bool connected = false;
  bool ready = false;  // the account's achievements are loaded
  int notLoggedTicks = 0;
};

constexpr int kSignals[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT, SIGTRAP};

// steamclient may install crash handlers of its own. The game's runtime
// relies on its own signal handlers, so they are put back after every attempt
// to connect.
struct SignalGuard {
  struct sigaction saved[sizeof(kSignals) / sizeof(kSignals[0])];
  SignalGuard() {
    for (size_t i = 0; i < std::size(kSignals); i++) sigaction(kSignals[i], nullptr, &saved[i]);
  }
  ~SignalGuard() {
    for (size_t i = 0; i < std::size(kSignals); i++) {
      struct sigaction now;
      sigaction(kSignals[i], nullptr, &now);
      if (now.sa_sigaction != saved[i].sa_sigaction) {
        sigaction(kSignals[i], &saved[i], nullptr);
        SLOG("put back the game's handler for signal %d\n", kSignals[i]);
      }
    }
  }
};

std::string SteamClientPath() {
  if (const char* o = std::getenv("GTAIV_STEAMCLIENT")) return o;
  const char* home = std::getenv("HOME");
  if (!home || !*home) return {};
  return std::string(home) +
         "/Library/Application Support/Steam/Steam.AppBundle/Steam/Contents/MacOS/steamclient.dylib";
}

void Release(Session& s) {
  if (s.client && s.pipe)
    reinterpret_cast<bool (*)(void*, HSteamPipe)>(STEAM_SLOT(s.client, kClientReleaseSteamPipe))(s.client, s.pipe);
  s.client = s.stats = nullptr;
  s.pipe = 0;
  s.user = 0;
  s.connected = s.ready = false;
  s.notLoggedTicks = 0;
}

// One try. False when Steam is not there (not installed, not running, nobody
// signed in), which is the normal case and is retried quietly.
bool Connect(Session& s) {
  SignalGuard guard;
  if (!s.lib) {
    const std::string path = SteamClientPath();
    std::error_code ec;
    if (path.empty() || !std::filesystem::exists(path, ec)) return false;
    s.lib = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!s.lib) {
      SLOG("could not load the Steam client library: %s\n", dlerror());
      return false;
    }
    s.createInterface = reinterpret_cast<CreateInterfaceFn>(dlsym(s.lib, "CreateInterface"));
    s.getCallback = reinterpret_cast<BGetCallbackFn>(dlsym(s.lib, "Steam_BGetCallback"));
    s.freeLast = reinterpret_cast<FreeLastCallbackFn>(dlsym(s.lib, "Steam_FreeLastCallback"));
    s.loggedOn = reinterpret_cast<BLoggedOnFn>(dlsym(s.lib, "Steam_BLoggedOn"));
    if (!s.createInterface || !s.getCallback || !s.freeLast) {
      SLOG("the Steam client library lacks the functions needed; achievements off\n");
      dlclose(s.lib);
      s.lib = nullptr;
      return false;
    }
  }
  int rc = 0;
  s.client = s.createInterface("SteamClient023", &rc);
  if (!s.client) return false;
  s.pipe = reinterpret_cast<HSteamPipe (*)(void*)>(STEAM_SLOT(s.client, kClientCreateSteamPipe))(s.client);
  if (!s.pipe) return false;  // Steam is not running
  s.user = reinterpret_cast<HSteamUser (*)(void*, HSteamPipe)>(STEAM_SLOT(s.client, kClientConnectToGlobalUser))(
      s.client, s.pipe);
  if (!s.user) {
    Release(s);
    return false;
  }
  s.stats = reinterpret_cast<void* (*)(void*, HSteamUser, HSteamPipe, const char*)>(
      STEAM_SLOT(s.client, kClientGetUserStats))(s.client, s.user, s.pipe, "STEAMUSERSTATS_INTERFACE_VERSION013");
  if (!s.stats) {
    SLOG("the Steam client has no achievements interface; achievements off for now\n");
    Release(s);
    return false;
  }
  s.connected = true;
  return true;
}

std::string AppleScriptString(const char* s) {
  std::string out = "\"";
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') out += '\\';
    out += *s;
  }
  return out + "\"";
}

// The notification's headline in the Mac's first language; English for the
// others. (The achievements' own titles are English: Steam has no other for
// this game.)
const char* Headline() {
  char code[16] = "en";
  if (CFArrayRef langs = CFLocaleCopyPreferredLanguages()) {
    if (CFArrayGetCount(langs) > 0)
      CFStringGetCString(static_cast<CFStringRef>(CFArrayGetValueAtIndex(langs, 0)), code, sizeof code,
                         kCFStringEncodingUTF8);
    CFRelease(langs);
  }
  static constexpr struct {
    const char* lang;
    const char* text;
  } kHeadlines[] = {
      {"es", "Logro desbloqueado en Steam"},     {"fr", "Succès Steam déverrouillé"},
      {"de", "Steam-Errungenschaft freigeschaltet"}, {"it", "Obiettivo di Steam sbloccato"},
      {"pt", "Conquista da Steam desbloqueada"}, {"zh", "已解锁 Steam 成就"},
  };
  for (const auto& h : kHeadlines)
    if (std::strncmp(code, h.lang, 2) == 0) return h.text;
  return "Steam achievement unlocked";
}

// A macOS notification for a new unlock. The game has no Steam overlay, so
// Steam shows nothing of its own. osascript posts it from a process of its
// own, so the game being full screen in front does not hide it. The text is
// the table's, never the game's or Steam's. Shown with GTAIV_STEAM_NOTIFY=1.
void Notify(const Entry& e) {
  // Its own option, off unless the player turns it on; it does not depend on
  // the in-game toast of the local achievements.
  const char* on = std::getenv("GTAIV_STEAM_NOTIFY");
  if (!on || on[0] != '1') return;
  const std::string headline = std::string("\xF0\x9F\x8F\x86 ") + Headline();
  const std::string script = "display notification " + AppleScriptString(e.description) + " with title " +
                             AppleScriptString(headline.c_str()) + " subtitle " + AppleScriptString(e.name) +
                             " sound name \"Glass\"";
  char* argv[] = {const_cast<char*>("/usr/bin/osascript"), const_cast<char*>("-e"),
                  const_cast<char*>(script.c_str()), nullptr};
  posix_spawn_file_actions_t fa;
  posix_spawn_file_actions_init(&fa);
  posix_spawn_file_actions_addopen(&fa, 1, "/dev/null", O_WRONLY, 0);
  posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
  pid_t pid = 0;
  const int rc = posix_spawn(&pid, "/usr/bin/osascript", &fa, nullptr, argv, environ);
  posix_spawn_file_actions_destroy(&fa);
  if (rc != 0) {
    SLOG("could not show the notification (error %d)\n", rc);
    return;
  }
  std::thread([pid] {
    int status = 0;
    waitpid(pid, &status, 0);
  }).detach();
}

void HandleCallback(const CallbackMsg& m) {
  if (!m.param) return;
  if (m.callback == kCbUserStatsReceived && m.size >= 12) {
    int32_t result = 0;
    std::memcpy(&result, m.param + 8, sizeof result);
    SLOG("your achievements were loaded (result %d)\n", result);
  } else if (m.callback == kCbUserStatsStored && m.size >= 12) {
    int32_t result = 0;
    std::memcpy(&result, m.param + 8, sizeof result);
    SLOG("Steam stored the stats (result %d; 1 is OK)\n", result);
  } else if (m.callback == kCbUserAchievementStored && m.size >= 9 + 8) {
    char name[129] = {};
    std::memcpy(name, m.param + 9, std::min<size_t>(128, size_t(m.size) - 9));
    SLOG("Steam confirmed the achievement %s\n", name);
  }
}

void Pump(Session& s) {
  CallbackMsg m;
  for (int i = 0; i < 64 && s.getCallback(s.pipe, &m, nullptr); i++) {
    HandleCallback(m);
    s.freeLast(s.pipe);
  }
}

uint32_t NumAchievements(Session& s) {
  return reinterpret_cast<uint32_t (*)(void*)>(STEAM_SLOT(s.stats, kStatsGetNumAchievements))(s.stats);
}

// Send what is pending. An id that fails is tried again on a later tick, up
// to a few times, then left in the file for the next run.
void Flush(Session& s, std::map<uint32_t, int>& tries) {
  std::vector<uint32_t> ids;
  {
    std::lock_guard<std::mutex> l(St().mu);
    ids.assign(St().pending.begin(), St().pending.end());
  }
  for (uint32_t id : ids) {
    const char* api = ApiName(id);
    bool drop = false;
    if (!api) {
      SLOG("achievement %u has no Steam counterpart (a Live multiplayer one?)\n", id);
      drop = true;
    } else if (tries[id] < 5) {
      bool done = false;
      const bool read = reinterpret_cast<bool (*)(void*, const char*, bool*)>(
          STEAM_SLOT(s.stats, kStatsGetAchievement))(s.stats, api, &done);
      if (!read) {
        tries[id]++;
        SLOG("could not read %s from Steam (try %d)\n", api, tries[id]);
      } else if (done) {
        SLOG("%s (id %u) was already unlocked on your account\n", api, id);
        drop = true;
      } else {
        const bool set = reinterpret_cast<bool (*)(void*, const char*)>(
            STEAM_SLOT(s.stats, kStatsSetAchievement))(s.stats, api);
        const bool stored =
            set && reinterpret_cast<bool (*)(void*)>(STEAM_SLOT(s.stats, kStatsStoreStats))(s.stats);
        SLOG("unlocking %s (id %u): set=%d store=%d\n", api, id, int(set), int(stored));
        if (stored) {
          drop = true;
          if (const Entry* e = Find(id)) Notify(*e);
        } else {
          tries[id]++;
        }
      }
    }
    if (drop) {
      std::lock_guard<std::mutex> l(St().mu);
      St().pending.erase(id);
      SavePendingLocked();
      tries.erase(id);
    }
  }
}

void Worker() {
  Session s;
  bool announced = false;
  std::map<uint32_t, int> tries;
  auto lastTry = std::chrono::steady_clock::now() - std::chrono::seconds(60);
  for (;;) {
    if (!s.connected) {
      const auto now = std::chrono::steady_clock::now();
      if (now - lastTry >= std::chrono::seconds(20)) {
        lastTry = now;
        if (Connect(s)) {
          SLOG("connected to the Steam client as app 12210 (Grand Theft Auto IV)\n");
          announced = true;
        } else if (!announced) {
          // Only said once: Steam being closed is not an error.
          announced = true;
          SLOG("the Steam client is not available; will keep looking for it\n");
        }
      }
      if (!s.connected) {
        std::this_thread::sleep_for(std::chrono::seconds(2));
        continue;
      }
    }
    Pump(s);
    if (s.loggedOn) {
      if (s.loggedOn(s.user, s.pipe)) {
        s.notLoggedTicks = 0;
      } else if (++s.notLoggedTicks >= 20) {  // about 5 s: Steam went away
        SLOG("lost the connection to Steam\n");
        Release(s);
        announced = false;
        continue;
      }
    }
    if (!s.ready && NumAchievements(s) > 0) {
      s.ready = true;
      SLOG("%u Steam achievements for this game\n", NumAchievements(s));
    }
    if (s.ready) Flush(s, tries);
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
  }
}

}  // namespace

void EnsureStarted() {
  if (!Enabled()) return;
  if (St().started.exchange(true)) return;
  // Steam reads the app id from the environment when the pipe is made. Set it
  // here, before the worker exists, and not from the worker.
  setenv("SteamAppId", "12210", 1);
  setenv("SteamGameId", "12210", 1);
  LoadPending();
  std::thread(Worker).detach();
}

#else  // not macOS: the iPad, iPhone and Apple TV have no Steam client

void EnsureStarted() {}

#endif

bool Enabled() {
#if defined(__APPLE__) && TARGET_OS_OSX
  const char* v = std::getenv("GTAIV_STEAM_ACHIEVEMENTS");
  return v && v[0] == '1';
#else
  return false;
#endif
}

void OnUnlock(uint32_t gfwl_id) {
  // Not while the trainer is on, as with the local store (achievements.cpp):
  // god mode or a spawned car would earn them, here on a real account.
  static const bool trainer = OptionOn("GTAIV_TRAINER", false);
  if (!Enabled() || trainer || gfwl_id == 0) return;
  {
    std::lock_guard<std::mutex> l(St().mu);
    St().pending.insert(gfwl_id);
    SavePendingLocked();
  }
  const char* api = ApiName(gfwl_id);
  SLOG("the game reported achievement %u (%s)\n", gfwl_id, api ? api : "no Steam counterpart");
  EnsureStarted();
}

}  // namespace gtaiv::steam_ach
