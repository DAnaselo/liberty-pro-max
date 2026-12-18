// mods_config.h: per-mod enable/disable state, load order, and static conflict
// / unsupported-binary inspection for the mods folder (<data>/drive_c/mods).
//
// Config file (<data>/mods.conf): one mod folder per line, in load order
// (earliest first; later mods win when two replace the same file):
//   +MyMod      enabled
//   -OtherMod   disabled
// Folders on disk not listed in the file are appended in alphabetical order as
// enabled, so dropping a new folder into drive_c/mods works without editing
// the config. Missing or unreadable config files leave all folders enabled in
// alphabetical order, matching the port's original behaviour.

#pragma once

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace gtaiv::mods {

struct ModEntry {
  std::string name;
  bool enabled = true;
};

struct Conflict {
  std::string rel_path;
  std::string other_mod;
};

struct ModReport {
  std::string name;
  bool enabled = true;
  size_t file_count = 0;
  std::vector<std::string> unsupported_binaries;
  std::vector<Conflict> overridden_by_later;
  std::vector<Conflict> overrides_earlier;
};

struct Inspection {
  std::vector<ModReport> mods;
  size_t enabled_count = 0;
  size_t disabled_count = 0;
  size_t total_conflicts = 0;
  size_t total_unsupported_binaries = 0;
};

inline std::string LowerAscii(std::string s) {
  for (char& ch : s)
    if (ch >= 'A' && ch <= 'Z') ch = char(ch - 'A' + 'a');
  return s;
}

inline bool IsValidFolderName(std::string_view name) {
  if (name.empty() || name.front() == '.') return false;
  if (name.find('/') != std::string_view::npos || name.find('\\') != std::string_view::npos) return false;
  return name != "." && name != "..";
}

// Normalizes a file's path inside a mod to the install-relative key mods.cpp
// compares (lowercase, '/' separated, leading "update/" stripped).
inline std::string NormalizeModRelPath(std::string rel) {
  for (char& ch : rel)
    if (ch == '\\') ch = '/';
  rel = LowerAscii(std::move(rel));
  if (rel.rfind("update/", 0) == 0) rel.erase(0, 7);
  return rel;
}

// Windows binaries/scripts that Liberty Pro Max does not execute.
inline bool IsUnsupportedBinary(std::string_view rel_lower) {
  static constexpr std::string_view kExts[] = {".asi", ".dll", ".exe", ".bat", ".cmd"};
  for (std::string_view ext : kExts) {
    if (rel_lower.size() > ext.size() &&
        rel_lower.compare(rel_lower.size() - ext.size(), ext.size(), ext) == 0)
      return true;
  }
  return false;
}

inline std::vector<ModEntry> LoadConfig(const std::filesystem::path& path) {
  std::vector<ModEntry> out;
  std::ifstream in(path);
  if (!in) return out;
  std::set<std::string> seen;
  std::string line;
  while (std::getline(in, line)) {
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
    if (line.empty() || line[0] == '#') continue;
    bool enabled = true;
    std::string name;
    if (line[0] == '+') {
      enabled = true;
      name = line.substr(1);
    } else if (line[0] == '-') {
      enabled = false;
      name = line.substr(1);
    } else {
      name = line;
    }
    if (!IsValidFolderName(name) || !seen.insert(name).second) continue;
    out.push_back(ModEntry{std::move(name), enabled});
  }
  return out;
}

inline bool SaveConfig(const std::filesystem::path& path, const std::vector<ModEntry>& entries) {
  std::error_code ec;
  if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path(), ec);
  if (ec) return false;
  const std::filesystem::path tmp = path.string() + ".tmp";
  {
    std::ofstream out(tmp, std::ios::trunc);
    if (!out) return false;
    out << "# Liberty Pro Max mod load order (earliest first; later mods win)\n";
    std::set<std::string> seen;
    for (const ModEntry& e : entries) {
      if (!IsValidFolderName(e.name) || !seen.insert(e.name).second) continue;
      out << (e.enabled ? '+' : '-') << e.name << '\n';
    }
    out.flush();
    if (!out) return false;
  }
  std::filesystem::rename(tmp, path, ec);
  if (ec) {
    std::error_code rm_ec;
    std::filesystem::remove(tmp, rm_ec);
    return false;
  }
  return true;
}

