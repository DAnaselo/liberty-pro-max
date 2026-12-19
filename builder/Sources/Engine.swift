// What the Builder does: checks the game and the developer tools, then
// translates the player's GTAIV.exe, compiles and links it with the kit and
// puts Liberty Pro Max.app in Applications.

import AppKit
import Foundation

enum Check: Equatable {
  case none, busy(String), ok(String), bad(String)
  var isBusy: Bool { if case .busy = self { return true } else { return false } }
}

struct Failure: LocalizedError {
  let errorDescription: String?
  init(_ s: String) { errorDescription = s }
}

/// Which developer tools the build uses, and what to tell a player who has
/// none that are new enough.
enum ToolsAdvice {
  static let commandLineTools = "/Library/Developer/CommandLineTools"

  /// The first Xcode with each Apple clang major version, as Apple's release
  /// notes give the compiler of every Xcode (https://xcodereleases.com lists
  /// them). A clang that is not listed here is named without an Xcode version.
  static let firstXcode = [17: "16.3"]

  enum Choice: Equatable {
    /// Build with this developer directory; `passedOld`: the selected one
    /// was too old and is another.
    case use(String, passedOld: Bool)
    /// No developer directory has a compiler.
    case missing
    /// None is new enough; `offerInstall`: the Command Line Tools are not
    /// there, so installing them can help.
    case outdated(String, offerInstall: Bool)
  }

  /// What a check of the tools leaves behind: the developer directory of
  /// the build, whether the installer cannot help, and the card.
  struct State: Equatable {
    let developerDir: String?
    let toolsOutdated: Bool
    let card: Check
  }

  /// Whether a developer directory is inside an app bundle: Xcode, under
  /// any name. The Command Line Tools are not.
  static func isXcode(developerDir: String) -> Bool {
    guard developerDir.hasPrefix("/") else { return false }
    return URL(fileURLWithPath: developerDir).resolvingSymlinksInPath().pathComponents.contains {
      $0.count > 4 && $0.lowercased().hasSuffix(".app")
    }
  }

