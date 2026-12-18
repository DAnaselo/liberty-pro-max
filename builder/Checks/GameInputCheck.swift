// Exercise both inputs without publishing an app or editing a game install.

import Foundation

@main
struct GameInputCheck {
  static func main() async throws {
    let paths = CommandLine.arguments.dropFirst().map { URL(fileURLWithPath: $0) }
    guard paths.count <= 2 else {
      throw Failure("Pass the Patch 8 installer and, if available, a Complete Edition folder.")
    }
    let fm = FileManager.default
    let root = fm.temporaryDirectory.appendingPathComponent(UUID().uuidString)
    try fm.createDirectory(at: root, withIntermediateDirectories: false)
    defer { try? fm.removeItem(at: root) }
    let game = root.appendingPathComponent("GTAIV")
    let staged = root.appendingPathComponent("staged")
    try fm.createDirectory(at: staged, withIntermediateDirectories: false)
    for name in ["pc", "common", "TLAD", "TBoGT"] {
      try fm.createDirectory(at: game.appendingPathComponent(name),
                             withIntermediateDirectories: true)
    }
    let executable = game.appendingPathComponent("GTAIV.exe")
    try checkVersionResource(executable)
    let input = try GameInput.inspect(root)
    try require(input.needsPatch, "Complete Edition requires Patch 8")
    try checkVerdict(root, game: game, empty: staged)
    try await checkFindGame(in: root)
    print("PASS: malformed executables rejected and Complete Edition version read from PE resources")
    try checkBundledExecutable(input, in: root)
    print("PASS: a Complete Edition app carries the build's executable; other apps carry none")
    guard let patch = paths.first else {
      try require(GameInput.extractor == nil, "The check uses no system copy of 7-Zip")
      return
    }
    let resources = Bundle.main.bundleURL.appendingPathComponent("Contents/Resources")
    try require(GameInput.extractor == resources.appendingPathComponent("7zz").path,
                "Patch 8 uses the bundled 7-Zip")
    if paths.count == 2 {
      let selected = try GameInput.inspect(paths[1])
      let selectedExe = selected.folder.appendingPathComponent("GTAIV.exe")
      guard selected.needsPatch, let version = try WindowsFileVersion.read(selectedExe) else {
        throw Failure("Choose a Complete Edition folder with GTAIV.exe 1.2.0.x.")
      }
      print("Selected GTAIV.exe file version: \(version)")
    }
    let completeEdition = try Data(contentsOf: executable)
    try await rejectPatch(nil, input: input, staging: staged,
                          message: "Choose Rockstar's Patch 8 installer.")
    try await rejectPatch(executable, input: input, staging: staged,
                          message: "Choose the GTA IV Patch 8 installer")
    let extracted = try await input.executable(patch: patch, staging: staged)
    try require(extracted == staged.appendingPathComponent("GTAIV.exe"),
                "The build uses a staged copy")
    try require(Data(contentsOf: executable) == completeEdition,
                "The Complete Edition executable stays intact")
    let app = root.appendingPathComponent("Patched.app")
    let carried = try input.bundleExecutable(extracted, into: app)
    try require(try carried.map { try FileDigest.sha256($0, size: Kit.exeSize) } == Kit.exeSHA256,
                "The app carries GTAIV.exe 1.0.8.0 from Patch 8")
    try require(Data(contentsOf: executable) == completeEdition,
                "The Complete Edition executable stays intact after the app is put together")

    try fm.removeItem(at: executable)
    try fm.copyItem(at: extracted, to: executable)
    let stock = try GameInput.inspect(executable)
    try require(!stock.needsPatch, "Stock 1.0.8.0 needs no installer")
    let original = try await stock.executable(patch: nil, staging: staged)
    try require(original.path == executable.path, "The stock path is used")
    try await rejectChangedInstaller(patch, input: input, root: root)
    print("PASS: Complete Edition, verified Patch 8, and stock 1.0.8.0")
  }

