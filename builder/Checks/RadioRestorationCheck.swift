// Verify Radio Restoration archive selection, extraction, and playlist installs.

import Foundation

@main
struct RadioRestorationCheck {
  @MainActor
  static func main() async throws {
    try checkOptionalSelection()
    try checkPresets()
    try await checkExistingMod()
    print("PASS: build ready with radio disabled, all eight radio preset mappings and the existing mod's folder")
    if CommandLine.arguments.count == 1 { return }
    guard CommandLine.arguments.count == 2 else {
      throw Failure("Pass the Radio Restoration .rar archive (\(RadioInput.archiveName)).")
    }
    let resources = Bundle.main.bundleURL.appendingPathComponent("Contents/Resources")
    try require(GameInput.extractor == resources.appendingPathComponent("7zz").path,
                "Radio Restoration uses the bundled 7-Zip")
    let source = URL(fileURLWithPath: CommandLine.arguments[1])
    let catalog = URL(fileURLWithPath: "builder/RadioResources/Catalog.json")
    let fm = FileManager.default
    let root = fm.temporaryDirectory.appendingPathComponent(UUID().uuidString)
    try fm.createDirectory(at: root, withIntermediateDirectories: false)
    defer { try? fm.removeItem(at: root) }

    let input = try RadioInput(source)
    let mods = root.appendingPathComponent("mods")
    try await checkInstall(input, mods: mods, catalog: catalog)
    let sharedMod = root.appendingPathComponent("shared-mod")
    try await checkSharedInstall(input, mods: sharedMod, catalog: catalog)
    try await rejectInvalidArchive(source, root: root, catalog: catalog)
    print("PASS: RAR installs and safe failures")
  }

  @MainActor
  private static func checkOptionalSelection() throws {
    let rar = URL(fileURLWithPath: "/check").appendingPathComponent(RadioInput.archiveName)
    let dat = URL(fileURLWithPath: "/check/data1.dat")
    let rpf = URL(fileURLWithPath: "/check").appendingPathComponent(RadioInput.rpfPath)
    let engine = Engine(loadSavedGame: false)
    engine.game = .ok("GTA IV")
    engine.tools = .ok("Command Line Tools")
    try require(!engine.restoreRadio, "Radio starts disabled")
    try require(engine.canBuild, "Radio is optional")
    engine.restoreRadio = true
    try require(!engine.canBuild, "Radio needs a selection when enabled")
    for rejected in [dat, rpf, URL(fileURLWithPath: "/check/Radio.zip")] {
      engine.setRadio(rejected)
      try require(engine.radioInput == nil && !engine.canBuild,
                  "The Builder rejects \(rejected.lastPathComponent)")
    }
    engine.restoreRadio = false
    try require(engine.canBuild, "Radio errors do not block a build with radio disabled")
    engine.restoreRadio = true
    engine.setRadio(rar)
    try require(engine.radioInput?.source.path == rar.path && engine.radioCheck == .none,
                "The selected RAR is accepted")
    try require(engine.canBuild == (GameInput.extractor != nil),
                "Readiness with RAR follows bundled 7-Zip availability")
  }

  private static func checkPresets() throws {
    let variants = [(false, false, "opVANILLA.dat"), (true, false, "opCLASSIC.dat"),
                    (false, true, "opVANILLABETA.dat"), (true, true, "opALL.dat")]
    for (postCut, beta, base) in variants {
      var options = RadioOptions(postCut: postCut, beta: beta, split: false)
      try require(options.presets == [base], "Shared playlist order")
      options.split = true
      let split = beta ? "opSPLITBETA.dat" : "opSPLITVANILLA.dat"
      try require(options.presets == [base, "opSPLITbase.dat", split], "Split playlist order")
    }
  }

  /// An existing mod stops the build with its folder, for the window's
  /// Show in Finder button and the details.
  @MainActor
  private static func checkExistingMod() async throws {
    let fm = FileManager.default
    let root = fm.temporaryDirectory.appendingPathComponent(UUID().uuidString)
    let mods = root.appendingPathComponent("mods")
    let folder = mods.appendingPathComponent("Radio Restoration", isDirectory: true)
    try fm.createDirectory(at: folder, withIntermediateDirectories: true)
    defer { try? fm.removeItem(at: root) }
    let kept = folder.appendingPathComponent("kept.bin")
    let bytes = Data([0x52, 0x41, 0x44, 0x49, 0x4f, 0x00, 0xff])
    try bytes.write(to: kept)
    let source = root.appendingPathComponent(RadioInput.archiveName)
    let request = RadioRequest(input: try RadioInput(source), options: RadioOptions())
    let catalog = URL(fileURLWithPath: "builder/RadioResources/Catalog.json")
    let engine = Engine(loadSavedGame: false)
    do {
      let staged = try await PreparedRadio.prepare(request, in: mods, catalog: catalog)
      staged.discard()
    } catch {
      engine.stopped(by: error)
      try require(engine.existingRadioMod?.path == folder.path, "The failure carries the existing mod's folder")
      let lines = (engine.failure ?? "").split(separator: "\n").map(String.init)
      try require(lines.count > 1 && !lines[0].contains(folder.path), "The message stays on its own first line")
      try require(lines.dropFirst().contains(folder.path), "The details show the folder's path")
      try require(try fm.contentsOfDirectory(atPath: mods.path) == ["Radio Restoration"],
                  "The existing mod stays alone in Mods")
      try require(try fm.contentsOfDirectory(atPath: folder.path) == ["kept.bin"] && Data(contentsOf: kept) == bytes,
                  "The existing mod keeps its files")
      engine.stopped(by: Failure("Another failure."))
      try require(engine.existingRadioMod == nil, "Another failure has no folder to show")
      engine.stopped(by: error)
      try require(engine.existingRadioMod?.path == folder.path, "The same failure shows the folder again")
      engine.failure = nil
      try require(engine.existingRadioMod == nil, "A cleared failure forgets the folder")
      return
    }
    throw Failure("The Builder accepted a build over an existing mod.")
  }

