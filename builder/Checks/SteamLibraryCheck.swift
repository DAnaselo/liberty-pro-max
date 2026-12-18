// Verify where the Builder looks for GTA IV in Steam's folders, with made-up
// Steam folders in a temporary directory.

import Foundation

@main
struct SteamLibraryCheck {
  static func main() throws {
    try checkKeyValues()
    try checkMalformedKeyValues()
    let fm = FileManager.default
    let root = fm.temporaryDirectory.appendingPathComponent(UUID().uuidString, isDirectory: true)
    try fm.createDirectory(at: root, withIntermediateDirectories: false)
    defer { try? fm.removeItem(at: root) }
    try checkNothingInstalled(root.appendingPathComponent("empty", isDirectory: true))
    try checkLibraries(root.appendingPathComponent("libraries", isDirectory: true))
    try checkOldFormat(root.appendingPathComponent("old", isDirectory: true))
    try checkCandidates(root.appendingPathComponent("candidates", isDirectory: true))
    try checkInstallDir(root.appendingPathComponent("installdir", isDirectory: true))
    print("PASS: Steam's libraries, GTA IV's installs and download_depot folders are found in order")
    try checkPick()
    print("PASS: the first usable folder found wins; episodes apart and missing episodes are named")
  }

  // MARK: KeyValues

  private static func checkKeyValues() throws {
    let text = "\u{FEFF}// a comment line\n"
      + "\"Root\"\n{\n"
      + "\t\"quote\"\t\"say \\\"hi\\\"\"  // a comment after a value\n"
      + "\t\"slash\"\t\"C:\\\\Games\\\\Steam\"\n"
      + "\t\"lines\"\t\"a\\nb\\tc\"\n"
      + "\tbare\tvalue\n"
      + "\t\"cond\"\t\"x\" [$WIN32]\n"
      + "\t\"Nested\" { \"inner\" \"1\" \"empty\" { } }\n"
      + "\t\"dup\" \"first\"\n\t\"DUP\" \"second\"\n"
      + "}\n"
    guard let kv = KeyValues.parse(text), let r = kv["root"] else { throw Failure("The KeyValues text parses") }
    try require(r["quote"]?.string == "say \"hi\"", "\\\" is a quote, and a comment after a value is skipped")
    try require(r["slash"]?.string == "C:\\Games\\Steam", "\\\\ is one backslash")
    try require(r["lines"]?.string == "a\nb\tc", "\\n and \\t are a new line and a tab")
    try require(r["bare"]?.string == "value", "Bare keys and values are read")
    try require(r["cond"]?.string == "x", "A condition after a value is skipped")
    try require(r["nested"]?["inner"]?.string == "1", "Blocks nest")
    try require(r["nested"]?["empty"] == .block([]), "An empty block is a block")
    try require(r["dup"]?.string == "first", "Keys are compared ignoring case; the first one counts")
    try require(r.entries.map(\.key) == ["quote", "slash", "lines", "bare", "cond", "Nested", "dup", "DUP"],
                "Every key is kept in order, and nothing comes of the comments or the condition")
  }

  private static func checkMalformedKeyValues() throws {
    for (text, what) in [("\"a\" { \"b\" \"c\"", "an unclosed block"),
                         ("\"a\" { \"b\" \"c", "an unclosed quote in an unclosed block"),
                         ("\"a\" \"b", "an unclosed quote"),
                         ("\"a\" \"b\" }", "a stray closing brace"),
                         ("\"a\"", "a key without a value"),
                         ("\"a\" { \"b\" }", "a key without a value in a block"),
                         ("{ \"a\" \"b\" }", "a block without a key"),
                         ("\"a\" { } \"junk", "an unclosed quote after a whole block")] {
      try require(KeyValues.parse(text) == nil, "Not KeyValues: \(what)")
    }
    // Nesting: as deep as allowed is read; deeper, and far deeper (which
    // would run the reader out of stack), is refused.
    func nested(_ depth: Int) -> String {
      String(repeating: "\"a\" { ", count: depth) + String(repeating: "} ", count: depth)
    }
    try require(KeyValues.parse(nested(KeyValues.maxDepth)) != nil, "Blocks \(KeyValues.maxDepth) deep are read")
    try require(KeyValues.parse(nested(KeyValues.maxDepth + 1)) == nil, "Deeper blocks are refused")
    try require(KeyValues.parse(String(repeating: "\"a\" { ", count: 100_000)) == nil,
                "Blocks nested far too deep are refused")
    try require(KeyValues.parse("") == .block([]), "Empty text is an empty block")
  }

  // MARK: Fixtures

