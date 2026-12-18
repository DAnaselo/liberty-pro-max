// Incremental build cache for the Builder: fingerprints the kit, game exe and
// compiler so repeat builds (for example adding FusionFix or Radio Restoration,
// or resuming an interrupted build) skip unchanged lift/compile/link steps
// without risking stale objects across Builder or Xcode updates.

import CryptoKit
import Foundation

struct BuildCache {
  static let schemaVersion = "v2"
  static let fingerprintFile = ".cache-fingerprint"
  static let liftMarker = ".lift-complete"
  static let linkMarker = ".link-complete"

  let work: URL

  init(work: URL) { self.work = work }

  /// Computes a SHA-256 fingerprint from the inputs that determine lifted code,
  /// object files and the linked `gtaiv` binary. Each element of `kitInputs`
  /// may be a regular file or a directory (walked recursively in deterministic
  /// path order, skipping hidden `.*` entries) so any header, source, symbol
  /// table or library change in a newer Builder release invalidates the cache.
  static func fingerprint(exeSHA256: String, clangVersion: String, sdkName: String,
                          kitInputs: [URL]) throws -> String {
    var hasher = SHA256()
    func feed(_ s: String) {
      hasher.update(data: Data(s.utf8))
      hasher.update(data: Data([0]))
    }
    feed(schemaVersion)
    feed(exeSHA256)
    feed(clangVersion)
    feed(sdkName)
    let fm = FileManager.default
    var files: [(key: String, url: URL)] = []
    for root in kitInputs.sorted(by: { $0.path < $1.path }) {
      var isDir: ObjCBool = false
      guard fm.fileExists(atPath: root.path, isDirectory: &isDir) else { continue }
      if !isDir.boolValue {
        files.append((root.lastPathComponent, root))
        continue
      }
      let base = root.standardizedFileURL.path
      if let e = fm.enumerator(at: root, includingPropertiesForKeys: [.isRegularFileKey, .isDirectoryKey],
                               options: [.skipsHiddenFiles]) {
        for case let item as URL in e {
          let vals = try? item.resourceValues(forKeys: [.isRegularFileKey])
          guard vals?.isRegularFile == true else { continue }
          let full = item.standardizedFileURL.path
          let rel = full.hasPrefix(base + "/") ? String(full.dropFirst(base.count + 1)) : item.lastPathComponent
          files.append(("\(root.lastPathComponent)/\(rel)", item))
        }
      }
    }
    files.sort { $0.key < $1.key }
    for entry in files {
      feed(entry.key)
      let file = try FileHandle(forReadingFrom: entry.url)
      defer { try? file.close() }
      while let chunk = try file.read(upToCount: 4 * 1024 * 1024), !chunk.isEmpty {
        hasher.update(data: chunk)
      }
      hasher.update(data: Data([0]))
    }
    return hasher.finalize().map { String(format: "%02x", $0) }.joined()
  }

  /// Prepares `work` for a build with `fingerprint`. Returns true if an existing
  /// cache matched and was preserved; returns false if stale artifacts were
  /// cleared (or `forceClean` was requested).
  @discardableResult
  func prepare(fingerprint: String, forceClean: Bool = false) throws -> Bool {
    let fm = FileManager.default
    let fpURL = work.appendingPathComponent(Self.fingerprintFile)
    let previous = (try? String(contentsOf: fpURL, encoding: .utf8))?
      .trimmingCharacters(in: .whitespacesAndNewlines)
    let matched = !forceClean && previous == fingerprint
    if !matched {
      clearArtifacts()
      try fm.createDirectory(at: work, withIntermediateDirectories: true)
      try fingerprint.write(to: fpURL, atomically: true, encoding: .utf8)
    }
    try fm.createDirectory(at: work.appendingPathComponent("generated/native"), withIntermediateDirectories: true)
    try fm.createDirectory(at: work.appendingPathComponent("obj"), withIntermediateDirectories: true)
    return matched
  }

