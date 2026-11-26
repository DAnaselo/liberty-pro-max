// Identify the game data and supply the executable used by both translators.

import CryptoKit
import Foundation

struct GameInput: Sendable {
  let folder: URL
  let needsPatch: Bool

  private static let executableName = "GTAIV.exe"
  static let patchURL = URL(string: "https://updates.rockstargames.com/patches/gtaiv/GTA_IV_EFIGS_PATCH_8.exe")!
  private static let patchSize = 132_317_817
  private static let patchDigest =
    "0e12b0cc45b9716fabd9b48305cf93329044dc977684d358a1e4b8fbf7356219"

  static var extractor: String? {
    ["/opt/homebrew/bin/7zz", "/usr/local/bin/7zz"].first {
      FileManager.default.isExecutableFile(atPath: $0)
    }
  }

  static func inspect(_ selection: URL) throws -> GameInput {
    let fm = FileManager.default
    let selected = selection.lastPathComponent == executableName
      ? selection.deletingLastPathComponent() : selection
    let nested = selected.appendingPathComponent("GTAIV", isDirectory: true)
    let folder = [selected, nested].first {
      (try? $0.appendingPathComponent(executableName)
        .resourceValues(forKeys: [.isRegularFileKey]).isRegularFile) == true
    }
    guard let folder else {
      throw Failure("Choose the GTA IV folder that contains GTAIV.exe.")
    }
    for name in ["pc", "common"] {
      let directory = folder.appendingPathComponent(name)
      var isDirectory: ObjCBool = false
      guard fm.fileExists(atPath: directory.path, isDirectory: &isDirectory),
            isDirectory.boolValue else {
        throw Failure("The game folder is missing the \(name) directory.")
      }
    }

    let executable = folder.appendingPathComponent(executableName)
    if try digest(executable, size: Kit.exeSize) == Kit.exeSHA256 {
      return GameInput(folder: folder, needsPatch: false)
    }
    if try hasCompleteEditionVersion(executable) {
      for name in ["TLAD", "TBoGT"] {
        let episode = folder.appendingPathComponent(name)
        var isDirectory: ObjCBool = false
        guard fm.fileExists(atPath: episode.path, isDirectory: &isDirectory),
              isDirectory.boolValue else {
          throw Failure("The Complete Edition folder is missing \(name).")
        }
      }
      return GameInput(folder: folder, needsPatch: true)
    }
    throw Failure("Choose a Complete Edition install or Rockstar's GTAIV.exe 1.0.8.0.")
  }

  /// A bounded check for the fixed Windows file version 1.2.0.x.
  private static func hasCompleteEditionVersion(_ url: URL) throws -> Bool {
    let maxSize = 64 * 1024 * 1024
    let handle = try FileHandle(forReadingFrom: url)
    defer { try? handle.close() }
    guard let bytes = try handle.read(upToCount: maxSize + 1),
          bytes.count <= maxSize, bytes.starts(with: [0x4D, 0x5A]) else {
      return false
    }
    let signature = Data([0xBD, 0x04, 0xEF, 0xFE, 0, 0, 1, 0])
    guard let version = bytes.range(of: signature),
          bytes.count >= version.upperBound + 8 else { return false }
    let start = version.upperBound
    return bytes[start..<(start + 4)].elementsEqual([2, 0, 1, 0])
      && bytes[(start + 6)..<(start + 8)].elementsEqual([0, 0])
  }

  /// The staging folder belongs to the caller and is removed after the build.
  func executable(patch: URL?, staging: URL) async throws -> URL {
    if !needsPatch {
      let executable = folder.appendingPathComponent(Self.executableName)
      guard try Self.digest(executable, size: Kit.exeSize) == Kit.exeSHA256 else {
        throw Failure("GTAIV.exe changed. Choose the game folder again.")
      }
      return executable
    }
    guard let patch else { throw Failure("Choose Rockstar's Patch 8 installer.") }
    guard let extractor = Self.extractor else {
      throw Failure("Install 7-Zip with brew install sevenzip, then retry.")
    }
    return try await Self.extractPatch(patch, using: extractor, staging: staging)
  }

  private static func extractPatch(_ patch: URL, using extractor: String,
                                   staging: URL) async throws -> URL {
    let invalidPatch = Failure(
      "Choose the GTA IV Patch 8 installer for English, French, Italian, German and Spanish.")
    let source = patch.resolvingSymlinksInPath()
    let values = try source.resourceValues(forKeys: [.fileSizeKey, .isRegularFileKey])
    guard values.isRegularFile == true, values.fileSize == patchSize else {
      throw invalidPatch
    }
    let installer = staging.appendingPathComponent("Patch8.exe")
    let executable = staging.appendingPathComponent(executableName)
    try FileManager.default.copyItem(at: source, to: installer)
    guard try digest(installer, size: patchSize) == patchDigest else {
      throw invalidPatch
    }
    let result = await Run.run(extractor,
      ["x", "-so", "-bsp0", "--", installer.path, "$0/GTAIV.exe"],
      stdoutFile: executable.path)
    try Task.checkCancellation()
    guard result.ok else {
      throw Failure("Could not extract GTAIV.exe from Patch 8.\n" + result.output.suffix(600))
    }
    guard try digest(executable, size: Kit.exeSize) == Kit.exeSHA256 else {
      throw Failure("Patch 8 did not yield the expected GTAIV.exe 1.0.8.0.")
    }
    return executable
  }

  /// Check the input size and read at most 32 chunks plus one EOF check.
  private static func digest(_ url: URL, size: Int) throws -> String? {
    let values = try url.resourceValues(forKeys: [.fileSizeKey, .isRegularFileKey])
    guard values.isRegularFile == true, values.fileSize == size else { return nil }
    let handle = try FileHandle(forReadingFrom: url)
    defer { try? handle.close() }
    let chunkSize = 4 * 1024 * 1024
    var remaining = size
    var hash = SHA256()
    for _ in 0..<32 where remaining > 0 {
      guard let chunk = try handle.read(upToCount: min(remaining, chunkSize)),
            !chunk.isEmpty else { return nil }
      hash.update(data: chunk)
      remaining -= chunk.count
    }
    guard remaining == 0, (try handle.read(upToCount: 1) ?? Data()).isEmpty
    else { return nil }
    return hash.finalize().map { String(format: "%02x", $0) }.joined()
  }
}