  private static func dir(_ url: URL) throws {
    try FileManager.default.createDirectory(at: url, withIntermediateDirectories: true)
  }

  private static func file(_ url: URL, _ text: String = "") throws {
    try dir(url.deletingLastPathComponent())
    try Data(text.utf8).write(to: url)
  }

  /// A Steam root and its libraryfolders.vdf (new format) listing `entries`.
  private static func vdf(_ entries: [String], at url: URL) throws {
    let body = entries.enumerated().map { "\t\"\($0.offset)\"\n\t{\n\($0.element)\t}\n" }.joined()
    try file(url, "\"libraryfolders\"\n{\n\(body)}\n")
  }

  private static func entry(_ path: String, mounted: String? = nil) -> String {
    let escaped = path.replacingOccurrences(of: "\\", with: "\\\\").replacingOccurrences(of: "\"", with: "\\\"")
    return "\t\t\"path\"\t\t\"\(escaped)\"\n\t\t\"label\"\t\t\"\"\n"
      + (mounted.map { "\t\t\"mounted\"\t\t\"\($0)\"\n" } ?? "")
      + "\t\t\"apps\"\n\t\t{\n\t\t\t\"12210\"\t\t\"16000000000\"\n\t\t}\n"
  }

  private static func acf(installdir: String) -> String {
    "\"AppState\"\n{\n\t\"appid\"\t\t\"12210\"\n\t\"name\"\t\t\"Grand Theft Auto IV: The Complete Edition\"\n"
      + "\t\"installdir\"\t\t\"\(installdir)\"\n\t\"InstalledDepots\"\n\t{\n\t\t\"12211\"\n\t\t{\n"
      + "\t\t\t\"manifest\"\t\t\"1\"\n\t\t}\n\t}\n}\n"
  }

  private static func paths(_ urls: [URL]) -> [String] { urls.map { $0.standardized.path } }

  // MARK: Libraries

  private static func checkNothingInstalled(_ root: URL) throws {
    try dir(root.appendingPathComponent("steamapps/common/Some Other Game"))
    try vdf([entry(root.path)], at: root.appendingPathComponent("steamapps/libraryfolders.vdf"))
    // A manifest of another app and a content folder without the game's
    // depots are not GTA IV.
    try file(root.appendingPathComponent("steamapps/appmanifest_274170.acf"), acf(installdir: "Some Other Game"))
    try dir(root.appendingPathComponent("steamapps/content/app_12210/depot_99999"))
    try require(paths(SteamLibrary.libraries(root: root)) == [root.standardized.path],
                "The root is listed once even when its libraryfolders.vdf names it")
    try require(SteamLibrary.candidates(root: root).isEmpty, "Without GTA IV nothing is found")
    let missing = root.appendingPathComponent("no Steam here")
    try require(paths(SteamLibrary.libraries(root: missing)) == [missing.standardized.path],
                "A root without libraryfolders.vdf is the one library")
    try require(SteamLibrary.candidates(root: missing).isEmpty, "Without Steam nothing is found")
  }

  private static func checkLibraries(_ base: URL) throws {
    let root = base.appendingPathComponent("Steam", isDirectory: true)
    let quoted = base.appendingPathComponent("My \"Games\" \\ Library", isDirectory: true)
    let unmounted = base.appendingPathComponent("Unmounted", isDirectory: true)
    let mounted = base.appendingPathComponent("Mounted", isDirectory: true)
    let fromConfig = base.appendingPathComponent("Config Only", isDirectory: true)
    let gone = base.appendingPathComponent("Volume Not Plugged In", isDirectory: true)
    for folder in [root, quoted, unmounted, mounted, fromConfig] { try dir(folder) }
    // A library listed by a link to its folder; and a link to nothing.
    let linked = base.appendingPathComponent("Linked Library", isDirectory: true)
    let broken = base.appendingPathComponent("Broken Link", isDirectory: true)
    try dir(base.appendingPathComponent("Elsewhere/Library"))
    try FileManager.default.createSymbolicLink(at: linked,
                                               withDestinationURL: base.appendingPathComponent("Elsewhere/Library"))
    try FileManager.default.createSymbolicLink(at: broken, withDestinationURL: gone)
    try vdf([entry(root.path), entry(gone.path), entry(quoted.path), entry(unmounted.path, mounted: "0"),
             entry(mounted.path, mounted: "1"), entry("relative/SteamLibrary")],
            at: root.appendingPathComponent("steamapps/libraryfolders.vdf"))
    try vdf([entry(quoted.path), entry(fromConfig.path), entry(linked.path), entry(broken.path)],
            at: root.appendingPathComponent("config/libraryfolders.vdf"))
    let found = paths(SteamLibrary.libraries(root: root))
    try require(found == paths([root, quoted, mounted, fromConfig, linked]),
                "The root, an escaped path, a mounted one, one only in config/ and a linked one, "
                  + "each once, in order: \(found)")
    try require(!found.contains(unmounted.standardized.path), "\"mounted\" \"0\" is not a library")
    try require(!found.contains(gone.standardized.path), "A library whose folder is not there is skipped")
  }