  func markLiftComplete(_ fingerprint: String) {
    let url = work.appendingPathComponent(Self.liftMarker)
    try? fingerprint.write(to: url, atomically: true, encoding: .utf8)
  }

  func isLiftComplete(_ fingerprint: String) -> Bool {
    let marker = (try? String(contentsOf: work.appendingPathComponent(Self.liftMarker), encoding: .utf8))?
      .trimmingCharacters(in: .whitespacesAndNewlines)
    guard marker == fingerprint else { return false }
    let gen = work.appendingPathComponent("generated")
    let items = (try? FileManager.default.contentsOfDirectory(atPath: gen.path)) ?? []
    return items.contains { $0.hasSuffix(".cpp") || $0.hasSuffix(".h") }
  }

  func markLinkComplete(_ fingerprint: String) {
    let url = work.appendingPathComponent(Self.linkMarker)
    try? fingerprint.write(to: url, atomically: true, encoding: .utf8)
  }

  /// True when `output` is missing, empty, or older than `source`.
  static func needsOutput(output: URL, newerThan source: URL?) -> Bool {
    let fm = FileManager.default
    guard let outAttrs = try? fm.attributesOfItem(atPath: output.path),
          let outSize = outAttrs[.size] as? NSNumber, outSize.int64Value > 0 else {
      return true
    }
    guard let source,
          let outDate = outAttrs[.modificationDate] as? Date,
          let srcDate = (try? fm.attributesOfItem(atPath: source.path))?[.modificationDate] as? Date else {
      return false
    }
    return outDate < srcDate
  }

  /// True when the linked binary is missing, marker does not match, or any
  /// object output is newer than the binary.
  func needsLink(fingerprint: String, objects: [URL]) -> Bool {
    let marker = (try? String(contentsOf: work.appendingPathComponent(Self.linkMarker), encoding: .utf8))?
      .trimmingCharacters(in: .whitespacesAndNewlines)
    guard marker == fingerprint else { return true }
    let binary = work.appendingPathComponent("gtaiv")
    let fm = FileManager.default
    guard let binAttrs = try? fm.attributesOfItem(atPath: binary.path),
          let binSize = binAttrs[.size] as? NSNumber, binSize.int64Value > 0,
          let binDate = binAttrs[.modificationDate] as? Date else {
      return true
    }
    for obj in objects {
      guard let objDate = (try? fm.attributesOfItem(atPath: obj.path))?[.modificationDate] as? Date else {
        return true
      }
      if objDate > binDate { return true }
    }
    return false
  }

  /// Removes only cached build artifacts (`generated/`, `obj/`, `lto-cache/`,
  /// `gtaiv`, and markers).
  func clearArtifacts() {
    let fm = FileManager.default
    for rel in ["generated", "obj", "lto-cache", "gtaiv",
                Self.fingerprintFile, Self.liftMarker, Self.linkMarker] {
      try? fm.removeItem(at: work.appendingPathComponent(rel))
    }
  }

  /// Total size in bytes of cached build artifacts currently on disk.
  func cachedBytes() -> Int64 {
    let fm = FileManager.default
    var total: Int64 = 0
    for rel in ["generated", "obj", "lto-cache", "gtaiv"] {
      let url = work.appendingPathComponent(rel)
      guard fm.fileExists(atPath: url.path) else { continue }
      if let values = try? url.resourceValues(forKeys: [.isRegularFileKey, .fileSizeKey]),
         values.isRegularFile == true {
        total += Int64(values.fileSize ?? 0)
        continue
      }
      if let e = fm.enumerator(at: url, includingPropertiesForKeys: [.isRegularFileKey, .fileSizeKey]) {
        for case let file as URL in e {
          if let v = try? file.resourceValues(forKeys: [.isRegularFileKey, .fileSizeKey]),
             v.isRegularFile == true {
            total += Int64(v.fileSize ?? 0)
          }
        }
      }
    }
    return total
  }
}
