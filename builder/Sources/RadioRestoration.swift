// Verify the original Radio Restoration archive and install a playlist as a mod.

import Darwin
import Foundation

struct RadioOptions: Sendable {
  var postCut = false
  var beta = false
  var split = true

  var presets: [String] {
    let playlist: String
    if beta {
      playlist = postCut ? "opALL.dat" : "opVANILLABETA.dat"
    } else {
      playlist = postCut ? "opCLASSIC.dat" : "opVANILLA.dat"
    }
    guard split else { return [playlist] }
    return [playlist, "opSPLITbase.dat", beta ? "opSPLITBETA.dat" : "opSPLITVANILLA.dat"]
  }
}

struct RadioInput: Sendable {
  static let archiveName = "Radio.Restoration.Mod.23-05-2025.rar"
  static let archiveSize = 1_020_971_583
  static let archiveSHA256 = "93a8ee058a3ac5c1731dc7ee9f404ddb58d4ae732f136fd1fe5cfc56b9aa887b"
  static let baseArchiveName = "data1.dat"
  static let archiveFolder = "Resources/Radio Restorer"
  static let rpfPath = "update/pc/audio/sfx/RADIO_RESTORATION.rpf"
  static let releaseURL = URL(string: "https://github.com/Tomasak/GTA-Downgraders/releases/tag/iv-latest")!

  let source: URL

  init(_ url: URL) throws {
    source = url.standardizedFileURL
    var isDirectory: ObjCBool = false
    let existsAsDirectory = FileManager.default.fileExists(atPath: source.path, isDirectory: &isDirectory)
      && isDirectory.boolValue
    guard !existsAsDirectory, !source.hasDirectoryPath,
          source.pathExtension.caseInsensitiveCompare("rar") == .orderedSame else {
      throw Failure("Choose the Radio Restoration .rar archive (\(Self.archiveName)).")
    }
  }
}

struct RadioRequest: Sendable {
  let input: RadioInput
  let options: RadioOptions
}

/// A Radio Restoration folder is already in Mods. The first line is the
/// message; the folder's path follows it in the details.
struct ExistingRadioMod: LocalizedError {
  let folder: URL

  var errorDescription: String? {
    "Move the existing Radio Restoration folder out of Mods before building.\n" + folder.path
  }
}

struct PreparedRadio: Sendable {
  private static let name = "Radio Restoration"
  private let work: URL
  private let destination: URL

  static var modsFolder: URL {
    let environment = ProcessInfo.processInfo.environment
    if let root = environment["XDG_DATA_HOME"], !root.isEmpty {
      return URL(fileURLWithPath: root).appendingPathComponent("gtaiv/drive_c/mods")
    }
    return FileManager.default.homeDirectoryForCurrentUser
      .appendingPathComponent("Library/Application Support/gtaiv/drive_c/mods")
  }

  /// Extract into a hidden folder on the same volume as the final mod.
  static func prepare(_ request: RadioRequest, in mods: URL,
                      catalog: URL) async throws -> PreparedRadio {
    let fm = FileManager.default
    let destination = mods.appendingPathComponent(name, isDirectory: true)
    guard !fm.fileExists(atPath: destination.path) else {
      throw ExistingRadioMod(folder: destination)
    }
    try fm.createDirectory(at: mods, withIntermediateDirectories: true)
    let work = mods.appendingPathComponent(".radio-" + UUID().uuidString, isDirectory: true)
    try fm.createDirectory(at: work, withIntermediateDirectories: false,
                           attributes: [.posixPermissions: 0o700])
    let stage = PreparedRadio(work: work, destination: destination)
    do {
      let package = try RadioPackage(catalog: catalog)
      try await package.stage(request, in: work)
      return stage
    } catch {
      stage.discard()
      throw error
    }
  }

  /// Publish the complete directory and refuse to overwrite another mod.
  func install() throws -> URL {
    let source = work.appendingPathComponent("mod")
    guard renamex_np(source.path, destination.path, UInt32(RENAME_EXCL)) == 0 else {
      let reason = String(cString: strerror(errno))
      throw Failure("Could not install Radio Restoration. \(reason)")
    }
    return destination
  }

  func discard() { try? FileManager.default.removeItem(at: work) }
}

private struct RadioPackage {
  private struct Archive: Decodable {
    struct Member: Decodable {
      let path: String
      let size: Int
    }
    let sha256: String
    let size: Int
    let files: [Member]
  }

  private let catalog: [String: Archive]

  init(catalog url: URL) throws {
    catalog = try JSONDecoder().decode([String: Archive].self, from: Data(contentsOf: url))
  }