  private static func checkOldFormat(_ base: URL) throws {
    let root = base.appendingPathComponent("Steam", isDirectory: true)
    let library = base.appendingPathComponent("Old Library", isDirectory: true)
    let stats = base.appendingPathComponent("1234", isDirectory: true)
    for folder in [root, library, stats] { try dir(folder) }
    // ContentStatsID is a number beside the libraries; give it a value that
    // is also a real folder, so only its key tells it apart.
    try file(root.appendingPathComponent("steamapps/libraryfolders.vdf"),
             "\"LibraryFolders\"\n{\n\t\"TimeNextStatsReport\"\t\t\"\(stats.path)\"\n"
               + "\t\"ContentStatsID\"\t\t\"\(stats.path)\"\n\t\"1\"\t\t\"\(library.path)\"\n}\n")
    let found = paths(SteamLibrary.libraries(root: root))
    try require(found == paths([root, library]), "The old format's numbered paths are libraries: \(found)")
  }

  // MARK: Candidates

  private static func checkCandidates(_ base: URL) throws {
    let root = base.appendingPathComponent("Steam", isDirectory: true)
    let external = base.appendingPathComponent("SteamLibrary", isDirectory: true)
    let other = base.appendingPathComponent("Other Library", isDirectory: true)
    let gone = base.appendingPathComponent("Moved Library", isDirectory: true)
    for library in [external, other, gone] { try dir(library) }
    try vdf([entry(root.path), entry(external.path), entry(other.path), entry(gone.path)],
            at: root.appendingPathComponent("steamapps/libraryfolders.vdf"))
    // Each install's folder, as its manifest names it (the game itself may be
    // in its GTAIV subfolder: the game's check looks there).
    let installed = external.appendingPathComponent("steamapps/common/Grand Theft Auto IV", isDirectory: true)
    try file(external.appendingPathComponent("steamapps/appmanifest_12210.acf"),
             acf(installdir: "Grand Theft Auto IV"))
    try file(installed.appendingPathComponent("GTAIV/GTAIV.exe"))
    let otherGame = other.appendingPathComponent("steamapps/common/GTA4", isDirectory: true)
    try file(other.appendingPathComponent("steamapps/appmanifest_12210.acf"), acf(installdir: "GTA4"))
    try file(otherGame.appendingPathComponent("GTAIV.exe"))
    // A manifest whose folder is not there.
    try file(gone.appendingPathComponent("steamapps/appmanifest_12210.acf"), acf(installdir: "Grand Theft Auto IV"))
    // download_depot under the root and under the client's own folder.
    let content = root.appendingPathComponent("steamapps/content/app_12210", isDirectory: true)
    let bundle = SteamLibrary.bundleFolder(root: root)
    let bundleContent = bundle.appendingPathComponent("steamapps/content/app_12210", isDirectory: true)
    try file(content.appendingPathComponent("depot_12211/GTAIV/GTAIV.exe"))
    try file(bundleContent.appendingPathComponent("depot_12211/GTAIV.exe"))
    try dir(content.appendingPathComponent("depot_12212/GTAIV/TLAD"))
    try dir(content.appendingPathComponent("depot_12212/GTAIV/TBoGT"))
    // Only TLAD: not the episodes.
    try dir(bundleContent.appendingPathComponent("depot_12212/TLAD"))
    // Links are followed: episodes linked from elsewhere count.
    let linked = base.appendingPathComponent("Linked Episodes", isDirectory: true)
    try dir(linked.appendingPathComponent("TLAD"))
    try dir(linked.appendingPathComponent("TBoGT"))
    let linkedDepot = bundleContent.appendingPathComponent("depot_12212/GTAIV", isDirectory: true)
    try dir(linkedDepot)
    for name in GameInput.episodeFolders {
      try FileManager.default.createSymbolicLink(at: linkedDepot.appendingPathComponent(name),
                                                 withDestinationURL: linked.appendingPathComponent(name))
    }
    // Another app's depot is not GTA IV.
    try file(root.appendingPathComponent("steamapps/content/app_12220/depot_12211/GTAIV.exe"))

    let found = SteamLibrary.candidates(root: root)
    let want: [(URL, URL, SteamLibrary.Candidate.Kind)] = [
      (installed, external, .installed),
      (otherGame, other, .installed),
      (content.appendingPathComponent("depot_12211"), root, .baseDepot),
      (bundleContent.appendingPathComponent("depot_12211"), bundle, .baseDepot),
      (content.appendingPathComponent("depot_12212/GTAIV"), root, .episodesDepot),
      (linkedDepot, bundle, .episodesDepot),
    ]
    let got = found.map { ($0.folder.standardized.path, $0.source.standardized.path, $0.kind) }
    try require(got.count == want.count && zip(got, want).allSatisfy {
      $0.0 == $1.0.standardized.path && $0.1 == $1.1.standardized.path && $0.2 == $1.2
    }, "Installs, then base game depots, then episodes, each with where it was found:\n\(got)")
    try require(!got.contains { $0.0.hasPrefix(gone.standardized.path) }, "An install whose folder is gone is skipped")
    try require(!got.contains { $0.0.contains("app_12220") }, "Only app 12210's depots count")
  }