  /// How a found folder is judged: usable, a Complete Edition without an
  /// episode (the folder named), or neither.
  private static func checkVerdict(_ root: URL, game: URL, empty: URL) throws {
    guard case .usable(let input) = GamePick.verdict(root), input.folder.path == game.path, input.needsPatch else {
      throw Failure("A Complete Edition with its episodes is usable, in its GTAIV subfolder")
    }
    let episode = game.appendingPathComponent("TBoGT")
    try FileManager.default.removeItem(at: episode)
    defer { try? FileManager.default.createDirectory(at: episode, withIntermediateDirectories: false) }
    guard case .missingEpisodes(let without) = GamePick.verdict(root), without.folder.path == game.path,
          without.name == "TBoGT" else {
      throw Failure("A Complete Edition without TBoGT is missing episodes")
    }
    do {
      _ = try GameInput.inspect(root)
      throw Failure("A Complete Edition without TBoGT was accepted")
    } catch let missing as MissingEpisode {
      try require(missing.name == "TBoGT" && missing.localizedDescription.contains("TBoGT"),
                  "The player is told which episode is missing")
    }
    try require(GamePick.verdict(empty) == .unusable, "A folder without GTAIV.exe is not usable")
  }

  /// Opened once from the test; a search waits on it.
  private final class Gate: @unchecked Sendable {
    private let condition = NSCondition()
    private var opened = false
    private var entered = false
    var hasEntered: Bool { condition.lock(); defer { condition.unlock() }; return entered }
    func enter() {
      condition.lock()
      entered = true
      while !opened { condition.wait() }
      condition.unlock()
    }
    func open() {
      condition.lock()
      opened = true
      condition.broadcast()
      condition.unlock()
    }
  }

