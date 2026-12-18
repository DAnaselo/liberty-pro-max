// Where Steam keeps GTA IV on this Mac: its libraries (libraryfolders.vdf),
// the app's manifest in each (appmanifest_12210.acf) and the folders the
// Steam console's download_depot fills (steamapps/content/app_12210).

import Foundation

/// Valve's KeyValues text, as Steam writes its .vdf and .acf files: quoted
/// (or bare) keys, values that are strings or braced blocks, backslash
/// escapes in quotes, comments from a slash to the end of the line, and
/// [$PLATFORM] conditions, which are skipped.
enum KeyValues: Equatable {
  struct Entry: Equatable {
    let key: String
    let value: KeyValues
  }

  case string(String)
  case block([Entry])

  /// Blocks nested deeper than this are not KeyValues Steam writes: the
  /// text is refused rather than read without end.
  static let maxDepth = 64

  var string: String? { if case .string(let s) = self { return s } else { return nil } }
  var entries: [Entry] { if case .block(let e) = self { return e } else { return [] } }

  /// The first value under `key`; keys are compared ignoring case, as Steam does.
  subscript(_ key: String) -> KeyValues? {
    entries.first { $0.key.caseInsensitiveCompare(key) == .orderedSame }?.value
  }

  /// The whole text as one block, or nil when it is not KeyValues.
  static func parse(_ text: String) -> KeyValues? {
    var reader = Reader(Array(text.unicodeScalars))
    guard let entries = reader.entries(depth: 0), !reader.broken else { return nil }
    return .block(entries)
  }

  private enum Token { case open, close, text(String) }

  private struct Reader {
    let s: [Unicode.Scalar]
    var i = 0
    /// A quote without its end: the text stops there, and is not KeyValues.
    var broken = false
    init(_ s: [Unicode.Scalar]) {
      self.s = s
      if s.first == "\u{FEFF}" { i = 1 }
    }

    /// The entries up to the end of the text (depth 0) or of the block.
    mutating func entries(depth: Int) -> [Entry]? {
      guard depth <= KeyValues.maxDepth else { return nil }
      var out: [Entry] = []
      while true {
        guard let token = next() else { return depth == 0 ? out : nil }
        switch token {
        case .close: return depth == 0 ? nil : out
        case .open: return nil
        case .text(let key):
          guard let value = next() else { return nil }
          switch value {
          case .open:
            guard let inner = entries(depth: depth + 1) else { return nil }
            out.append(Entry(key: key, value: .block(inner)))
          case .text(let text): out.append(Entry(key: key, value: .string(text)))
          case .close: return nil
          }
        }
      }
    }

    /// The next token, past white space, comments and conditions; nil at
    /// the end of the text or at a quote without its end.
    mutating func next() -> Token? {
      while true {
        while i < s.count, s[i].properties.isWhitespace { i += 1 }
        guard i < s.count else { return nil }
        let c = s[i]
        if c == "/" {
          while i < s.count, s[i] != "\n" { i += 1 }
          continue
        }
        if c == "{" { i += 1; return .open }
        if c == "}" { i += 1; return .close }
        if c == "\"" { return quoted() }
        var text = String.UnicodeScalarView()
        while i < s.count, !s[i].properties.isWhitespace, !"\"{}".unicodeScalars.contains(s[i]) {
          text.append(s[i])
          i += 1
        }
        let bare = String(text)
        if bare.hasPrefix("[") && bare.hasSuffix("]") { continue }
        return .text(bare)
      }
    }

    private mutating func quoted() -> Token? {
      i += 1
      var text = String.UnicodeScalarView()
      while i < s.count {
        let c = s[i]
        i += 1
        if c == "\"" { return .text(String(text)) }
        if c == "\\", i < s.count {
          let e = s[i]
          i += 1
          switch e {
          case "n": text.append("\n")
          case "t": text.append("\t")
          case "r": text.append("\r")
          default: text.append(e)  // \\ and \" are the character itself
          }
          continue
        }
        text.append(c)
      }
      broken = true
      return nil
    }
  }
}