  /// The major version in what `clang++ --version` prints, or 0.
  static func clangMajor(_ version: String) -> Int {
    guard let found = version.range(of: #"clang version \d+"#, options: .regularExpression) else { return 0 }
    return Int(version[found].split(separator: " ").last ?? "") ?? 0
  }

  /// The selected developer directory (`xcode-select -p`) when its compiler
  /// is new enough, or else the Command Line Tools when theirs is. `clang`
  /// gives a directory's clang major version (0: not known, nil: it has no
  /// compiler) and is asked only about directories that exist: running a
  /// tool without its developer directory opens Apple's installer.
  static func choose(selected: String?, want: Int, exists: (String) -> Bool,
                     clang: (String) async -> Int?) async -> Choice {
    // By name, not by where a link leads: a selected link that has no
    // compiler does not rule the Command Line Tools' own folder out.
    func name(_ dir: String) -> String { URL(fileURLWithPath: dir).standardized.path }
    func tooOld(_ have: Int) -> Bool { want > 0 && have > 0 && have < want }

    var selectedClang: Int?
    if let selected, exists(selected) {
      selectedClang = await clang(selected)
      if let have = selectedClang, !tooOld(have) { return .use(selected, passedOld: false) }
    }
    var toolsClang = selectedClang
    if selected.map({ name($0) != name(commandLineTools) }) ?? true {
      toolsClang = exists(commandLineTools) ? await clang(commandLineTools) : nil
      if let have = toolsClang, !tooOld(have) { return .use(commandLineTools, passedOld: selectedClang != nil) }
    }
    if let have = toolsClang {
      return .outdated(outdatedCommandLineTools(have: have, want: want), offerInstall: false)
    }
    guard let selected, let have = selectedClang else { return .missing }
    return .outdated(isXcode(developerDir: selected) ? outdatedXcode(have: have, want: want)
                       : outdatedOther(have: have, want: want), offerInstall: true)
  }

  /// What the build does after a check. `sdk`: the chosen directory's SDK;
  /// `installing`: Apple's installer was opened not long ago. Nil: it is
  /// still at work and can help, so nothing changes.
  static func state(_ choice: Choice, sdk: String?, selected: String?, installing: Bool) -> State? {
    var message = "Apple's Command Line Tools are needed to build the game (free, about 1 GB)."
    var installCanHelp = true
    switch choice {
    case .use(let dir, let passedOld):
      if let sdk {
        return State(developerDir: dir, toolsOutdated: false,
                     card: .ok(ready(sdk: sdk, selected: selected, passedOld: passedOld)))
      }
    case .outdated(let text, let offerInstall):
      message = text
      installCanHelp = offerInstall
    case .missing:
      break
    }
    if installCanHelp && installing { return nil }
    return State(developerDir: nil, toolsOutdated: !installCanHelp, card: .bad(message))
  }

  private static func tooOld(_ what: String, have: Int, want: Int) -> String {
    "\(what) too old (clang \(have); \(want) or newer is needed). "
  }

  static func outdatedCommandLineTools(have: Int, want: Int) -> String {
    tooOld("These Command Line Tools are", have: have, want: want)
      + "Update them in System Settings › General › Software Update (macOS 15 or newer has them)."
  }

  /// A selected directory that is neither Xcode nor the Command Line Tools,
  /// and no Command Line Tools.
  static func outdatedOther(have: Int, want: Int) -> String {
    tooOld("These developer tools are", have: have, want: want) + "Install Apple's Command Line Tools."
  }

  /// Xcode comes from the App Store or Apple's developer site, not from
  /// Software Update; the Command Line Tools next to it are enough.
  static func outdatedXcode(have: Int, want: Int) -> String {
    let update = firstXcode[want].map { "Update Xcode to \($0) or newer" }
      ?? "Update Xcode to a version with clang \(want) or newer"
    return tooOld("This Xcode is", have: have, want: want) + "\(update), or install Apple's Command Line Tools."
  }

  static func ready(sdk: String, selected: String?, passedOld: Bool) -> String {
    let ready = "Command Line Tools ready (\(URL(fileURLWithPath: sdk).lastPathComponent))"
    guard passedOld, let selected else { return ready }
    return ready + (isXcode(developerDir: selected) ? "; the selected Xcode is too old and is not used"
                      : "; the selected developer tools are too old and are not used")
  }
}

@MainActor
final class Engine: ObservableObject {
  // The game.
  private var gameInput: GameInput?
  @Published private(set) var needsPatch = false
  @Published private(set) var patch: URL?
  @Published var game: Check = .none
  // A game found in Steam's folders that is not usable yet, and its
  // episodes' folder: shown in Finder from the card.
  @Published private(set) var foundGame: URL?
  @Published private(set) var foundEpisodes: URL?
  private var selection = UUID()
  /// Remembers the player's game folder for the next start.
  private let remember: (String) -> Void
  @Published var restoreRadio = false
  @Published var radioOptions = RadioOptions()
  @Published private(set) var radioInput: RadioInput?
  @Published private(set) var radioCheck: Check = .none
  @Published private(set) var radioInstalled = false
  @Published var fusionFixArchive: URL?
  // The Command Line Tools (clang, the macOS SDK, objdump, python3).
  @Published var tools: Check = .none
  @Published var toolsOutdated = false  // too old, and the installer cannot help
  /// The developer directory every tool of the build runs with.
  private var developerDir: String?
  // The build.
  @Published var building = false
  @Published var cancelling = false
  @Published var step = ""
  @Published var progress: Double = 0  // 0...1; negative: a step without a count
  @Published var built: URL?
  @Published var cacheBytes: Int64 = 0
  @Published var failure: String? {
    didSet { if failure == nil { existingRadioMod = nil } }
  }
  // The Radio Restoration folder that stopped the build, to show in Finder.
  @Published private(set) var existingRadioMod: URL?
  @Published var log: [String] = []

  // BUILDER_WORK, BUILDER_DEST: another work folder and destination (tests).
  nonisolated static let work: URL = ProcessInfo.processInfo.environment["BUILDER_WORK"].map { URL(fileURLWithPath: $0) }
    ?? FileManager.default.urls(for: .cachesDirectory, in: .userDomainMask)[0]
      .appendingPathComponent("Liberty Pro Max Builder")
  nonisolated static let destination: String = ProcessInfo.processInfo.environment["BUILDER_DEST"] ?? "/Applications"
  // BUILDER_STEAM: another Steam folder to look for the game in (tests).
  nonisolated static let steamRoot: URL = ProcessInfo.processInfo.environment["BUILDER_STEAM"]
    .map { URL(fileURLWithPath: $0, isDirectory: true) } ?? SteamLibrary.defaultRoot
  private var toolsTimer: Timer?
  private var toolsSince: Date?
  private var buildTask: Task<Void, Never>?

  var canBuild: Bool {
    if building || (needsPatch && (patch == nil || GameInput.extractor == nil))
      || (restoreRadio && (radioInput == nil || GameInput.extractor == nil)) {
      return false
    }
    if case .ok = game, case .ok = tools { return true }
    return false
  }