  func stage(_ request: RadioRequest, in work: URL) async throws {
    guard let extractor = GameInput.extractor else {
      throw Failure(GameInput.missingExtractorMessage)
    }
    let names = [RadioInput.baseArchiveName] + request.options.presets
    for name in names {
      guard catalog[name] != nil else {
        throw Failure("The Builder is missing the file list for \(name).")
      }
    }

    let fm = FileManager.default
    let archiveSource = request.input.source.resolvingSymlinksInPath()
    let archiveCopy = work.appendingPathComponent("radio.rar")
    try Self.copyArchive(archiveSource, to: archiveCopy,
                         size: RadioInput.archiveSize, digest: RadioInput.archiveSHA256)

    let dats = work.appendingPathComponent("dats", isDirectory: true)
    try fm.createDirectory(at: dats, withIntermediateDirectories: false)
    let members = names.map { "\(RadioInput.archiveFolder)/\($0)" }
    let extractRar = await Run.run(extractor,
      ["e", "-y", "-bsp0", "-o" + dats.path, "--", archiveCopy.path] + members)
    try Task.checkCancellation()
    guard extractRar.ok else {
      throw Failure("Could not extract \(RadioInput.archiveName).\n" + extractRar.output.suffix(600))
    }
    try fm.removeItem(at: archiveCopy)

    for name in names {
      try Task.checkCancellation()
      guard let archive = catalog[name] else {
        throw Failure("The Builder is missing the file list for \(name).")
      }
      let datFile = dats.appendingPathComponent(name)
      let directory = try await extract(archive, from: datFile, named: name, in: work)
      try stageFiles(archive.files, from: directory, in: work)
      try fm.removeItem(at: directory)
    }
    try fm.removeItem(at: dats)

    if request.options.split {
      let basePlaylist = work.appendingPathComponent("mod/" + RadioStationList.basePath)
      var metadata = try Data(contentsOf: basePlaylist)
      try RadioStationList.removeEpisodeStations(from: &metadata)
      try metadata.write(to: basePlaylist, options: .atomic)
    }
  }

  private func extract(_ archive: Archive, from datFile: URL,
                       named name: String, in work: URL) async throws -> URL {
    let fm = FileManager.default
    guard try FileDigest.sha256(datFile, size: archive.size) == archive.sha256 else {
      throw Self.invalidDat(name)
    }
    let directory = work.appendingPathComponent(name + "-files", isDirectory: true)
    let result = await Run.run("/usr/bin/unzip", ["-qq", "-n", datFile.path, "-d", directory.path],
                               env: ["LC_ALL": "C", "UNZIP": "", "UNZIPOPT": ""])
    try Task.checkCancellation()
    guard result.ok else { throw Failure("Could not extract \(name).\n" + result.output.suffix(600)) }
    try fm.removeItem(at: datFile)
    return directory
  }

  private func stageFiles(_ files: [Archive.Member], from directory: URL,
                          in work: URL) throws {
    let fm = FileManager.default
    let overlay = work.appendingPathComponent("mod", isDirectory: true)
    for file in files {
      try Task.checkCancellation()
      let source = directory.appendingPathComponent(file.path)
      let target = overlay.appendingPathComponent(Self.normalizeEpisode(file.path))
      try fm.createDirectory(at: target.deletingLastPathComponent(), withIntermediateDirectories: true)
      if fm.fileExists(atPath: target.path) { try fm.removeItem(at: target) }
      try Self.checkFile(source, size: file.size)
      try fm.moveItem(at: source, to: target)
    }
  }

  private static func normalizeEpisode(_ path: String) -> String {
    var parts = path.split(separator: "/").map(String.init)
    if parts.count >= 2 {
      switch parts[1].lowercased() {
      case "tbogt": parts[1] = "TBoGT"
      case "tlad": parts[1] = "TLAD"
      default: break
      }
    }
    return parts.joined(separator: "/")
  }

  private static func checkFile(_ url: URL, size: Int) throws {
    guard FileDigest.hasSize(url, size) else { throw invalidDat(url.lastPathComponent) }
  }

  private static func copyArchive(_ source: URL, to target: URL, size: Int, digest: String) throws {
    guard FileDigest.hasSize(source, size) else { throw invalidArchive }
    try FileManager.default.copyItem(at: source, to: target)
    guard try FileDigest.sha256(target, size: size) == digest else {
      throw invalidArchive
    }
  }

  private static var invalidArchive: Failure {
    Failure("Choose the unmodified 23 May 2025 Radio Restoration archive (\(RadioInput.archiveName)). Its size or SHA-256 did not match.")
  }

  private static func invalidDat(_ name: String) -> Failure {
    Failure("\(name) is missing or differs from the 23 May 2025 Radio Restoration release.")
  }
}
