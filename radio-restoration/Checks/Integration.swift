// Purpose: Exercise the release, transaction, and recovery paths in isolation.

import Foundation

@main
struct Integration {
   @MainActor static func main() throws {
      let arguments = CommandLine.arguments
      guard arguments.count == 4, !arguments[1].isEmpty,
         !arguments[2].isEmpty, !arguments[3].isEmpty
      else {
         throw InstallerError(
            "Pass the radio DAT, GTA IV and FusionFix paths.")
      }
      let payload = URL(fileURLWithPath: arguments[1])
      let gameSource = URL(fileURLWithPath: arguments[2])
      let fusionSource = URL(fileURLWithPath: arguments[3])
      let directory = URL(fileURLWithPath: "build")
         .appendingPathComponent("check-" + UUID().uuidString)
      let game = directory.appendingPathComponent("GTAIV")
      try GameFiles.createDirectory(game)
      defer { try? GameFiles.manager.removeItem(at: directory) }

      try checkExplicitPlaylistMode()
      try checkPresets()
      try checkInstallation(game, gameSource, fusionSource, payload)
      try checkRecovery(game)
      try checkExport(in: directory, payload: payload)
   }

   /// Keeps shared radio from becoming an implicit install option.
   @MainActor private static func checkExplicitPlaylistMode() throws {
      let model = InstallerModel()
      try require(model.selectedOptions == nil, "No startup preset")
      model.keepPostCutSongs = false
      try require(
         model.selectedOptions == nil,
         "Choosing a base playlist must not implicitly share Episodes tracks"
      )
      model.splitRadio = true
      try require(model.selectedOptions?.split == true, "Choose separate")
      model.splitRadio = false
      try require(model.selectedOptions?.split == false, "Choose shared")
      model.keepPostCutSongs = nil
      try require(model.selectedOptions == nil, "Base playlist is required")
      print("PASS: explicit playlist mode")
   }

   /// Checks every combination against the decoded Windows installer.
   private static func checkPresets() throws {
      let variants: [(Bool, Bool, String)] = [
         (false, false, "opCLASSIC.dat"),
         (true, false, "opVANILLA.dat"),
         (false, true, "opVANILLABETA.dat"),
         (true, true, "opALL.dat"),
      ]
      for (postCut, beta, base) in variants {
         var options = RadioOptions(postCut: postCut, beta: beta, split: false)
         try require(
            options.archives == ["data1.dat", base], "Shared presets")
         options.split = true
         let episodes = beta ? "opSPLITBETA.dat" : "opSPLITVANILLA.dat"
         try require(
            options.archives == [
               "data1.dat", base, "opSPLITbase.dat", episodes,
            ],
            "Split presets"
         )
      }
      print("PASS: eight playlist combinations")
   }

   /// Checks that install, split conversion, and removal preserve user files.
   private static func checkInstallation(
      _ game: URL, _ gameSource: URL, _ fusion: URL, _ payload: URL
   ) throws {
      let exe = try GameFiles.resolve("GTAIV.exe", in: gameSource)
      try GameFiles.copy(exe, to: game.appendingPathComponent("GTAIV.exe"))
      for episode in ["TBoGT", "TLAD"] {
         try GameFiles.createDirectory(game.appendingPathComponent(episode))
      }

      let package = ModPackage(resources: URL(fileURLWithPath: "Resources"))
      let installation = Installation(game: game)
      let override = try writeFixture(
         "previous playlist",
         at: "update/pc/audio/config/game.dat16", in: game
      )
      let oldSplit = try writeFixture(
         "manual split config",
         at: "update/TBoGT/setup2.xml", in: game
      )
      let otherMod = try writeFixture(
         "other audio mod",
         at: "update/TLAD/pc/audio/config/other.dat", in: game
      )

      let shared = RadioOptions(postCut: false, split: false)
      try installation.install(
         shared, payload: payload, fusionSource: fusion,
         package: package, progress: { print($0) }
      )
      try require(
         try installation.status().options == shared, "Shared receipt")
      try require(
         try GameFiles.type(of: oldSplit) == nil, "Old split disabled")
      try require(
         try GameFiles.fusionVersion(at: game) != nil, "FusionFix copy")
      let assets = [
         "update/pc/audio/sfx/RADIO_RESTORATION.rpf": 676_575_232,
         "update/TBoGT/pc/audio/sfx/RR_EP2_SFX.rpf": 296_474_624,
         "update/TLAD/pc/audio/sfx/RR_EP1_SFX.rpf": 221_806_592,
         "update/common/text/americanRR.gxt": 9_620,
      ]
      for (asset, size) in assets {
         let url = try GameFiles.resolve(asset, in: game)
         let values = try url.resourceValues(forKeys: [.fileSizeKey])
         try require(values.fileSize == size, "Installed size of " + asset)
      }

      let split = RadioOptions(postCut: true, beta: true, split: true)
      let sharedPlaylist = try GameFiles.digest(of: override)
      try installation.install(
         split, payload: payload, fusionSource: nil,
         package: package, progress: { print($0) }
      )
      try require(try installation.status().options == split, "Split receipt")
      try require(
         try GameFiles.digest(of: override) != sharedPlaylist,
         "Different base playlist"
      )
      let episodeConfig = try GameFiles.resolve(
         "update/TBoGT/e2_radio.xml", in: game
      )
      let values = try episodeConfig.resourceValues(forKeys: [.fileSizeKey])
      try require(
         values.fileSize == 195, "Split config wins over common files")
      let episodes = try GameFiles.resolve(
         "update/pc/audio/config/eflc_GAME.DAT16", in: game)
      let episodeDigest =
         "7b1c3259f785c3f5b71fff13e79716a53"
         + "20d85d249cf81d9feadc3bf2f33ec14"
      try require(
         try GameFiles.digest(of: episodes) == episodeDigest,
         "Episodes use the split beta playlist from the original release"
      )
      try require(
         try GameFiles.type(of: oldSplit) == .typeRegular,
         "Split setup restored for split mode"
      )

      try installation.remove(progress: { print($0) })
      try require(try installation.status().options == nil, "Removal receipt")
      try require(
         try String(contentsOf: override, encoding: .utf8)
            == "previous playlist", "Previous playlist restored"
      )
      try require(
         try String(contentsOf: oldSplit, encoding: .utf8)
            == "manual split config", "Previous split config restored"
      )
      try require(
         try String(contentsOf: otherMod, encoding: .utf8)
            == "other audio mod", "Unrelated mod preserved"
      )
      try require(
         try GameFiles.fusionVersion(at: game) == nil,
         "App-installed dependency removed"
      )
      for asset in assets.keys {
         let url = try GameFiles.resolve(asset, in: game)
         try require(try GameFiles.type(of: url) == nil, "Removed " + asset)
      }
      print("PASS: real archive, FusionFix, preset change, and removal")
   }