  init(loadSavedGame: Bool = true,
       remember: @escaping (String) -> Void = { UserDefaults.standard.set($0, forKey: "GameFolder") }) {
    self.remember = remember
    if loadSavedGame {
      let saved = UserDefaults.standard.string(forKey: "GameFolder").map { URL(fileURLWithPath: $0) }
      Task { await self.startGame(saved: saved) }
    }
    if loadSavedGame { Task { await checkTools() } }
    if loadSavedGame { Task { await refreshCacheSize() } }
    // Tools updated or installed outside the Builder are seen on return to it.
    if loadSavedGame {
      NotificationCenter.default.addObserver(forName: NSApplication.didBecomeActiveNotification, object: nil,
                                             queue: .main) { [weak self] _ in
        MainActor.assumeIsolated {
          guard let self, !self.building, self.toolsTimer == nil, self.tools != .none else { return }
          Task { await self.checkTools() }
        }
      }
    }
    // Quitting stops the compilers too.
    NotificationCenter.default.addObserver(forName: NSApplication.willTerminateNotification, object: nil,
                                           queue: .main) { [weak self] _ in
      MainActor.assumeIsolated { self?.buildTask?.cancel() }
    }
  }

  private var echo = false

  /// The build without the window: checks, builds, prints the log.
  static func headless(game: URL, patch: URL?, radio: URL?, options: RadioOptions,
                       fusionFix: URL? = nil, noCache: Bool = false) async -> Int32 {
    let e = Engine(loadSavedGame: false)
    e.echo = true
    e.fusionFixArchive = fusionFix
    await e.setGame(game)
    if let patch { e.setPatch(patch) }
    if let radio {
      e.restoreRadio = true
      e.radioOptions = options
      e.setRadio(radio)
    }
    await e.checkTools()
    guard e.canBuild else {
      if e.needsPatch && e.patch == nil { print("Supply --patch PATCH_8_INSTALLER.") }
      if (e.needsPatch || e.restoreRadio) && GameInput.extractor == nil { print(GameInput.missingExtractorMessage) }
      if case .bad(let message) = e.radioCheck { print(message) }
      print("not ready: game \(e.game), tools \(e.tools)")
      return 2
    }
    var last = ""
    e.build(forceClean: noCache)
    while e.building {
      if e.step != last { last = e.step; print("step: \(last)") }
      try? await Task.sleep(nanoseconds: 2_000_000_000)
    }
    if let f = e.failure { print("FAILED: \(f)"); return 1 }
    print("installed: \(e.built?.path ?? "?")")
    return 0
  }

  func say(_ line: String) {
    if echo { print(line) }
    log.append(line)
    if log.count > 400 { log.removeFirst(log.count - 400) }
  }

  // MARK: The game

  /// The folder the player chose before, used even when it is gone (Steam's
  /// folders are not searched then); else GTA IV found in Steam's folders.
  func startGame(saved: URL?, steamRoot: URL = Engine.steamRoot) async {
    if let saved {
      await setGame(saved)
      return
    }
    await findGame { GamePick.pick(SteamLibrary.candidates(root: steamRoot), inspect: GamePick.verdict) }
  }

  /// Runs `search` off the main thread; a folder dropped or chosen meanwhile wins.
  func findGame(_ search: @escaping @Sendable () -> GamePick) async {
    guard !building else { return }
    let current = UUID()
    selection = current
    clearGame()
    game = .busy("Looking for GTA IV in Steam…")
    let pick = await Task.detached(operation: search).value
    guard selection == current, !building else { return }
    switch pick {
    case .found(let candidate, let input):
      use(input, card: GamePick.foundText(candidate, version: Self.version(input), folder: input.folder))
    case .episodesApart(_, let folder, let episodes):
      game = .bad(GamePick.episodesApartText(folder: folder, episodes: episodes))
      foundGame = folder
      foundEpisodes = episodes
    case .missingEpisodes(let candidate, let missing):
      game = .bad(GamePick.missingEpisodesText(candidate, missing))
      foundGame = missing.folder
    case .none:
      game = .none
    }
  }

  /// A dropped or chosen folder, or GTAIV.exe itself: the player's choice,
  /// remembered for the next start.
  func setGame(_ url: URL) async {
    guard !building else { return }
    let current = UUID()
    selection = current
    clearGame()
    game = .busy("Checking GTA IV…")
    let result = await Task.detached { Result { try GameInput.inspect(url) } }.value
    guard selection == current else { return }
    switch result {
    case .success(let input):
      use(input, card: "\(Self.version(input)) at \(input.folder.path)")
      if !echo { remember(input.folder.path) }
    case .failure(let error):
      game = .bad(error.localizedDescription)
    }
  }

  private func clearGame() {
    gameInput = nil
    needsPatch = false
    failure = nil
    foundGame = nil
    foundEpisodes = nil
  }

  private func use(_ input: GameInput, card: String) {
    gameInput = input
    needsPatch = input.needsPatch
    game = .ok(card)
  }

  private static func version(_ input: GameInput) -> String {
    input.needsPatch ? "Complete Edition" : "GTAIV.exe 1.0.8.0"
  }

  func setPatch(_ url: URL) {
    guard !building else { return }
    patch = url
    failure = nil
  }

  func setRadio(_ url: URL) {
    guard !building else { return }
    failure = nil
    do {
      radioInput = try RadioInput(url)
      radioCheck = .none
    } catch {
      radioInput = nil
      radioCheck = .bad(error.localizedDescription)
    }
  }