  private static func checkInstallDir(_ base: URL) throws {
    let root = base.appendingPathComponent("Steam", isDirectory: true)
    // An installdir that leaves common/ is not followed.
    try dir(root.appendingPathComponent("steamapps/common"))
    try file(root.appendingPathComponent("steamapps/appmanifest_12210.acf"), acf(installdir: "../outside"))
    try file(root.appendingPathComponent("steamapps/outside/GTAIV.exe"))
    try require(SteamLibrary.candidates(root: root).isEmpty, "An installdir with a separator is refused")
    // A manifest without an installdir: nothing is guessed.
    try file(root.appendingPathComponent("steamapps/appmanifest_12210.acf"),
             "\"AppState\"\n{\n\t\"appid\"\t\t\"12210\"\n}\n")
    try file(root.appendingPathComponent("steamapps/common/Grand Theft Auto IV/GTAIV.exe"))
    try require(SteamLibrary.candidates(root: root).isEmpty, "Without an installdir no folder is guessed")
    // The same folder with the manifest's installdir is found: the case above
    // fails for the reason it names.
    try file(root.appendingPathComponent("steamapps/appmanifest_12210.acf"), acf(installdir: "Grand Theft Auto IV"))
    try require(SteamLibrary.candidates(root: root).map(\.kind) == [.installed],
                "With its installdir the same folder is found")
    // No manifest at all: Steam's default folder name is tried, and only it.
    let bare = base.appendingPathComponent("No Manifest", isDirectory: true)
    try file(bare.appendingPathComponent("steamapps/common/Grand Theft Auto IV/GTAIV/GTAIV.exe"))
    try file(bare.appendingPathComponent("steamapps/common/GTA4/GTAIV.exe"))
    let found = SteamLibrary.candidates(root: bare)
    try require(found.map(\.folder.standardized.path)
                  == [bare.appendingPathComponent("steamapps/common/Grand Theft Auto IV").standardized.path]
                  && found.map(\.kind) == [.installed],
                "Without a manifest the default folder is found: \(found)")
  }

  // MARK: The choice