  private static func checkInstall(_ input: RadioInput, mods: URL, catalog: URL) async throws {
    let request = RadioRequest(input: input, options: RadioOptions())
    let prepared = try await PreparedRadio.prepare(request, in: mods, catalog: catalog)
    defer { prepared.discard() }
    let visibleName = "Radio Restoration"
    let fm = FileManager.default
    let items = try fm.contentsOfDirectory(atPath: mods.path)
    try require(!items.contains(visibleName), "Preparation keeps the incomplete mod hidden")
    let installed = try prepared.install()
    let sizes = [RadioInput.rpfPath: 676_575_232, "update/pc/audio/config/GAME.DAT16": 268_136,
                 "update/TBoGT/e2_radio.xml": 195, "update/TLAD/pc/audio/sfx/RR_EP1_SFX.rpf": 221_806_592]
    for (path, size) in sizes {
      try require(FileDigest.hasSize(installed.appendingPathComponent(path), size), "Installed \(path)")
    }
    let base = try stations(installed.appendingPathComponent(RadioStationList.basePath))
    let episodes = try stations(installed.appendingPathComponent("update/pc/audio/config/eflc_GAME.DAT16"))
    try require(episodes.count == 23 && RadioStationList.episodeStations.isSubset(of: episodes),
                "The episodes keep all their stations")
    try require(base == episodes.filter { !RadioStationList.episodeStations.contains($0) },
                "GTA IV keeps the original station order and leaves out the three EFLC stations")
    do {
      let second = try await PreparedRadio.prepare(request, in: mods, catalog: catalog)
      second.discard()
    } catch {
      try require(fm.fileExists(atPath: installed.path), "The existing mod stays in place")
      return
    }
    throw Failure("The Builder accepted a second install over an existing mod.")
  }

  private static func checkSharedInstall(_ input: RadioInput, mods: URL, catalog: URL) async throws {
    let options = RadioOptions(postCut: true, split: false)
    let request = RadioRequest(input: input, options: options)
    let prepared = try await PreparedRadio.prepare(request, in: mods, catalog: catalog)
    defer { prepared.discard() }
    let installed = try prepared.install()
    let file = installed.appendingPathComponent(RadioStationList.basePath)
    try require(FileDigest.hasSize(file, 268_320), "The mixed playlist uses opCLASSIC.dat")
    let base = try stations(file)
    try require(base.count == 23 && RadioStationList.episodeStations.isSubset(of: base),
                "The shared playlist keeps all stations")
  }

  private static func stations(_ file: URL) throws -> [UInt32] {
    try RadioStationList(Data(contentsOf: file)).stationIDs
  }

  private static func rejectInvalidArchive(_ validArchive: URL, root: URL, catalog: URL) async throws {
    let fm = FileManager.default
    let truncated = root.appendingPathComponent("truncated.rar")
    try Data([0]).write(to: truncated)
    let changed = root.appendingPathComponent("changed.rar")
    try fm.copyItem(at: validArchive, to: changed)
    let handle = try FileHandle(forWritingTo: changed)
    try handle.write(contentsOf: Data([0]))
    try handle.close()

    for (index, bad) in [truncated, changed].enumerated() {
      let mods = root.appendingPathComponent("invalid-mods-\(index)")
      let request = RadioRequest(input: try RadioInput(bad), options: RadioOptions())
      do {
        let staged = try await PreparedRadio.prepare(request, in: mods, catalog: catalog)
        staged.discard()
      } catch {
        try require(fm.contentsOfDirectory(atPath: mods.path).isEmpty, "Failed preparation cleans up")
        continue
      }
      throw Failure("The Builder accepted an invalid archive (\(bad.lastPathComponent)).")
    }
  }

  private static func require(_ condition: @autoclosure () throws -> Bool, _ message: String) throws {
    guard try condition() else { throw Failure(message) }
  }
}