  /// What the window's first card shows after the Builder's own start
  /// (Engine.startGame, as the window runs it) with a made-up Steam folder,
  /// and that only the player's choice is remembered (here in memory, not
  /// in the preferences).
  @MainActor
  private static func checkFindGame(in root: URL) async throws {
    let fm = FileManager.default
    var folders: [String] = []
    func remembered() -> String? { folders.last }

    // download_depot's Complete Edition, its episodes linked in from
    // elsewhere in the episodes' depot folder beside it.
    let steam = root.appendingPathComponent("Steam", isDirectory: true)
    let content = steam.appendingPathComponent("steamapps/content/app_12210", isDirectory: true)
    let base = content.appendingPathComponent("depot_12211/GTAIV", isDirectory: true)
    let episodes = content.appendingPathComponent("depot_12212/GTAIV", isDirectory: true)
    let elsewhere = root.appendingPathComponent("Episodes elsewhere", isDirectory: true)
    for name in ["pc", "common"] {
      try fm.createDirectory(at: base.appendingPathComponent(name), withIntermediateDirectories: true)
    }
    try versionFixture().write(to: base.appendingPathComponent("GTAIV.exe"))
    try fm.createDirectory(at: episodes, withIntermediateDirectories: true)
    for name in GameInput.episodeFolders {
      try fm.createDirectory(at: elsewhere.appendingPathComponent(name), withIntermediateDirectories: true)
      try fm.createSymbolicLink(at: episodes.appendingPathComponent(name),
                                withDestinationURL: elsewhere.appendingPathComponent(name))
    }
    let baseDepot = SteamLibrary.Candidate(folder: content.appendingPathComponent("depot_12211"), source: steam,
                                           kind: .baseDepot)

    let engine = Engine(loadSavedGame: false) { folders.append($0) }
    // The tools ready, so only the game can keep the build from starting.
    engine.tools = .ok("Command Line Tools ready")
    /// Whether the build could start were the game card ready: the check
    /// below that it cannot start is about the game alone.
    func buildableWithGame() -> Bool {
      let card = engine.game
      engine.game = .ok("ready")
      defer { engine.game = card }
      return engine.canBuild
    }
    await engine.startGame(saved: nil, steamRoot: steam)
    try require(engine.game == .bad(GamePick.episodesApartText(folder: base, episodes: episodes)),
                "The first card names the game's and the episodes' folders: \(engine.game)")
    try require(engine.foundGame?.path == base.path && engine.foundEpisodes?.path == episodes.path,
                "Both folders can be shown in Finder")
    try require(!engine.canBuild && buildableWithGame(), "Episodes apart: the build cannot start")

    // The saved folder is used even when it is gone; Steam is not searched.
    let gone = root.appendingPathComponent("Gone", isDirectory: true)
    await engine.startGame(saved: gone, steamRoot: steam)
    try require(engine.game == .bad("Choose the GTA IV folder that contains GTAIV.exe."),
                "A saved folder wins over Steam's: \(engine.game)")
    try require(engine.foundGame == nil && engine.foundEpisodes == nil, "Nothing found is offered then")

    // Without the episodes' folder beside it, the game found is named with
    // what it is missing.
    let lone = root.appendingPathComponent("Lone Steam", isDirectory: true)
    let loneContent = lone.appendingPathComponent("steamapps/content/app_12210", isDirectory: true)
    try fm.createDirectory(at: loneContent, withIntermediateDirectories: true)
    try fm.createSymbolicLink(at: loneContent.appendingPathComponent("depot_12211"),
                              withDestinationURL: content.appendingPathComponent("depot_12211"))
    await engine.startGame(saved: nil, steamRoot: lone)
    let loneGame = loneContent.appendingPathComponent("depot_12211/GTAIV")
    try require(engine.game == .bad("Found in Steam's downloads: Complete Edition at \(loneGame.path). "
                                      + "The Complete Edition folder is missing TLAD."),
                "A Complete Edition without its episodes is named: \(engine.game)")
    try require(engine.foundGame?.path == loneGame.path && engine.foundEpisodes == nil,
                "The game found can be shown in Finder")
    try require(!engine.canBuild && buildableWithGame(), "Episodes missing: the build cannot start")
    // The same folder picked by hand: the same refusal.
    await engine.setGame(loneGame)
    try require(engine.game == .bad("The Complete Edition folder is missing TLAD.") && !engine.canBuild
                  && buildableWithGame(), "A folder picked by hand without TLAD cannot be built either")

    // With the episodes copied in, the game is found and used, and it is not
    // remembered as the player's choice.
    for name in GameInput.episodeFolders {
      try fm.createDirectory(at: base.appendingPathComponent(name), withIntermediateDirectories: false)
    }
    await engine.startGame(saved: nil, steamRoot: steam)
    try require(engine.game == .ok("Found in Steam's downloads: Complete Edition at \(base.path)") && engine.needsPatch,
                "The found Complete Edition is the game: \(engine.game)")
    try require(remembered() == nil, "A found folder is not remembered as the player's choice")
    try require(engine.foundGame == nil && engine.foundEpisodes == nil, "A usable game offers no folders")
    // The player's own choice is remembered (the check above can fail).
    await engine.setGame(base)
    try require(engine.game == .ok("Complete Edition at \(base.path)") && remembered() == base.path,
                "The player's choice is remembered")

    // A folder picked while a search runs wins over what the search finds.
    let picking = Engine(loadSavedGame: false) { folders.append($0) }
    let gate = Gate()
    let other = GameInput(folder: root.appendingPathComponent("Found Meanwhile"), needsPatch: false)
    let search = Task { @MainActor in
      await picking.findGame {
        gate.enter()
        return .found(baseDepot, other)
      }
    }
    while !gate.hasEntered { try await Task.sleep(nanoseconds: 1_000_000) }
    try require(picking.game == .busy("Looking for GTA IV in Steam…"), "The search is under way")
    await picking.setGame(base)
    gate.open()
    await search.value
    try require(picking.game == .ok("Complete Edition at \(base.path)"),
                "The folder picked during the search stays: \(picking.game)")
    print("PASS: the Builder's start shows a found game, episodes apart or missing, the player's choice first")
  }