  private static func checkPick() throws {
    typealias C = SteamLibrary.Candidate
    let root = URL(fileURLWithPath: "/Steam", isDirectory: true)
    let bundle = SteamLibrary.bundleFolder(root: root)
    let installed = C(folder: URL(fileURLWithPath: "/Lib/steamapps/common/Grand Theft Auto IV"),
                      source: URL(fileURLWithPath: "/Lib"), kind: .installed)
    let base = C(folder: URL(fileURLWithPath: "/Steam/steamapps/content/app_12210/depot_12211"),
                 source: root, kind: .baseDepot)
    let bundleBase = C(folder: bundle.appendingPathComponent("steamapps/content/app_12210/depot_12211"),
                       source: bundle, kind: .baseDepot)
    let episodes = C(folder: URL(fileURLWithPath: "/Steam/steamapps/content/app_12210/depot_12212/GTAIV"),
                     source: root, kind: .episodesDepot)
    let all = [installed, base, bundleBase, episodes]
    // The game's check settles on the GTAIV subfolder.
    func game(_ c: C) -> GameInput { GameInput(folder: c.folder.appendingPathComponent("GTAIV"), needsPatch: true) }
    func missing(_ c: C) -> MissingEpisode {
      MissingEpisode(folder: c.folder.appendingPathComponent("GTAIV"), name: "TLAD")
    }

    /// The pick, and the folders it inspected, with `verdicts` by folder
    /// (any other: unusable).
    func run(_ candidates: [C], _ verdicts: [URL: GamePick.Verdict]) -> (GamePick, [URL]) {
      var asked: [URL] = []
      let pick = GamePick.pick(candidates) {
        asked.append($0)
        return verdicts[$0] ?? .unusable
      }
      return (pick, asked)
    }

    // The first usable candidate, in order, as its check read it; an
    // episodes' folder is never a game folder.
    var (pick, asked) = run(all, [base.folder: .usable(game(base)), bundleBase.folder: .usable(game(bundleBase)),
                                  episodes.folder: .usable(game(episodes))])
    try require(pick == .found(base, game(base)), "The first usable candidate is taken, its inspected folder used")
    try require(asked == [installed.folder, base.folder], "Candidates are tried in order until one is usable")
    (pick, _) = run([episodes], [episodes.folder: .usable(game(episodes))])
    try require(pick == .none, "The episodes' folder alone is not a game")

    // The base game depot without its episodes, and the episodes beside it.
    (pick, asked) = run(all, [base.folder: .missingEpisodes(missing(base))])
    try require(pick == .episodesApart(base, folder: missing(base).folder, episodes: episodes.folder),
                "Episodes in their own depot folder beside the base game are named: \(pick)")
    try require(asked == [installed.folder, base.folder, bundleBase.folder],
                "A usable folder later on is still looked for")
    (pick, _) = run(all, [base.folder: .missingEpisodes(missing(base)), bundleBase.folder: .usable(game(bundleBase))])
    try require(pick == .found(bundleBase, game(bundleBase)), "A usable folder wins over episodes apart")
    // Episodes apart win over a Complete Edition without them that came first.
    (pick, _) = run(all, [installed.folder: .missingEpisodes(missing(installed)),
                          base.folder: .missingEpisodes(missing(base))])
    try require(pick == .episodesApart(base, folder: missing(base).folder, episodes: episodes.folder),
                "Episodes apart are named before episodes missing: \(pick)")
    // Not beside it: the episodes under the other content folder. The game
    // is still named, without its episodes.
    (pick, _) = run([bundleBase, episodes], [bundleBase.folder: .missingEpisodes(missing(bundleBase))])
    try require(pick == .missingEpisodes(bundleBase, missing(bundleBase)),
                "Episodes under another folder are not paired: \(pick)")
    // A Steam install without episodes is not paired with download_depot's,
    // even in the same Steam folder.
    let rootInstall = C(folder: URL(fileURLWithPath: "/Steam/steamapps/common/Grand Theft Auto IV"),
                        source: root, kind: .installed)
    (pick, _) = run([rootInstall, episodes], [rootInstall.folder: .missingEpisodes(missing(rootInstall))])
    try require(pick == .missingEpisodes(rootInstall, missing(rootInstall)),
                "Only download_depot's base game is paired with its episodes: \(pick)")
    (pick, _) = run(all, [:])
    try require(pick == .none, "Nothing usable: no pick")
    (pick, _) = run([], [:])
    try require(pick == .none, "Nothing found: no pick")

    // What the card says: the place, the folders, the home folder as ~.
    let home = FileManager.default.homeDirectoryForCurrentUser
    let steamGame = home.appendingPathComponent("Library/Application Support/Steam/steamapps/common/GTAIV")
    let found = GamePick.foundText(installed, version: "Complete Edition", folder: steamGame)
    try require(found == "Found in Steam: Complete Edition at "
                  + "~/Library/Application Support/Steam/steamapps/common/GTAIV",
                "A Steam install is named with its folder, the home folder as ~: \(found)")
    try require(!found.contains(home.path), "The home folder's own path is not shown")
    try require(GamePick.foundText(base, version: "Complete Edition", folder: base.folder)
                  == "Found in Steam's downloads: Complete Edition at \(base.folder.path)",
                "A depot folder is named as Steam's download")
    let apart = GamePick.episodesApartText(folder: base.folder, episodes: episodes.folder)
    try require(apart.contains(base.folder.path) && apart.contains(episodes.folder.path)
                  && apart.contains("TLAD") && apart.contains("TBoGT") && apart.contains("Choose…"),
                "Episodes apart: both folders, the episodes' folder names and the button are given")
    let without = GamePick.missingEpisodesText(base, missing(base))
    try require(without.contains(missing(base).folder.path) && without.hasSuffix(missing(base).localizedDescription),
                "Episodes missing: the folder found and what it is missing: \(without)")
  }

  private static func require(_ condition: @autoclosure () throws -> Bool, _ message: String) throws {
    guard try condition() else { throw Failure(message) }
  }
}