enum SteamLibrary {
  /// GTA IV on Steam, its base game depot (today the Complete Edition) and
  /// the episodes' depot (The Lost and Damned, The Ballad of Gay Tony).
  static let appID = "12210"
  static let baseDepot = "12211"
  static let episodesDepot = "12212"
  /// The game's folder in steamapps/common as Steam names it.
  static let defaultInstallDir = "Grand Theft Auto IV"

  struct Candidate: Equatable {
    enum Kind: Equatable {
      /// Installed by Steam: steamapps/common/<installdir>.
      case installed
      /// download_depot's folder of the base game.
      case baseDepot
      /// download_depot's folder of the episodes (TLAD and TBoGT inside).
      case episodesDepot
    }
    let folder: URL
    /// The folder its steamapps is in: a Steam library, or for a depot the
    /// Steam folder or the client's own folder.
    let source: URL
    let kind: Kind
  }

  /// How the search reads the disk (links followed); the check gives its own.
  struct Files {
    var read: (URL) -> String?
    var isDirectory: (URL) -> Bool

    static let disk = Files(
      read: { try? String(contentsOf: $0, encoding: .utf8) },
      isDirectory: {
        let attributes = try? FileManager.default.attributesOfItem(atPath: $0.resolvingSymlinksInPath().path)
        return attributes?[.type] as? FileAttributeType == .typeDirectory
      })
  }

  static var defaultRoot: URL {
    FileManager.default.homeDirectoryForCurrentUser
      .appendingPathComponent("Library/Application Support/Steam", isDirectory: true)
  }

  /// The folder of the Steam client's own files: on a Mac the console's
  /// download_depot is expected to write below it.
  static func bundleFolder(root: URL) -> URL {
    root.appendingPathComponent("Steam.AppBundle/Steam/Contents/MacOS", isDirectory: true)
  }

  /// Steam's libraries, the root's own first, each once and only those whose
  /// folder is there.
  static func libraries(root: URL, files: Files = .disk) -> [URL] {
    var found = [root]
    for list in ["steamapps/libraryfolders.vdf", "config/libraryfolders.vdf"] {
      guard let text = files.read(root.appendingPathComponent(list)),
            let folders = KeyValues.parse(text)?["libraryfolders"] else { continue }
      for item in folders.entries {
        var path: String?
        switch item.value {
        case .string(let s):
          // The old format: "1" "/path"; other keys (ContentStatsID,
          // TimeNextStatsReport) are not libraries.
          if !item.key.isEmpty, item.key.allSatisfy(\.isNumber) { path = s }
        case .block:
          if let mounted = item.value["mounted"]?.string, mounted != "1" { continue }
          path = item.value["path"]?.string
        }
        guard let path, path.hasPrefix("/") else { continue }
        let library = URL(fileURLWithPath: path, isDirectory: true).standardized
        if files.isDirectory(library), !found.contains(where: { same($0, library) }) {
          found.append(library)
        }
      }
    }
    return found
  }

  /// Every folder that may hold GTA IV, in the order to try them: Steam's
  /// installs library by library, then where download_depot is expected to
  /// put the base game, then its episodes. A game folder is judged later (the game's
  /// own check looks in its GTAIV subfolder too); an episodes' folder is the
  /// one with TLAD and TBoGT, the depot folder or its GTAIV subfolder.
  static func candidates(root: URL = defaultRoot, files: Files = .disk) -> [Candidate] {
    var out: [Candidate] = []
    for library in libraries(root: root, files: files) {
      let steamapps = library.appendingPathComponent("steamapps", isDirectory: true)
      // Without the app's manifest, Steam's own folder name for the game; a
      // manifest without an installdir names none.
      let dir: String?
      if let manifest = files.read(steamapps.appendingPathComponent("appmanifest_\(appID).acf")) {
        dir = KeyValues.parse(manifest)?["AppState"]?["installdir"]?.string
      } else {
        dir = defaultInstallDir
      }
      guard let dir, isPlainName(dir) else { continue }
      let installed = steamapps.appendingPathComponent("common", isDirectory: true)
        .appendingPathComponent(dir, isDirectory: true)
      if files.isDirectory(installed) {
        out.append(Candidate(folder: installed, source: library, kind: .installed))
      }
    }
    let sources = [root, bundleFolder(root: root)]
    func depot(_ id: String, in source: URL) -> URL {
      source.appendingPathComponent("steamapps/content/app_\(appID)/depot_\(id)", isDirectory: true)
    }
    for source in sources where files.isDirectory(depot(baseDepot, in: source)) {
      out.append(Candidate(folder: depot(baseDepot, in: source), source: source, kind: .baseDepot))
    }
    for source in sources {
      let folder = depot(episodesDepot, in: source)
      for inner in [folder, folder.appendingPathComponent("GTAIV", isDirectory: true)]
      where GameInput.episodeFolders.allSatisfy({ files.isDirectory(inner.appendingPathComponent($0)) }) {
        out.append(Candidate(folder: inner, source: source, kind: .episodesDepot))
      }
    }
    return out
  }

