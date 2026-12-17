// Verify incremental build cache fingerprinting, invalidation, per-unit
// skip rules, cache clearing, and subprocess cancellation in Run.run.

import Foundation

@main
struct BuildCacheCheck {
  static func main() async throws {
    try checkFingerprints()
    try checkPrepareAndMarkers()
    try checkNeedsOutputAndLink()
    try checkCachedBytesAndClear()
    try await checkRunCancellation()
    print("PASS: build cache fingerprints, invalidates, skips up-to-date outputs and cancels subprocesses cleanly")
  }

  private static func require(_ ok: Bool, _ message: String) throws {
    if !ok { throw Failure(message) }
  }

  private static func tempDir() throws -> URL {
    let url = FileManager.default.temporaryDirectory.appendingPathComponent("lpm-cache-check-\(UUID().uuidString)")
    try FileManager.default.createDirectory(at: url, withIntermediateDirectories: true)
    return url
  }

  private static func checkFingerprints() throws {
    let dir = try tempDir()
    defer { try? FileManager.default.removeItem(at: dir) }
    let a = dir.appendingPathComponent("recipe.json")
    let b = dir.appendingPathComponent("gtaiv.manifest")
    let srcDir = dir.appendingPathComponent("src")
    try FileManager.default.createDirectory(at: srcDir, withIntermediateDirectories: true)
    let hdr = srcDir.appendingPathComponent("launcher_options.h")
    try Data("recipe-v1".utf8).write(to: a)
    try Data("manifest-v1".utf8).write(to: b)
    try Data("#define V 1".utf8).write(to: hdr)

    let fp1 = try BuildCache.fingerprint(exeSHA256: "abc", clangVersion: "clang 17", sdkName: "MacOSX15.sdk",
                                         kitInputs: [a, b, srcDir])
    let fp1Reordered = try BuildCache.fingerprint(exeSHA256: "abc", clangVersion: "clang 17", sdkName: "MacOSX15.sdk",
                                                  kitInputs: [srcDir, b, a])
    try require(fp1 == fp1Reordered, "Fingerprint is independent of kit input order")

    let fpClang = try BuildCache.fingerprint(exeSHA256: "abc", clangVersion: "clang 18", sdkName: "MacOSX15.sdk",
                                             kitInputs: [a, b, srcDir])
    let fpSdk = try BuildCache.fingerprint(exeSHA256: "abc", clangVersion: "clang 17", sdkName: "MacOSX16.sdk",
                                           kitInputs: [a, b, srcDir])
    let fpExe = try BuildCache.fingerprint(exeSHA256: "def", clangVersion: "clang 17", sdkName: "MacOSX15.sdk",
                                           kitInputs: [a, b, srcDir])
    try require(fp1 != fpClang, "Compiler change invalidates fingerprint")
    try require(fp1 != fpSdk, "SDK change invalidates fingerprint")
    try require(fp1 != fpExe, "Executable digest change invalidates fingerprint")

    try Data("#define V 2".utf8).write(to: hdr)
    let fpHeader = try BuildCache.fingerprint(exeSHA256: "abc", clangVersion: "clang 17", sdkName: "MacOSX15.sdk",
                                              kitInputs: [a, b, srcDir])
    try require(fp1 != fpHeader, "Nested header change inside a kit directory invalidates fingerprint")

    try Data("recipe-v2".utf8).write(to: a)
    let fpKit = try BuildCache.fingerprint(exeSHA256: "abc", clangVersion: "clang 17", sdkName: "MacOSX15.sdk",
                                           kitInputs: [a, b, srcDir])
    try require(fpHeader != fpKit, "Kit file content change invalidates fingerprint")
  }

  private static func checkPrepareAndMarkers() throws {
    let dir = try tempDir()
    defer { try? FileManager.default.removeItem(at: dir) }
    let cache = BuildCache(work: dir)
    let fm = FileManager.default

    let firstHit = try cache.prepare(fingerprint: "fp-1")
    try require(!firstHit, "Empty work directory is a cache miss")
    try require(!cache.isLiftComplete("fp-1"), "Lift is not complete before marker and outputs exist")

    let liftedCpp = dir.appendingPathComponent("generated/part0.cpp")
    let objFile = dir.appendingPathComponent("obj/part0.o")
    try Data("void f() {}".utf8).write(to: liftedCpp)
    try Data("obj".utf8).write(to: objFile)
    cache.markLiftComplete("fp-1")
    try require(cache.isLiftComplete("fp-1"), "Lift marker + generated .cpp counts as complete")
    try require(!cache.isLiftComplete("fp-2"), "Lift marker does not match a different fingerprint")

    let secondHit = try cache.prepare(fingerprint: "fp-1")
    try require(secondHit, "Matching fingerprint preserves cache")
    try require(fm.fileExists(atPath: objFile.path), "Object file preserved on cache hit")

    let mismatchHit = try cache.prepare(fingerprint: "fp-2")
    try require(!mismatchHit, "Different fingerprint is a cache miss")
    try require(!fm.fileExists(atPath: objFile.path), "Stale object file cleared on fingerprint mismatch")
    try require(!cache.isLiftComplete("fp-1"), "Old lift marker cleared on fingerprint mismatch")

    try Data("void f() {}".utf8).write(to: liftedCpp)
    cache.markLiftComplete("fp-2")
    let forcedClean = try cache.prepare(fingerprint: "fp-2", forceClean: true)
    try require(!forcedClean, "forceClean ignores matching fingerprint")
    try require(!fm.fileExists(atPath: liftedCpp.path), "forceClean removes generated outputs")
  }