  // MARK: The developer tools

  func checkTools() async {
    // The recipe's sources need at least this compiler.
    let want = (try? Recipe.load().clang) ?? 0
    // Nothing that could open Apple's installer on its own until the tools
    // are there: xcrun would, xcode-select -p does not.
    let selected = await Run.line("/usr/bin/xcode-select", ["-p"])
    let choice = await ToolsAdvice.choose(selected: selected, want: want,
                                          exists: { FileManager.default.fileExists(atPath: $0) }) { dir in
      let env = ["DEVELOPER_DIR": dir]
      guard await Run.line("/usr/bin/xcrun", ["--find", "clang++"], env: env) != nil else { return nil }
      return ToolsAdvice.clangMajor(await Run.line("/usr/bin/xcrun", ["clang++", "--version"], env: env) ?? "")
    }
    var sdk: String?
    if case .use(let dir, _) = choice {
      sdk = await Run.line("/usr/bin/xcrun", ["--show-sdk-path"], env: ["DEVELOPER_DIR": dir])
    }
    let installing = tools.isBusy && toolsSince.map { Date().timeIntervalSince($0) < 1800 } ?? false
    guard let state = ToolsAdvice.state(choice, sdk: sdk, selected: selected, installing: installing) else { return }
    stopWaitingForTools()
    developerDir = state.developerDir
    toolsOutdated = state.toolsOutdated
    tools = state.card
  }

  private func stopWaitingForTools() {
    toolsTimer?.invalidate()
    toolsTimer = nil
    toolsSince = nil
  }

  /// Opens Apple's installer of the Command Line Tools and waits for it
  /// (the button stays, in case its window was closed).
  func installTools() {
    tools = .busy("Installing Apple's Command Line Tools: follow the window that opened…")
    toolsSince = Date()
    Task { _ = await Run.run("/usr/bin/xcode-select", ["--install"]) }
    toolsTimer?.invalidate()
    toolsTimer = Timer.scheduledTimer(withTimeInterval: 5, repeats: true) { [weak self] _ in
      Task { @MainActor in await self?.checkTools() }
    }
  }

  // MARK: The build

  func build(forceClean: Bool = false) {
    guard canBuild, let input = gameInput else { return }
    let installer = patch
    let fusionFix = fusionFixArchive
    let request = restoreRadio ? radioInput.map { RadioRequest(input: $0, options: radioOptions) } : nil
    building = true
    cancelling = false
    failure = nil
    built = nil
    radioInstalled = false
    log.removeAll()
    buildTask = Task {
      do {
        let app = try await runBuild(input: input, patch: installer, radio: request,
                                     fusionFix: fusionFix, forceClean: forceClean)
        built = app
        step = "Done"
        progress = 1
      } catch is CancellationError {
        step = "Cancelled"
        say("== build cancelled")
      } catch {
        stopped(by: error)
      }
      cancelling = false
      building = false
      await refreshCacheSize()
    }
  }

  /// Stops an active build and terminates any running compiler/lifter subprocesses.
  func cancelBuild() {
    guard building, !cancelling else { return }
    cancelling = true
    step = "Cancelling…"
    progress = -1
    buildTask?.cancel()
  }

  func refreshCacheSize() async {
    let bytes = await Task.detached { BuildCache(work: Engine.work).cachedBytes() }.value
    cacheBytes = bytes
  }

  func clearCache() {
    guard !building else { return }
    Task {
      await Task.detached { BuildCache(work: Engine.work).clearArtifacts() }.value
      await refreshCacheSize()
    }
  }

  /// A build that did not finish: its message, and the folder in its way.
  func stopped(by error: Error) {
    failure = error.localizedDescription
    existingRadioMod = (error as? ExistingRadioMod)?.folder
    step = "Stopped"
  }

  func again() { built = nil }