  /// One folder name: no separators, not "." or "..".
  private static func isPlainName(_ name: String) -> Bool {
    !name.isEmpty && name != "." && name != ".." && !name.contains("/")
  }

  static func same(_ a: URL, _ b: URL) -> Bool {
    a.standardized.path == b.standardized.path
  }
}

/// Which game folder the Builder starts with, of those found in Steam's folders.
enum GamePick: Equatable {
  /// What a folder is to the Builder (GameInput.inspect's judgement).
  enum Verdict: Equatable {
    case usable(GameInput)
    /// A Complete Edition folder without TLAD or TBoGT.
    case missingEpisodes(MissingEpisode)
    case unusable
  }

  /// A game folder found in Steam's folders, as the game's check read it.
  case found(SteamLibrary.Candidate, GameInput)
  /// download_depot's base game, its episodes in their own folder beside it.
  case episodesApart(SteamLibrary.Candidate, folder: URL, episodes: URL)
  /// A Complete Edition found without TLAD or TBoGT, and none beside it.
  case missingEpisodes(SteamLibrary.Candidate, MissingEpisode)
  case none

  static func verdict(_ url: URL) -> Verdict {
    do {
      return .usable(try GameInput.inspect(url))
    } catch let missing as MissingEpisode {
      return .missingEpisodes(missing)
    } catch {
      return .unusable
    }
  }

  /// The first usable candidate; else a base game depot whose episodes came
  /// in their own depot folder beside it; else a Complete Edition found
  /// without its episodes.
  static func pick(_ candidates: [SteamLibrary.Candidate], inspect: (URL) -> Verdict) -> GamePick {
    var apart: GamePick?
    var missing: GamePick?
    for candidate in candidates where candidate.kind != .episodesDepot {
      switch inspect(candidate.folder) {
      case .usable(let input):
        return .found(candidate, input)
      case .missingEpisodes(let without):
        if apart == nil, candidate.kind == .baseDepot, let episodes = candidates.first(where: {
          $0.kind == .episodesDepot && SteamLibrary.same($0.source, candidate.source)
        }) {
          apart = .episodesApart(candidate, folder: without.folder, episodes: episodes.folder)
        } else if missing == nil {
          missing = .missingEpisodes(candidate, without)
        }
      case .unusable:
        continue
      }
    }
    return apart ?? missing ?? .none
  }

  /// A path as the card shows it: the home folder as ~.
  static func shown(_ url: URL) -> String { (url.path as NSString).abbreviatingWithTildeInPath }

  private static func place(_ candidate: SteamLibrary.Candidate) -> String {
    candidate.kind == .installed ? "Found in Steam" : "Found in Steam's downloads"
  }

  /// The card's line for a found game folder.
  static func foundText(_ candidate: SteamLibrary.Candidate, version: String, folder: URL) -> String {
    "\(place(candidate)): \(version) at \(shown(folder))"
  }

  /// The card's message when the episodes are in a folder of their own.
  static func episodesApartText(folder: URL, episodes: URL) -> String {
    "Found the game at \(shown(folder)) and its episodes at \(shown(episodes)). "
      + "Copy TLAD and TBoGT into the game folder, then drop the game folder here or click Choose…"
  }

  /// The card's message for a Complete Edition found without its episodes.
  static func missingEpisodesText(_ candidate: SteamLibrary.Candidate, _ missing: MissingEpisode) -> String {
    "\(place(candidate)): Complete Edition at \(shown(missing.folder)). \(missing.localizedDescription)"
  }
}
