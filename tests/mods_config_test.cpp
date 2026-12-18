// mods_config_test.cpp: unit tests for src/mods_config.h (per-mod enable/disable,
// load order persistence, new/removed folder reconciliation, conflict detection
// and unsupported Windows binary warnings).

#include "mods_config.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

int g_failures = 0;

void Expect(bool ok, const char* what, int line) {
  if (ok) return;
  std::fprintf(stderr, "mods_config_test.cpp:%d: FAILED: %s\n", line, what);
  g_failures++;
}
#define EXPECT(x) Expect((x), #x, __LINE__)

struct TempDir {
  fs::path path;
  explicit TempDir(const char* name) {
    path = fs::temp_directory_path() / (std::string("lpm_mods_test_") + name + "_" + std::to_string(std::rand()));
    fs::remove_all(path);
    fs::create_directories(path);
  }
  ~TempDir() {
    std::error_code ec;
    fs::remove_all(path, ec);
  }
};

void WriteFile(const fs::path& p, const char* content = "x") {
  fs::create_directories(p.parent_path());
  std::ofstream out(p, std::ios::binary);
  out << content;
}

void TestDefaultDiscoveryAndOrder() {
  TempDir tmp("discover");
  const fs::path mods = tmp.path / "mods";
  fs::create_directories(mods / "ModB");
  fs::create_directories(mods / "ModA");
  fs::create_directories(mods / ".hidden");
  WriteFile(mods / "not_a_dir.txt");

  const auto resolved = gtaiv::mods::Resolve(mods, tmp.path / "mods.conf");
  EXPECT(resolved.size() == 2);
  if (resolved.size() == 2) {
    EXPECT(resolved[0].name == "ModA" && resolved[0].enabled);
    EXPECT(resolved[1].name == "ModB" && resolved[1].enabled);
  }
}

void TestSaveLoadAndReconcile() {
  TempDir tmp("reconcile");
  const fs::path mods = tmp.path / "mods";
  const fs::path cfg = tmp.path / "mods.conf";
  fs::create_directories(mods / "Alpha");
  fs::create_directories(mods / "Beta");
  fs::create_directories(mods / "Gamma");

  std::vector<gtaiv::mods::ModEntry> initial = {
      {"Gamma", true},
      {"Alpha", false},
      {"RemovedMod", true},
      {"../evil", true},
      {".dot", true},
      {"Gamma", false},  // duplicate ignored
  };
  EXPECT(gtaiv::mods::SaveConfig(cfg, initial));

  const auto loaded = gtaiv::mods::LoadConfig(cfg);
  EXPECT(loaded.size() == 3);
  if (loaded.size() == 3) {
    EXPECT(loaded[0].name == "Gamma" && loaded[0].enabled);
    EXPECT(loaded[1].name == "Alpha" && !loaded[1].enabled);
    EXPECT(loaded[2].name == "RemovedMod" && loaded[2].enabled);
  }

  // Resolve drops RemovedMod, keeps Gamma(+) then Alpha(-), appends new Beta(+) alphabetically.
  const auto resolved = gtaiv::mods::Resolve(mods, cfg);
  EXPECT(resolved.size() == 3);
  if (resolved.size() == 3) {
    EXPECT(resolved[0].name == "Gamma" && resolved[0].enabled);
    EXPECT(resolved[1].name == "Alpha" && !resolved[1].enabled);
    EXPECT(resolved[2].name == "Beta" && resolved[2].enabled);
  }
}

void TestConflictAndUnsupportedBinaryInspection() {
  TempDir tmp("inspect");
  const fs::path mods = tmp.path / "mods";

  // Mod1: has handling.dat (under update/), an .asi script, and a hidden .DS_Store.
  WriteFile(mods / "Mod1" / "update" / "common" / "data" / "Handling.DAT");
  WriteFile(mods / "Mod1" / "scripts" / "SimpleTrainer.asi");
  WriteFile(mods / "Mod1" / ".DS_Store");
  WriteFile(mods / "Mod1" / "pc" / "textures" / "unique1.wtd");

  // Mod2 (disabled): touches handling.dat and a .dll, should NOT conflict with enabled mods.
  WriteFile(mods / "Mod2" / "common" / "data" / "handling.dat");
  WriteFile(mods / "Mod2" / "dinput8.dll");

  // Mod3 (enabled, later): overrides Mod1's handling.dat via different casing and no update/ prefix.
  WriteFile(mods / "Mod3" / "Common" / "Data" / "handling.dat");
  WriteFile(mods / "Mod3" / "pc" / "textures" / "unique3.wtd");

  const std::vector<gtaiv::mods::ModEntry> entries = {
      {"Mod1", true},
      {"Mod2", false},
      {"Mod3", true},
  };
  const auto ins = gtaiv::mods::Inspect(mods, entries);
  EXPECT(ins.mods.size() == 3);
  EXPECT(ins.enabled_count == 2);
  EXPECT(ins.disabled_count == 1);
  EXPECT(ins.total_conflicts == 1);
  EXPECT(ins.total_unsupported_binaries == 1);  // only enabled Mod1's .asi counted in active total

  if (ins.mods.size() == 3) {
    const auto& m1 = ins.mods[0];
    const auto& m2 = ins.mods[1];
    const auto& m3 = ins.mods[2];

    EXPECT(m1.file_count == 3);  // .DS_Store excluded
    EXPECT(m1.unsupported_binaries.size() == 1 && m1.unsupported_binaries[0] == "scripts/SimpleTrainer.asi");
    EXPECT(m1.overridden_by_later.size() == 1);
    if (m1.overridden_by_later.size() == 1) {
      EXPECT(m1.overridden_by_later[0].rel_path == "common/data/handling.dat");
      EXPECT(m1.overridden_by_later[0].other_mod == "Mod3");
    }
    EXPECT(m1.overrides_earlier.empty());

    EXPECT(!m2.enabled);
    EXPECT(m2.unsupported_binaries.size() == 1 && m2.unsupported_binaries[0] == "dinput8.dll");
    EXPECT(m2.overridden_by_later.empty() && m2.overrides_earlier.empty());

    EXPECT(m3.overrides_earlier.size() == 1);
    if (m3.overrides_earlier.size() == 1) {
      EXPECT(m3.overrides_earlier[0].rel_path == "common/data/handling.dat");
      EXPECT(m3.overrides_earlier[0].other_mod == "Mod1");
    }
    EXPECT(m3.unsupported_binaries.empty());
  }
}

void TestPathHelpers() {
  EXPECT(gtaiv::mods::NormalizeModRelPath("Update\\Common\\Data\\VisualSettings.dat") ==
         "common/data/visualsettings.dat");
  EXPECT(gtaiv::mods::NormalizeModRelPath("pc/models/cdimages/vehicles.img") ==
         "pc/models/cdimages/vehicles.img");
  EXPECT(gtaiv::mods::IsUnsupportedBinary("foo.asi"));
  EXPECT(gtaiv::mods::IsUnsupportedBinary("dir/bar.dll"));
  EXPECT(gtaiv::mods::IsUnsupportedBinary("setup.exe"));
  EXPECT(!gtaiv::mods::IsUnsupportedBinary("handling.dat"));
  EXPECT(!gtaiv::mods::IsUnsupportedBinary(".asi"));
}

}  // namespace

int main() {
  TestDefaultDiscoveryAndOrder();
  TestSaveLoadAndReconcile();
  TestConflictAndUnsupportedBinaryInspection();
  TestPathHelpers();
  if (g_failures) {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  return 0;
}