inline std::vector<std::string> DiscoverFolders(const std::filesystem::path& mods_root) {
  std::vector<std::string> folders;
  std::error_code ec;
  if (!std::filesystem::is_directory(mods_root, ec)) return folders;
  for (std::filesystem::directory_iterator it(mods_root, ec), end; !ec && it != end; it.increment(ec)) {
    const std::string name = it->path().filename().string();
    if (!IsValidFolderName(name)) continue;
    std::error_code st_ec;
    if (it->is_directory(st_ec) && !st_ec) folders.push_back(name);
  }
  std::sort(folders.begin(), folders.end());
  return folders;
}

inline std::vector<ModEntry> Resolve(const std::filesystem::path& mods_root,
                                     const std::filesystem::path& config_path) {
  const std::vector<std::string> on_disk = DiscoverFolders(mods_root);
  const std::set<std::string> disk_set(on_disk.begin(), on_disk.end());
  const std::vector<ModEntry> saved = LoadConfig(config_path);

  std::vector<ModEntry> resolved;
  std::set<std::string> listed;
  for (const ModEntry& e : saved) {
    if (disk_set.count(e.name) && listed.insert(e.name).second) resolved.push_back(e);
  }
  for (const std::string& name : on_disk) {
    if (listed.insert(name).second) resolved.push_back(ModEntry{name, true});
  }
  return resolved;
}

inline Inspection Inspect(const std::filesystem::path& mods_root, const std::vector<ModEntry>& entries) {
  Inspection result;
  result.mods.reserve(entries.size());

  // Normalized install-relative path -> index into result.mods of the latest enabled mod supplying it.
  std::map<std::string, size_t> owner;

  for (const ModEntry& entry : entries) {
    ModReport report;
    report.name = entry.name;
    report.enabled = entry.enabled;
    const size_t my_index = result.mods.size();

    if (entry.enabled) result.enabled_count++;
    else result.disabled_count++;

    const std::filesystem::path dir = mods_root / entry.name;
    std::error_code ec;
    if (std::filesystem::is_directory(dir, ec)) {
      std::vector<std::string> rels;
      for (auto it = std::filesystem::recursive_directory_iterator(
               dir,
               std::filesystem::directory_options::skip_permission_denied |
                   std::filesystem::directory_options::follow_directory_symlink,
               ec);
           !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
        const std::string fname = it->path().filename().string();
        if (!fname.empty() && fname[0] == '.') {
          if (it->is_directory(ec)) it.disable_recursion_pending();
          continue;
        }
        std::error_code reg_ec;
        if (!it->is_regular_file(reg_ec) || reg_ec) continue;
        std::error_code rel_ec;
        const std::filesystem::path rel = std::filesystem::relative(it->path(), dir, rel_ec);
        if (!rel_ec) rels.push_back(rel.generic_string());
      }
      std::sort(rels.begin(), rels.end());
      report.file_count = rels.size();

      for (const std::string& raw_rel : rels) {
        const std::string norm = NormalizeModRelPath(raw_rel);
        if (IsUnsupportedBinary(norm)) {
          report.unsupported_binaries.push_back(raw_rel);
          if (entry.enabled) result.total_unsupported_binaries++;
          continue;
        }
        if (!entry.enabled) continue;
        auto it = owner.find(norm);
        if (it != owner.end() && it->second != my_index) {
          ModReport& earlier = result.mods[it->second];
          earlier.overridden_by_later.push_back(Conflict{norm, entry.name});
          report.overrides_earlier.push_back(Conflict{norm, earlier.name});
          result.total_conflicts++;
        }
        owner[norm] = my_index;
      }
    }
    result.mods.push_back(std::move(report));
  }
  return result;
}

}  // namespace gtaiv::mods
