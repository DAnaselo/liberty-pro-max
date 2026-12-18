// Incremental build cache for the Builder: stage-split fingerprints for lift,
// native translation, compilation and link so changes invalidate only the
// affected stage (e.g., a framework-only update skips lift + compile, and a
// header edit keeps lifted code) while validating expected outputs before reuse.

import CryptoKit
import Foundation

struct BuildCache {
  static let schemaVersion = "v3"
  static let fingerprintFile = ".cache-fingerprint"
  static let liftMarker = ".lift-complete"
  static let nativeMarker = ".native-complete"
  static let compileMarker = ".compile-stage"
  static let linkMarker = ".link-complete"

  struct StageFingerprints: Equatable {
    let lift: String
    let native: String
    let compile: String
    let link: String
  }

  struct StageHits: Equatable {
    let lift: Bool
    let native: Bool
    let compile: Bool
    let link: Bool
  }

  let work: URL

  init(work: URL) { self.work = work }

  /// Computes a SHA-256 fingerprint from arbitrary tags and kit inputs
  /// (regular files or directories walked recursively in deterministic order,
  /// skipping hidden `.*` entries).
  static func hashInputs(tags: [String], kitInputs: [URL]) throws -> String {
    var hasher = SHA256()
    func feed(_ s: String) {
      hasher.update(data: Data(s.utf8))
      hasher.update(data: Data([0]))
    }
    feed(schemaVersion)
    for t in tags { feed(t) }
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

  /// Backwards-compatible monolithic fingerprint helper.
  static func fingerprint(exeSHA256: String, clangVersion: String, sdkName: String,
                          kitInputs: [URL]) throws -> String {
    try hashInputs(tags: [exeSHA256, clangVersion, sdkName], kitInputs: kitInputs)
  }

  /// Computes independent stage fingerprints so only affected stages rebuild.
  static func stageFingerprints(exeSHA256: String, clangVersion: String, cpuTarget: String,
                                sdkName: String, liftInputs: [URL], nativeInputs: [URL],
                                compileInputs: [URL], linkInputs: [URL]) throws -> StageFingerprints {
    let lift = try hashInputs(tags: ["lift", exeSHA256], kitInputs: liftInputs)
    let native = try hashInputs(tags: ["native", exeSHA256], kitInputs: nativeInputs)
    let compile = try hashInputs(tags: ["compile", lift, native, clangVersion, cpuTarget, sdkName],
                                 kitInputs: compileInputs)
    let link = try hashInputs(tags: ["link", compile, clangVersion, sdkName], kitInputs: linkInputs)
    return StageFingerprints(lift: lift, native: native, compile: compile, link: link)
  }

  private func readMarker(_ name: String) -> String? {
    (try? String(contentsOf: work.appendingPathComponent(name), encoding: .utf8))?
      .trimmingCharacters(in: .whitespacesAndNewlines)
  }

  private func writeMarker(_ name: String, value: String) throws {
    let url = work.appendingPathComponent(name)
    try value.write(to: url, atomically: true, encoding: .utf8)
  }

  /// §15: Prepares `work` with stage-specific invalidation:
  /// - lift mismatch clears lifted generated/*.cpp/*.h + obj + lto-cache + gtaiv
  /// - native mismatch clears generated/native + native.cpp.o + gtaiv
  /// - compile mismatch clears obj + lto-cache + gtaiv (keeps generated/)
  /// - link mismatch clears gtaiv + link marker only (keeps generated/ and obj/)
  @discardableResult
  func prepareStages(_ stages: StageFingerprints, forceClean: Bool = false) throws -> StageHits {
    let fm = FileManager.default
    if forceClean {
      clearArtifacts()
    }
    let liftHit = !forceClean && readMarker(Self.liftMarker) == stages.lift
    let nativeHit = !forceClean && readMarker(Self.nativeMarker) == stages.native
    let compileHit = !forceClean && liftHit && nativeHit && readMarker(Self.compileMarker) == stages.compile
    let linkHit = !forceClean && compileHit && readMarker(Self.linkMarker) == stages.link

    if !liftHit {
      // Remove lifted C++/header files in generated/ while leaving native/ if nativeHit.
      let gen = work.appendingPathComponent("generated")
      if let items = try? fm.contentsOfDirectory(at: gen, includingPropertiesForKeys: nil) {
        for item in items where item.lastPathComponent != "native" {
          try? fm.removeItem(at: item)
        }
      }
      try? fm.removeItem(at: work.appendingPathComponent(Self.liftMarker))
    }
    if !nativeHit {
      try? fm.removeItem(at: work.appendingPathComponent("generated/native"))
      try? fm.removeItem(at: work.appendingPathComponent(Self.nativeMarker))
    }
    if !compileHit {
      try? fm.removeItem(at: work.appendingPathComponent("obj"))
      try? fm.removeItem(at: work.appendingPathComponent("lto-cache"))
      try? fm.removeItem(at: work.appendingPathComponent(Self.compileMarker))
    }
    if !linkHit {
      try? fm.removeItem(at: work.appendingPathComponent("gtaiv"))
      try? fm.removeItem(at: work.appendingPathComponent(Self.linkMarker))
    }

    try fm.createDirectory(at: work.appendingPathComponent("generated/native"), withIntermediateDirectories: true)
    try fm.createDirectory(at: work.appendingPathComponent("obj"), withIntermediateDirectories: true)
    try writeMarker(Self.compileMarker, value: stages.compile)
    try writeMarker(Self.fingerprintFile, value: stages.link)
    return StageHits(lift: liftHit, native: nativeHit, compile: compileHit, link: linkHit)
  }

  /// Monolithic prepare retained for backwards compatibility with existing callers/checks.
  @discardableResult
  func prepare(fingerprint: String, forceClean: Bool = false) throws -> Bool {
    let fm = FileManager.default
    let previous = readMarker(Self.fingerprintFile)
    let matched = !forceClean && previous == fingerprint
    if !matched {
      clearArtifacts()
      try fm.createDirectory(at: work, withIntermediateDirectories: true)
      try writeMarker(Self.fingerprintFile, value: fingerprint)
    }
    try fm.createDirectory(at: work.appendingPathComponent("generated/native"), withIntermediateDirectories: true)
    try fm.createDirectory(at: work.appendingPathComponent("obj"), withIntermediateDirectories: true)
    return matched
  }

  func markLiftComplete(_ fingerprint: String) {
    try? writeMarker(Self.liftMarker, value: fingerprint)
  }

  func markNativeComplete(_ fingerprint: String) {
    try? writeMarker(Self.nativeMarker, value: fingerprint)
  }

  /// Validates lift marker AND that all expected generated outputs exist and
  /// are non-empty (if `expectedOutputs` is provided).
  func isLiftComplete(_ fingerprint: String, expectedOutputs: [URL] = []) -> Bool {
    guard readMarker(Self.liftMarker) == fingerprint else { return false }
    let fm = FileManager.default
    if !expectedOutputs.isEmpty {
      for url in expectedOutputs {
        guard let attrs = try? fm.attributesOfItem(atPath: url.path),
              let sz = attrs[.size] as? NSNumber, sz.int64Value > 0 else {
          return false
        }
      }
      return true
    }
    let gen = work.appendingPathComponent("generated")
    let items = (try? fm.contentsOfDirectory(atPath: gen.path)) ?? []
    return items.contains { $0.hasSuffix(".cpp") || $0.hasSuffix(".h") }
  }

  func markLinkComplete(_ fingerprint: String) {
    try? writeMarker(Self.linkMarker, value: fingerprint)
  }

  /// True when `output` is missing, empty, or older than `source` — OR when a
  /// non-nil `source` itself does not exist (refuse reusing an object for a
  /// missing source file).
  static func needsOutput(output: URL, newerThan source: URL?) -> Bool {
    let fm = FileManager.default
    guard let outAttrs = try? fm.attributesOfItem(atPath: output.path),
          let outSize = outAttrs[.size] as? NSNumber, outSize.int64Value > 0 else {
      return true
    }
    guard let source else { return false }
    guard let outDate = outAttrs[.modificationDate] as? Date,
          let srcAttrs = try? fm.attributesOfItem(atPath: source.path),
          let srcDate = srcAttrs[.modificationDate] as? Date else {
      return true
    }
    return outDate < srcDate
  }

  /// True when the linked binary is missing, marker does not match, or any
  /// object output is missing/newer than the binary.
  func needsLink(fingerprint: String, objects: [URL]) -> Bool {
    guard readMarker(Self.linkMarker) == fingerprint else { return true }
    let binary = work.appendingPathComponent("gtaiv")
    let fm = FileManager.default
    guard let binAttrs = try? fm.attributesOfItem(atPath: binary.path),
          let binSize = binAttrs[.size] as? NSNumber, binSize.int64Value > 0,
          let binDate = binAttrs[.modificationDate] as? Date else {
      return true
    }
    for obj in objects {
      guard let objAttrs = try? fm.attributesOfItem(atPath: obj.path),
            let objSize = objAttrs[.size] as? NSNumber, objSize.int64Value > 0,
            let objDate = objAttrs[.modificationDate] as? Date else {
        return true
      }
      if objDate > binDate { return true }
    }
    return false
  }

  /// Removes only cached build artifacts (`generated/`, `obj/`, `lto-cache/`,
  /// `gtaiv`, and stage markers).
  func clearArtifacts() {
    let fm = FileManager.default
    for rel in ["generated", "obj", "lto-cache", "gtaiv",
                Self.fingerprintFile, Self.liftMarker, Self.nativeMarker,
                Self.compileMarker, Self.linkMarker] {
      try? fm.removeItem(at: work.appendingPathComponent(rel))
    }
  }

  /// Total size in bytes of cached build artifacts currently on disk.
  func cachedBytes() -> Int64 {
    let fm = FileManager.default
    var total: Int64 = 0
    for rel in ["generated", "obj", "lto-cache", "gtaiv"] {
      let url = work.appendingPathComponent(rel)
      var isDir: ObjCBool = false
      guard fm.fileExists(atPath: url.path, isDirectory: &isDir) else { continue }
      if !isDir.boolValue {
        total += (try? fm.attributesOfItem(atPath: url.path)[.size] as? NSNumber)?.int64Value ?? 0
        continue
      }
      if let e = fm.enumerator(at: url, includingPropertiesForKeys: [.fileSizeKey, .isRegularFileKey]) {
        for case let item as URL in e {
          let vals = try? item.resourceValues(forKeys: [.fileSizeKey, .isRegularFileKey])
          if vals?.isRegularFile == true { total += Int64(vals?.fileSize ?? 0) }
        }
      }
    }
    return total
  }
}