  /// Stand-ins for the kit's app, the linked game and the extracted
  /// executable: each is told apart by its bytes.
  private static func checkBundledExecutable(_ input: GameInput, in root: URL) throws {
    let fm = FileManager.default
    let own = input.folder.appendingPathComponent("GTAIV.exe")
    let ownBytes = try Data(contentsOf: own)
    let extracted = root.appendingPathComponent("extracted.exe")
    let first = Data("first build".utf8)
    try first.write(to: extracted)
    try fm.setAttributes([.posixPermissions: 0o600], ofItemAtPath: extracted.path)
    try require(first != ownBytes, "The stand-in differs from the folder's executable")

    let template = root.appendingPathComponent("Template.app")
    try fm.createDirectory(at: template.appendingPathComponent("Contents/MacOS"),
                           withIntermediateDirectories: true)
    let plist = Data("template".utf8)
    try plist.write(to: template.appendingPathComponent("Contents/Info.plist"))
    let binary = root.appendingPathComponent("linked-game")
    let linked = Data("linked game".utf8)
    try linked.write(to: binary)
    let fusion = root.appendingPathComponent("fusion")
    try fm.createDirectory(at: fusion, withIntermediateDirectories: false)
    try Data("fix".utf8).write(to: fusion.appendingPathComponent("data"))

    // The app as the build puts it together, from a Complete Edition folder.
    let app = root.appendingPathComponent("Built.app")
    let carried = app.appendingPathComponent("Contents/Resources/game/GTAIV.exe")
    try Engine.assembleApp(at: app, template: template, binary: binary, fusionData: fusion,
                           input: input, executable: extracted)
    try require(Data(contentsOf: app.appendingPathComponent("Contents/Info.plist")) == plist
                  && Data(contentsOf: app.appendingPathComponent("Contents/MacOS/gtaiv")) == linked,
                "The app is the kit's bundle with the linked game")
    try require(fm.fileExists(
                  atPath: app.appendingPathComponent("Contents/Resources/fusionfix/data").path),
                "The FusionFix data goes into the app")
    try require(Data(contentsOf: carried) == first,
                "The app's executable is the extracted one, byte for byte")
    let mode = try fm.attributesOfItem(atPath: carried.path)[.posixPermissions] as? Int
    try require(mode == 0o644, "Every user of the Mac can read the app's executable")

    // A build that finds an earlier one's app in its work folder starts anew.
    let second = Data("second build, longer".utf8)
    try second.write(to: extracted)
    try Engine.assembleApp(at: app, template: template, binary: binary, fusionData: nil,
                           input: input, executable: extracted)
    try require(Data(contentsOf: carried) == second, "A later build carries its own executable")
    try require(Data(contentsOf: own) == ownBytes,
                "The Complete Edition executable stays intact")

    // From a folder with GTAIV.exe 1.0.8.0, over that same app: no copy left.
    let stock = GameInput(folder: input.folder, needsPatch: false)
    try Engine.assembleApp(at: app, template: template, binary: binary, fusionData: nil,
                           input: stock, executable: own)
    try require(Data(contentsOf: app.appendingPathComponent("Contents/MacOS/gtaiv")) == linked,
                "The app from GTAIV.exe 1.0.8.0 has the linked game")
    try require(try fm.contentsOfDirectory(atPath: app.appendingPathComponent("Contents").path)
                  .sorted() == ["Info.plist", "MacOS"],
                "Nothing is added to an app built from GTAIV.exe 1.0.8.0")
    try require(Data(contentsOf: own) == ownBytes, "The game folder's executable stays intact")

    // The copy alone: where it goes, and none for GTAIV.exe 1.0.8.0.
    let bare = root.appendingPathComponent("Bare.app")
    try require(try input.bundleExecutable(extracted, into: bare)
                  == bare.appendingPathComponent("Contents/Resources/game/GTAIV.exe"),
                "The executable goes to Contents/Resources/game")
    let plain = root.appendingPathComponent("Plain.app")
    try fm.createDirectory(at: plain, withIntermediateDirectories: false)
    try require(try stock.bundleExecutable(own, into: plain) == nil,
                "A folder with GTAIV.exe 1.0.8.0 needs no copy")
    try require(try fm.contentsOfDirectory(atPath: plain.path).isEmpty,
                "Nothing is added without a copy")
  }