  private static func checkNeedsOutputAndLink() throws {
    let dir = try tempDir()
    defer { try? FileManager.default.removeItem(at: dir) }
    let cache = BuildCache(work: dir)
    try cache.prepare(fingerprint: "fp-link")

    let src = dir.appendingPathComponent("generated/unit.cpp")
    let obj = dir.appendingPathComponent("obj/unit.o")
    let bin = dir.appendingPathComponent("gtaiv")

    try Data("int x;".utf8).write(to: src)
    try require(BuildCache.needsOutput(output: obj, newerThan: src), "Missing output needs compile")

    try Data().write(to: obj)
    try require(BuildCache.needsOutput(output: obj, newerThan: src), "Zero-byte output needs compile")

    let now = Date()
    try Data("objdata".utf8).write(to: obj)
    try FileManager.default.setAttributes([.modificationDate: now.addingTimeInterval(-10)], ofItemAtPath: src.path)
    try FileManager.default.setAttributes([.modificationDate: now.addingTimeInterval(-5)], ofItemAtPath: obj.path)
    try require(!BuildCache.needsOutput(output: obj, newerThan: src), "Newer non-empty output skips compile")

    try FileManager.default.setAttributes([.modificationDate: now], ofItemAtPath: src.path)
    try require(BuildCache.needsOutput(output: obj, newerThan: src), "Output older than source needs recompile")

    try FileManager.default.setAttributes([.modificationDate: now.addingTimeInterval(5)], ofItemAtPath: obj.path)
    try require(cache.needsLink(fingerprint: "fp-link", objects: [obj]), "Missing binary needs link")

    try Data("macho".utf8).write(to: bin)
    try FileManager.default.setAttributes([.modificationDate: now.addingTimeInterval(10)], ofItemAtPath: bin.path)
    cache.markLinkComplete("fp-link")
    try require(!cache.needsLink(fingerprint: "fp-link", objects: [obj]), "Newer binary with matching marker skips link")
    try require(cache.needsLink(fingerprint: "fp-other", objects: [obj]), "Mismatched link marker forces relink")

    try FileManager.default.setAttributes([.modificationDate: now.addingTimeInterval(20)], ofItemAtPath: obj.path)
    try require(cache.needsLink(fingerprint: "fp-link", objects: [obj]), "Newer object file forces relink")
  }

  private static func checkCachedBytesAndClear() throws {
    let dir = try tempDir()
    defer { try? FileManager.default.removeItem(at: dir) }
    let cache = BuildCache(work: dir)
    try cache.prepare(fingerprint: "fp-bytes")
    try Data(repeating: 1, count: 4096).write(to: dir.appendingPathComponent("obj/a.o"))
    try Data(repeating: 2, count: 2048).write(to: dir.appendingPathComponent("gtaiv"))
    try require(cache.cachedBytes() == 6144, "cachedBytes sums cached build artifacts")

    cache.clearArtifacts()
    try require(cache.cachedBytes() == 0, "clearArtifacts removes cached build artifacts")
  }

  private static func checkRunCancellation() async throws {
    // 1. An already-cancelled task never spawns the child or creates stdoutFile.
    let dir = try tempDir()
    defer { try? FileManager.default.removeItem(at: dir) }
    let outFile = dir.appendingPathComponent("should_not_exist.txt")
    let preCancelled = Task { () -> RunResult in
      try? await Task.sleep(nanoseconds: 50_000_000)
      return await Run.run("/bin/echo", ["hello"], stdoutFile: outFile.path)
    }
    preCancelled.cancel()
    let preResult = await preCancelled.value
    try require(!preResult.ok, "Pre-cancelled Run.run does not report success")
    try require(!FileManager.default.fileExists(atPath: outFile.path),
                "Pre-cancelled Run.run does not create stdoutFile")

    // 2. Cancelling an in-flight subprocess terminates it promptly.
    let started = Date()
    let task = Task { await Run.run("/bin/sleep", ["30"]) }
    try await Task.sleep(nanoseconds: 150_000_000)
    task.cancel()
    let res = await task.value
    let elapsed = Date().timeIntervalSince(started)
    try require(!res.ok, "Cancelled subprocess returns non-zero status")
    try require(elapsed < 5.0, "Cancelled subprocess terminates promptly (took \(elapsed)s)")
  }
}