  private func runBuild(input: GameInput, patch: URL?, radio: RadioRequest?, fusionFix: URL?,
                        forceClean: Bool) async throws -> URL {
    let work = Engine.work
    let gen = work.appendingPathComponent("generated")
    let cache = BuildCache(work: work)

    // One developer directory for the SDK lookup, the compiler, the linker,
    // objdump and python3 (an SDKROOT set outside the Builder is left alone).
    // Not run when it has gone since the check: xcrun would open Apple's installer.
    guard let developerDir, FileManager.default.fileExists(atPath: developerDir) else {
      throw Failure("Apple's Command Line Tools are not ready.")
    }
    let toolchain = ["DEVELOPER_DIR": developerDir]
    guard let sdk = await Run.line("/usr/bin/xcrun", ["--show-sdk-path"], env: toolchain),
          let objdump = await Run.line("/usr/bin/xcrun", ["--find", "objdump"], env: toolchain) else {
      throw Failure("Apple's Command Line Tools are not ready.")
    }
    let clangVersion = await Run.line("/usr/bin/xcrun", ["clang++", "--version"], env: toolchain) ?? ""
    // Tune locally compiled lifted code for this Mac's exact Apple Silicon CPU
    // (-mcpu=native) when the installed clang accepts it; otherwise fall back
    // to portable apple-m1.
    let nativeProbe = await Run.run("/usr/bin/xcrun",
                                    ["clang++", "-mcpu=native", "-x", "c++", "-fsyntax-only", "/dev/null"],
                                    env: toolchain)
    let cpuTarget = nativeProbe.ok ? "native" : "apple-m1"
    say("== target CPU: -mcpu=\(cpuTarget)")
    try Task.checkCancellation()

    let liftInputs = [
      Kit.root.appendingPathComponent("bin/recomp_lift"),
      Kit.root.appendingPathComponent("manifest/gtaiv.manifest"),
      Kit.root.appendingPathComponent("symbols"),
    ]
    let nativeInputs = [
      Kit.root.appendingPathComponent("tools/x86n.py"),
      Kit.root.appendingPathComponent("manifest/native.list"),
      Kit.root.appendingPathComponent("symbols"),
    ]
    // Per-unit depfiles (-MMD -MF) + argument hashes track src/, include/,
    // recipe.json, and lifted.pch individually so runtime implementation edits
    // or unrelated header edits retain unaffected cached objects.
    let compileInputs: [URL] = []
    let linkInputs = [
      Kit.root.appendingPathComponent("recipe.json"),
      Kit.root.appendingPathComponent("lib"),
      Kit.root.appendingPathComponent("app/\(Kit.appName)/Contents/Frameworks"),
    ]
    let stages = try await Task.detached {
      try BuildCache.stageFingerprints(exeSHA256: Kit.exeSHA256, clangVersion: clangVersion,
                                       cpuTarget: cpuTarget,
                                       sdkName: URL(fileURLWithPath: sdk).lastPathComponent,
                                       liftInputs: liftInputs, nativeInputs: nativeInputs,
                                       compileInputs: compileInputs, linkInputs: linkInputs)
    }.value
    let hits = try cache.prepareStages(stages, forceClean: forceClean)
    let recipe = try Recipe.load()
    let expectedLiftedSources = recipe.compile
      .map { URL(fileURLWithPath: $0.src.expanded(work: work.path, sdk: sdk, cpu: cpuTarget)) }
      .filter { $0.path.hasPrefix(gen.path + "/") && !$0.path.hasPrefix(gen.appendingPathComponent("native").path + "/") }
    let allObjects = recipe.compile.map { URL(fileURLWithPath: $0.out.expanded(work: work.path, sdk: sdk, cpu: cpuTarget)) }
    let hasCachedBinary = hits.link && !cache.needsLink(fingerprint: stages.link, objects: allObjects)

    // Room: a cold build needs ~4 GB (7 GB with radio); reusing a cached binary needs ~1 GB (4 GB with radio).
    let gbNeeded: Int64 = hasCachedBinary ? (radio == nil ? 1 : 4) : (radio == nil ? 4 : 7)
    if let free = try? work.resourceValues(forKeys: [.volumeAvailableCapacityForImportantUsageKey])
      .volumeAvailableCapacityForImportantUsage, free < gbNeeded * 1_000_000_000 {
      throw Failure("The build needs about \(gbNeeded) GB. \(free / 1_000_000_000) GB is free.")
    }

    let fm = FileManager.default
    let staging = work.appendingPathComponent(UUID().uuidString, isDirectory: true)
    if input.needsPatch || fusionFix != nil {
      try fm.createDirectory(at: staging, withIntermediateDirectories: false,
                             attributes: [.posixPermissions: 0o700])
    }
    defer { try? fm.removeItem(at: staging) }
    let fusionData: URL?
    if let fusionFix {
      step = "Checking FusionFix archive"
      progress = -1
      fusionData = try await FusionFixArchive.extract(fusionFix, in: staging)
      say("== verified local FusionFix \(FusionFixArchive.version) archive")
    } else {
      fusionData = nil
    }
    if input.needsPatch {
      step = "Extracting GTAIV.exe from Patch 8"
      progress = -1
    }
    let executable = try await input.executable(patch: patch, staging: staging)
    try Task.checkCancellation()
    let game = input.folder
    let restored = try await prepareRadio(radio)
    defer { restored?.discard() }
    try Task.checkCancellation()

    // 1. The game's code, translated from its x86 to C++.
    if hits.lift && cache.isLiftComplete(stages.lift, expectedOutputs: expectedLiftedSources) {
      say("== using cached translated code")
    } else {
      step = "Translating the game's code"
      progress = -1
      say("== translating GTAIV.exe")
      let lift = await Run.run(Kit.path("bin/recomp_lift"),
                               ["--exe", executable.path, "--symbols", Kit.path("symbols/gtaiv"),
                                "--manifest", Kit.path("manifest/gtaiv.manifest"), "--out", gen.path],
                               cwd: game.path)
      lift.output.split(separator: "\n").suffix(20).forEach { say(String($0)) }
      try Task.checkCancellation()
      guard lift.ok else { throw Failure("Translating the game's code failed:\n" + lift.output.suffix(2000)) }
      cache.markLiftComplete(stages.lift)
    }

    // 2. Its hottest functions, as plain C++.
    let natives = try String(contentsOfFile: Kit.path("manifest/native.list"), encoding: .utf8)
      .split(separator: "\n").map { $0.split(separator: " ").map(String.init) }.filter { $0.count >= 3 }
    let pendingNatives = natives.filter { n in
      BuildCache.needsOutput(output: gen.appendingPathComponent("native/\(n[0]).inc"), newerThan: nil)
    }
    if pendingNatives.isEmpty {
      say("== using \(natives.count) cached hot functions")
      cache.markNativeComplete(stages.native)
    } else {
      let cached = natives.count - pendingNatives.count
      say("== \(pendingNatives.count) hot functions" + (cached > 0 ? " (\(cached) cached)" : ""))
      let exe = executable.path
      if pendingNatives.count >= 8 {
        step = "Translating the hottest functions"
        progress = -1
        let batchList = work.appendingPathComponent(".native-batch.list")
        let batchText = pendingNatives.map { $0.joined(separator: " ") }.joined(separator: "\n") + "\n"
        try batchText.write(to: batchList, atomically: true, encoding: .utf8)
        defer { try? fm.removeItem(at: batchList) }
        let jobs = max(1, ProcessInfo.processInfo.activeProcessorCount)
        let r = await Run.run("/usr/bin/python3",
                              [Kit.path("tools/x86n.py"), "--batch",
                               gen.appendingPathComponent("native").path,
                               "--manifest", batchList.path, "--jobs", "\(jobs)"],
                              env: toolchain.merging(["GTAIV_EXE": exe, "OBJDUMP": objdump]) { $1 })
        try Task.checkCancellation()
        guard r.ok else {
          throw Failure("Translating the hottest functions failed:\n" + r.output.suffix(2000))
        }
      } else {
        try await parallel(pendingNatives, label: "Translating the hottest functions") { n in
          let outURL = gen.appendingPathComponent("native/\(n[0]).inc")
          let end = String(format: "%08X", (UInt32(n[1], radix: 16) ?? 0) + 1)
          let r = await Run.run("/usr/bin/python3", [Kit.path("tools/x86n.py"), n[0], end, n[2]],
                                env: toolchain.merging(["GTAIV_EXE": exe, "OBJDUMP": objdump]) { $1 },
                                stdoutFile: outURL.path)
          if !r.ok { try? FileManager.default.removeItem(at: outURL) }
          return r.ok ? nil : "\(n[2]): \(r.output.suffix(800))"
        }
      }
      cache.markNativeComplete(stages.native)
    }

    // 3. Compiled with the Mac's own compiler (per-unit depfile + arg tracking).
    // Precompile runtime/lifted.h separately first so PCH changes invalidate
    // only lifted PCH consumers while unrelated header/runtime edits keep them.
    var pchPath: String? = nil
    var pchDigest: String? = nil
    if let pch = recipe.pch, recipe.compile.contains(where: { $0.usePch == true }) {
      let pchOut = pch.out.expanded(work: work.path, sdk: sdk, cpu: cpuTarget)
      let pchOutURL = URL(fileURLWithPath: pchOut)
      let pchHeaderURL = URL(fileURLWithPath: pch.header.expanded(work: work.path, sdk: sdk, cpu: cpuTarget))
      let pchArgs = BuildCache.stripDepFlags(pch.args.map { $0.expanded(work: work.path, sdk: sdk, cpu: cpuTarget) })
      if !BuildCache.needsUnitCompile(output: pchOutURL, source: pchHeaderURL, args: pchArgs, pchDigest: nil) {
        pchPath = pchOut
        pchDigest = BuildCache.fileDigest(pchOutURL)
      } else {
        step = "Precompiling runtime header"
        progress = -1
        say("== precompiling lifted header")
        try? FileManager.default.createDirectory(atPath: (pchOut as NSString).deletingLastPathComponent,
                                                 withIntermediateDirectories: true)
        let depFile = BuildCache.depfileURL(for: pchOutURL)
        let r = await Run.run("/usr/bin/xcrun",
                              ["clang++", "-MMD", "-MF", depFile.path] + pchArgs,
                              env: toolchain)
        try Task.checkCancellation()
        if r.ok {
          try? BuildCache.recordUnit(output: pchOutURL, source: pchHeaderURL, args: pchArgs, pchDigest: nil)
          pchPath = pchOut
          pchDigest = BuildCache.fileDigest(pchOutURL)
        } else {
          try? FileManager.default.removeItem(atPath: pchOut)
          try? FileManager.default.removeItem(at: BuildCache.metaURL(for: pchOutURL))
          say("== PCH skipped (falling back to regular headers)")
        }
      }
    }
    let activePch = pchPath
    let activePchDigest = pchDigest
    let pendingCompile = recipe.compile.filter { u in
      let outURL = URL(fileURLWithPath: u.out.expanded(work: work.path, sdk: sdk, cpu: cpuTarget))
      let srcURL = URL(fileURLWithPath: u.src.expanded(work: work.path, sdk: sdk, cpu: cpuTarget))
      let baseArgs = BuildCache.stripDepFlags(u.args.map { $0.expanded(work: work.path, sdk: sdk, cpu: cpuTarget) })
      let unitPchDigest = (u.usePch == true && activePch != nil) ? activePchDigest : nil
      return BuildCache.needsUnitCompile(output: outURL, source: srcURL, args: baseArgs, pchDigest: unitPchDigest)
    }
    if pendingCompile.isEmpty {
      say("== using \(recipe.compile.count) cached object files")
    } else {
      let cached = recipe.compile.count - pendingCompile.count
      say("== compiling \(pendingCompile.count) files" + (cached > 0 ? " (\(cached) cached)" : ""))
      try await parallel(pendingCompile, label: "Compiling") { u in
        let out = u.out.expanded(work: work.path, sdk: sdk, cpu: cpuTarget)
        let outURL = URL(fileURLWithPath: out)
        let srcURL = URL(fileURLWithPath: u.src.expanded(work: work.path, sdk: sdk, cpu: cpuTarget))
        try? FileManager.default.createDirectory(atPath: (out as NSString).deletingLastPathComponent,
                                                 withIntermediateDirectories: true)
        let baseArgs = BuildCache.stripDepFlags(u.args.map { $0.expanded(work: work.path, sdk: sdk, cpu: cpuTarget) })
        let depFile = BuildCache.depfileURL(for: outURL)
        var args = ["-MMD", "-MF", depFile.path] + baseArgs
        let usePch = u.usePch == true && activePch != nil
        if usePch, let activePch {
          args = ["-include-pch", activePch] + args
        }
        let r = await Run.run("/usr/bin/xcrun", ["clang++"] + args, env: toolchain)
        if !r.ok {
          try? FileManager.default.removeItem(atPath: out)
          try? FileManager.default.removeItem(at: BuildCache.metaURL(for: outURL))
          return "\(u.src):\n\(r.output.suffix(1500))"
        }
        try? BuildCache.recordUnit(output: outURL, source: srcURL, args: baseArgs,
                                   pchDigest: usePch ? activePchDigest : nil)
        return nil
      }
    }

    // 4. Linked against the kit's runtime.
    if hits.link && !cache.needsLink(fingerprint: stages.link, objects: allObjects) {
      say("== using cached binary")
    } else {
      step = "Linking"
      progress = -1
      say("== linking")
      let link = await Run.run("/usr/bin/xcrun", ["clang++"] + recipe.link.map { $0.expanded(work: work.path, sdk: sdk) },
                               env: toolchain)
      if !link.ok { try? FileManager.default.removeItem(at: work.appendingPathComponent("gtaiv")) }
      try Task.checkCancellation()
      guard link.ok else { throw Failure("Linking failed:\n" + link.output.suffix(2000)) }
      cache.markLinkComplete(stages.link)
    }

    // 5. The app: the kit's bundle with this executable, signed for this Mac
    // and without the quarantine a downloaded Builder passes on to its files.
    step = "Putting the app together"
    let staged = work.appendingPathComponent(Kit.appName)
    let iconWork = work.appendingPathComponent("icon", isDirectory: true)
    defer {
      try? FileManager.default.removeItem(at: staged)
      try? FileManager.default.removeItem(at: iconWork)
    }
    try await Task.detached {
      try Engine.assembleApp(at: staged, template: Kit.root.appendingPathComponent("app/\(Kit.appName)"),
                             binary: work.appendingPathComponent("gtaiv"), fusionData: fusionData,
                             input: input, executable: executable)
    }.value
    // The game's own logo as the app icon, made here from the player's files
    // (so none ships). A failure keeps the default icon and doesn't stop the build.
    let iconNote = await Task.detached {
      do {
        let logo = try await AppIcon.make(game: game, in: iconWork)
        let resources = staged.appendingPathComponent("Contents/Resources", isDirectory: true)
        try FileManager.default.createDirectory(at: resources, withIntermediateDirectories: true)
        let target = resources.appendingPathComponent("AppIcon.icns")
        try? FileManager.default.removeItem(at: target)
        try FileManager.default.copyItem(at: logo, to: target)
        return "== app icon: the game's logo"
      } catch {
        return "== app icon: the default (\(error.localizedDescription))"
      }
    }.value
    say(iconNote)
    // AppleDouble "._" files (a Builder zip opened with an unzipper other than
    // Archive Utility, or an older release) are unsealed contents to codesign,
    // and extended attributes go too, quarantine with them.
    _ = await Run.run("/usr/bin/find", [staged.path, "-name", "._*", "-delete"])
    _ = await Run.run("/usr/bin/xattr", ["-cr", staged.path])
    let fw = staged.appendingPathComponent("Contents/Frameworks")
    for d in (try? FileManager.default.contentsOfDirectory(atPath: fw.path)) ?? [] where d.hasSuffix(".dylib") {
      _ = await Run.run("/usr/bin/codesign", ["--force", "--sign", "-", fw.appendingPathComponent(d).path])
    }
    let sign = await Run.run("/usr/bin/codesign", ["--force", "--sign", "-", staged.path])
    guard sign.ok else { throw Failure("Signing the app failed:\n" + sign.output) }

    // 6. Into Applications (the user's own when the shared one is closed).
    // Build artifacts stay cached in `work` so repeat builds reuse them.
    let dest = try await Task.detached { () -> URL in
      let fm = FileManager.default
      var dest = URL(fileURLWithPath: Engine.destination).appendingPathComponent(Kit.appName)
      if !fm.isWritableFile(atPath: Engine.destination) {
        let mine = fm.homeDirectoryForCurrentUser.appendingPathComponent("Applications")
        try fm.createDirectory(at: mine, withIntermediateDirectories: true)
        dest = mine.appendingPathComponent(Kit.appName)
      }
      if fm.fileExists(atPath: dest.path) { try fm.removeItem(at: dest) }
      try fm.copyItem(at: staged, to: dest)
      return dest
    }.value
    say("== installed: \(dest.path)")

    // The game folder, so the launcher does not ask for it.
    CFPreferencesSetAppValue("GameFolder" as CFString, game.path as CFString, Kit.gameDomain)
    if let restored, let radio {
      do {
        let destination = try restored.install()
        let own = radio.options.split ? kCFBooleanTrue : kCFBooleanFalse
        CFPreferencesSetAppValue("EpisodeRadioOwn" as CFString, own, Kit.gameDomain)
        radioInstalled = true
        say("== radio restored: \(destination.path)")
      } catch {
        failure = "The game was installed. Radio Restoration failed. " + error.localizedDescription
      }
    }
    CFPreferencesAppSynchronize(Kit.gameDomain)
    return dest
  }