  private static func checkVersionResource(_ executable: URL) throws {
    // The former byte search accepted this file even though it has no PE header.
    let signatureOnly = Data([0x4d, 0x5a, 0xbd, 4, 0xef, 0xfe, 0, 0, 1, 0,
                              2, 0, 1, 0, 59, 0, 0, 0])
    let valid = versionFixture()
    var badDirectory = valid
    badDirectory[0x214] = 0xff
    var badRVA = valid
    badRVA[0x24b] = 0xff
    var unsupportedVersion = valid
    unsupportedVersion[0x290] = 3
    for invalid in [signatureOnly, Data(valid.prefix(0x2b0)), badDirectory, badRVA,
                    unsupportedVersion] {
      try invalid.write(to: executable)
      do {
        _ = try GameInput.inspect(executable)
      } catch let failure as Failure {
        try require(failure.localizedDescription.hasPrefix("Choose a Complete Edition install"),
                    "Rejected an invalid or unsupported executable")
        continue
      }
      throw Failure("The Builder accepted an invalid or unsupported executable.")
    }
    try valid.write(to: executable)
    try require(try WindowsFileVersion.read(executable)?.description == "1.2.0.59",
                "Use the file version, even when the product version differs")
  }

  private static func versionFixture() -> Data {
    var image = Data(count: 0x400)
    func write(_ offset: Int, _ value: UInt32) {
      for byte in 0..<4 {
        image[offset + byte] = UInt8(truncatingIfNeeded: value >> (byte * 8))
      }
    }

    // DOS header, x86 COFF header, and PE32 optional header.
    write(0, 0x5a4d)
    write(0x3c, 0x80)
    write(0x80, 0x00004550)
    write(0x84, 0x0001014c)  // One section, x86.
    write(0x94, 0xe0)
    write(0x98, 0x010b)
    write(0xf4, 16)
    write(0x108, 0x2000)
    write(0x10c, 0x200)

    // The resource section maps RVA 0x2000 to file offset 0x200.
    write(0x180, 0x200)
    write(0x184, 0x2000)
    write(0x188, 0x200)
    write(0x18c, 0x200)

    // Type, resource ID, language, and the resource data entry.
    write(0x20c, 0x00010000)
    write(0x210, 16)
    write(0x214, 0x80000018)
    write(0x224, 0x00010000)
    write(0x228, 1)
    write(0x22c, 0x80000030)
    write(0x23c, 0x00010000)
    write(0x240, 0x0409)
    write(0x244, 0x48)
    write(0x248, 0x2060)
    write(0x24c, 92)

    // VS_VERSION_INFO with file version 1.2.0.59 and product version 1.0.8.0.
    write(0x260, 0x0034005c)
    let key: [UInt8] = "VS_VERSION_INFO".utf8.flatMap { [$0, 0] }
    image.replaceSubrange(0x266..<(0x266 + key.count), with: key)
    write(0x288, 0xfeef04bd)
    write(0x28c, 0x00010000)
    write(0x290, 0x00010002)
    write(0x294, 59)
    write(0x298, 0x00010000)
    write(0x29c, 0x00080000)
    return image
  }

  private static func rejectChangedInstaller(_ patch: URL, input: GameInput,
                                             root: URL) async throws {
    let fm = FileManager.default
    let changed = root.appendingPathComponent("changed.exe")
    try fm.copyItem(at: patch, to: changed)
    let handle = try FileHandle(forWritingTo: changed)
    defer { try? handle.close() }
    try handle.write(contentsOf: Data([0]))
    let staged = root.appendingPathComponent("changed-staging")
    try fm.createDirectory(at: staged, withIntermediateDirectories: false)
    try await rejectPatch(changed, input: input, staging: staged,
                          message: "Choose the GTA IV Patch 8 installer")
    try require(!fm.fileExists(atPath: staged.appendingPathComponent("GTAIV.exe").path),
                "The Builder rejected the installer before extraction")
  }

  private static func rejectPatch(_ patch: URL?, input: GameInput,
                                  staging: URL, message: String) async throws {
    do {
      _ = try await input.executable(patch: patch, staging: staging)
    } catch {
      try require(error.localizedDescription.hasPrefix(message), message)
      return
    }
    throw Failure("The Builder accepted a missing or invalid patch.")
  }

  private static func require(_ condition: @autoclosure () throws -> Bool,
                              _ message: String) throws {
    guard try condition() else { throw Failure(message) }
  }
}