   /// Creates a durable journal like one left before the receipt is committed.
   private static func checkRecovery(_ game: URL) throws {
      let operation = UUID().uuidString
      let path = "update/recovery-check.dat"
      let backupPath = operation + "/before/fixture"
      let state = game.appendingPathComponent(".radio-restoration")
      let target = try writeFixture("new", at: path, in: game)
      let backup = try writeFixture("old", at: backupPath, in: state)
      let oldDigest = try GameFiles.digest(of: backup) ?? ""
      let newDigest = try GameFiles.digest(of: target) ?? ""
      let change = [
         "path": path, "previous": oldDigest, "next": newDigest,
         "backup": backupPath,
      ]
      let journal: [String: Any] = [
         "operation": operation, "changes": [change],
      ]
      let serialized = try JSONSerialization.data(withJSONObject: journal)
      try serialized.write(to: state.appendingPathComponent("pending.json"))

      let installation = Installation(game: game)
      try require(try installation.status().needsRecovery, "Pending journal")
      try installation.recover()
      try require(try !installation.status().needsRecovery, "Clean recovery")
      try require(
         try String(contentsOf: target, encoding: .utf8) == "old",
         "Uncommitted file restored"
      )
      print("PASS: interrupted-write recovery")
   }

   /// Checks the native mod layout and that a second export keeps it intact.
   private static func checkExport(in parent: URL, payload: URL) throws {
      let package = ModPackage(resources: URL(fileURLWithPath: "Resources"))
      let split = RadioOptions(postCut: false, split: true)
      try ModExport.export(
         split, payload: payload, parent: parent, package: package,
         progress: { print($0) }
      )
      let mod = parent.appendingPathComponent(ModExport.name)
      let files = [
         "update/pc/audio/sfx/RADIO_RESTORATION.rpf": 676_575_232,
         "update/pc/audio/config/GAME.DAT16": 268_320,
         "update/TBoGT/e2_radio.xml": 195,
         "update/TLAD/pc/audio/sfx/RR_EP1_SFX.rpf": 221_806_592,
         "update/common/text/americanRR.gxt": 9_620,
      ]
      for (file, size) in files {
         let path = try GameFiles.resolve(file, in: mod)
         let values = try path.resourceValues(forKeys: [.fileSizeKey])
         try require(values.fileSize == size, "Exported size of " + file)
      }
      let shared = RadioOptions(postCut: true, split: false)
      var refused = false
      do {
         try ModExport.export(
            shared, payload: payload, parent: parent, package: package,
            progress: { _ in }
         )
      } catch {
         refused = true
      }
      try require(refused, "Existing mod is refused")
      let xml = try GameFiles.resolve("update/TBoGT/e2_radio.xml", in: mod)
      let values = try xml.resourceValues(forKeys: [.fileSizeKey])
      try require(values.fileSize == 195, "Existing mod stays intact")
      print("PASS: native mod export and duplicate export refusal")
   }

   /// Writes a small fixture within the temporary test installation.
   private static func writeFixture(
      _ text: String, at path: String, in root: URL
   ) throws -> URL {
      let url = root.appendingPathComponent(path)
      try GameFiles.createDirectory(url.deletingLastPathComponent())
      try Data(text.utf8).write(to: url)
      return url
   }

   /// Surfaces check failures at any optimization level.
   private static func require(
      _ condition: @autoclosure () throws -> Bool, _ message: String
   ) throws {
      if try !condition() {
         throw InstallerError("Check failed. " + message)
      }
   }
}