  /// The app at `staged`, made anew: the kit's bundle with the linked game,
  /// the FusionFix data when given and, for a Complete Edition folder, the
  /// executable the game was translated from.
  nonisolated static func assembleApp(at staged: URL, template: URL, binary: URL, fusionData: URL?,
                                      input: GameInput, executable: URL) throws {
    let fm = FileManager.default
    try? fm.removeItem(at: staged)
    try fm.copyItem(at: template, to: staged)
    let exe = staged.appendingPathComponent("Contents/MacOS/gtaiv")
    try? fm.removeItem(at: exe)
    try fm.copyItem(at: binary, to: exe)
    if let fusionData {
      let resources = staged.appendingPathComponent("Contents/Resources", isDirectory: true)
      try fm.createDirectory(at: resources, withIntermediateDirectories: true)
      try fm.moveItem(at: fusionData, to: resources.appendingPathComponent("fusionfix", isDirectory: true))
    }
    try input.bundleExecutable(executable, into: staged)
  }

  private func prepareRadio(_ radio: RadioRequest?) async throws -> PreparedRadio? {
    guard let radio else { return nil }
    step = "Preparing Radio Restoration"
    progress = -1
    say("== verifying Radio Restoration archive")
    return try await PreparedRadio.prepare(
      radio, in: PreparedRadio.modsFolder, catalog: Kit.root.appendingPathComponent("radio/Catalog.json"))
  }

  /// Runs `body` over `items`, as many at once as the Mac has cores; a
  /// non-nil result is a failure, which stops the rest (their processes too).
  private func parallel<T: Sendable>(_ items: [T], label: String,
                                     _ body: @escaping @Sendable (T) async -> String?) async throws {
    let width = max(2, ProcessInfo.processInfo.activeProcessorCount)
    var done = 0
    var failed: String?
    step = label
    progress = 0
    await withTaskGroup(of: String?.self) { group in
      var next = 0
      func add() {
        guard next < items.count else { return }
        let item = items[next]
        next += 1
        group.addTask { await body(item) }
      }
      for _ in 0..<min(width, items.count) { add() }
      for await result in group {
        done += 1
        progress = Double(done) / Double(max(items.count, 1))
        step = "\(label) (\(done) of \(items.count))"
        if let result, failed == nil {
          failed = result
          group.cancelAll()
        }
        if failed == nil, !Task.isCancelled { add() }
      }
    }
    try Task.checkCancellation()
    if let failed { throw Failure("\(label) failed:\n\(failed)") }
  }
}
