// steam_achievements.h: which of the game's unlocks are kept for Steam. With
// the sync on, an unlock is written to the file of unsent ones; with the sync
// off, or with the trainer on, nothing is. No Steam client is loaded: HOME is
// a folder made by the test, which has none.
//
//   gtaiv_steam_achievements_test off|on|trainer
//
// One state for each run: the options are read once.

#include "steam_achievements.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

#include <unistd.h>

namespace recomp {
void WarnF(const char*, ...) {}
}  // namespace recomp

namespace {

int g_failures = 0;

void Expect(bool ok, const char* what, int line) {
  if (ok) return;
  std::fprintf(stderr, "steam_achievements_test.cpp:%d: FAILED: %s\n", line, what);
  g_failures++;
}
#define EXPECT(x) Expect((x), #x, __LINE__)

}  // namespace

int main(int argc, char** argv) {
  const std::string mode = argc > 1 ? argv[1] : "";
  if (mode != "off" && mode != "on" && mode != "trainer") {
    std::fprintf(stderr, "usage: %s off|on|trainer\n", argv[0]);
    return 2;
  }
  char dir[] = "/tmp/gtaiv_steam_test_XXXXXX";
  if (!mkdtemp(dir)) return 2;
  setenv("HOME", dir, 1);
  unsetenv("GTAIV_STEAMCLIENT");
  setenv("GTAIV_STEAM_ACHIEVEMENTS", mode == "off" ? "0" : "1", 1);
  setenv("GTAIV_TRAINER", mode == "trainer" ? "1" : "0", 1);
  const std::filesystem::path pending =
      std::filesystem::path(dir) / "Library/Application Support/gtaiv/steam_achievements_pending.txt";

  using namespace gtaiv::steam_ach;
  EXPECT(Enabled() == (mode != "off"));
  OnUnlock(0);  // not an achievement
  EXPECT(!std::filesystem::exists(pending));
  OnUnlock(14);
  OnUnlock(45);  // a Live multiplayer one: kept, and dropped when Steam is asked
  if (mode == "on") {
    std::ifstream in(pending);
    unsigned a = 0, b = 0, c = 0;
    EXPECT(bool(in >> a >> b));
    EXPECT(a == 14 && b == 45);
    EXPECT(!(in >> c));
  } else {
    EXPECT(!std::filesystem::exists(pending));
  }

  std::error_code ec;
  std::filesystem::remove_all(dir, ec);
  if (g_failures) return 1;
  std::printf("ok\n");
  return 0;
}
