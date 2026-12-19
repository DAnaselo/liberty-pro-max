// Verify incremental build cache fingerprinting, invalidation, per-unit
// skip rules, cache clearing, and subprocess cancellation in Run.run.

import Foundation

@main
struct BuildCacheCheck {
  static func main() async throws {
    try checkFingerprints()
    try checkPrepareAndMarkers()
    try checkStageSplitInvalidation()
    try checkPerUnitDepInvalidation()
    try checkNeedsOutputAndLink()
    try checkCachedBytesAndClear()
    try await checkRunCancellation()
    print("PASS: build cache fingerprints, stage & per-unit dep invalidation, expected outputs, and subprocess cancellation")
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

  /// §15: Verify stage-split invalidation (changed include, framework-only
  /// update, interrupted lift output, missing unit, missing source for object).
  private static func checkStageSplitInvalidation() throws {
    let dir = try tempDir()
    defer { try? FileManager.default.removeItem(at: dir) }
    let fm = FileManager.default
    let work = dir.appendingPathComponent("work")
    let kit = dir.appendingPathComponent("kit")
    let liftBin = kit.appendingPathComponent("bin/recomp_lift")
    let nativePy = kit.appendingPathComponent("tools/x86n.py")
    let hdr = kit.appendingPathComponent("src/header.h")
    let fw = kit.appendingPathComponent("Frameworks/librecomp_gfx.dylib")
    for p in [liftBin, nativePy, hdr, fw] {
      try fm.createDirectory(at: p.deletingLastPathComponent(), withIntermediateDirectories: true)
    }
    try Data("lift-v1".utf8).write(to: liftBin)
    try Data("x86n-v1".utf8).write(to: nativePy)
    try Data("#define H 1".utf8).write(to: hdr)
    try Data("dylib-v1".utf8).write(to: fw)

    func computeStages() throws -> BuildCache.StageFingerprints {
      try BuildCache.stageFingerprints(exeSHA256: "exe1", clangVersion: "clang17", cpuTarget: "native",
                                       sdkName: "MacOSX15.sdk", liftInputs: [liftBin],
                                       nativeInputs: [nativePy], compileInputs: [hdr], linkInputs: [fw])
    }

    let cache = BuildCache(work: work)
    let s1 = try computeStages()
    let h1 = try cache.prepareStages(s1)
    try require(!h1.lift && !h1.native && !h1.compile && !h1.link, "Fresh stage cache misses all stages")

    let g0 = work.appendingPathComponent("generated/gen_0.cpp")
    let g1 = work.appendingPathComponent("generated/gen_1.cpp")
    let nat = work.appendingPathComponent("generated/native/00401000.inc")
    let obj = work.appendingPathComponent("obj/gen_0.o")
    let bin = work.appendingPathComponent("gtaiv")
    try Data("void a(){}".utf8).write(to: g0)
    try Data("void b(){}".utf8).write(to: nat)
    try Data("obj".utf8).write(to: obj)
    try Data("bin".utf8).write(to: bin)
    cache.markLiftComplete(s1.lift)
    cache.markNativeComplete(s1.native)
    cache.markLinkComplete(s1.link)

    // Interrupted lift / missing expected unit: marker matches but g1 is absent.
    try require(!cache.isLiftComplete(s1.lift, expectedOutputs: [g0, g1]),
                "Lift with a missing expected output must not be treated as complete")
    try Data("void c(){}".utf8).write(to: g1)
    try require(cache.isLiftComplete(s1.lift, expectedOutputs: [g0, g1]),
                "Lift with all expected non-empty outputs is complete")

    // Missing source file for an existing object must force rebuild.
    let missingSrc = work.appendingPathComponent("generated/missing.cpp")
    try require(BuildCache.needsOutput(output: obj, newerThan: missingSrc),
                "Existing object must not be reused when its source is missing")

    // Framework-only update: invalidates ONLY link, keeps lift, native, and objects!
    try Data("dylib-v2".utf8).write(to: fw)
    let s2 = try computeStages()
    let h2 = try cache.prepareStages(s2)
    try require(h2.lift && h2.native && h2.compile && !h2.link,
                "Framework-only update must invalidate only link stage")
    try require(fm.fileExists(atPath: obj.path), "Framework-only update preserves compiled objects")
    try require(!fm.fileExists(atPath: bin.path), "Framework-only update removes stale binary")
    try Data("bin2".utf8).write(to: bin)
    cache.markLinkComplete(s2.link)

    // Changed include/header: invalidates compile + link, preserves lift + native!
    try Data("#define H 2".utf8).write(to: hdr)
    let s3 = try computeStages()
    let h3 = try cache.prepareStages(s3)
    try require(h3.lift && h3.native && !h3.compile && !h3.link,
                "Header edit must invalidate compile & link while keeping lift & native")
    try require(fm.fileExists(atPath: g0.path) && fm.fileExists(atPath: nat.path),
                "Header edit preserves lifted and native generated files")
    try require(!fm.fileExists(atPath: obj.path), "Header edit clears stale object files")
  }

  /// Follow-up §7: Verify per-unit depfile invalidation retains unaffected
  /// objects across runtime implementation edits and targeted header edits,
  /// while conservatively rebuilding when dep records are missing or PCH/args
  /// change.
  private static func checkPerUnitDepInvalidation() throws {
    let dir = try tempDir()
    defer { try? FileManager.default.removeItem(at: dir) }
    let fm = FileManager.default
    let work = dir.appendingPathComponent("work")
    let kit = dir.appendingPathComponent("kit")
    let incDir = kit.appendingPathComponent("include/runtime/gfx")
    let srcDir = kit.appendingPathComponent("src")
    let objDir = work.appendingPathComponent("obj")
    for p in [incDir, srcDir, objDir] {
      try fm.createDirectory(at: p, withIntermediateDirectories: true)
    }

    let metalMm = incDir.appendingPathComponent("metal_device.mm")
    let denoiseH = incDir.appendingPathComponent("rt_denoise.h")
    let sharedH = incDir.appendingPathComponent("shared space.h")
    let launcherSrc = srcDir.appendingPathComponent("launcher_mac.mm")
    let otherSrc = srcDir.appendingPathComponent("other.cpp")
    let liftedSrc = srcDir.appendingPathComponent("gen_0.cpp")
    let launcherObj = objDir.appendingPathComponent("launcher_mac.mm.o")
    let otherObj = objDir.appendingPathComponent("other.cpp.o")
    let liftedObj = objDir.appendingPathComponent("gen_0.cpp.o")

    try Data("// metal v1".utf8).write(to: metalMm)
    try Data("#define DN 1".utf8).write(to: denoiseH)
    try Data("#define SH 1".utf8).write(to: sharedH)
    try Data("void launcher(){}".utf8).write(to: launcherSrc)
    try Data("void other(){}".utf8).write(to: otherSrc)
    try Data("void gen0(){}".utf8).write(to: liftedSrc)
    for o in [launcherObj, otherObj, liftedObj] { try Data("obj".utf8).write(to: o) }

    // Verify depfile parser handles continuations and escaped spaces.
    let depSample = "\(launcherObj.path): \(launcherSrc.path) \\\n  \(denoiseH.path) \(sharedH.path.replacingOccurrences(of: " ", with: "\\ "))\n"
    let parsed = BuildCache.parseDepfile(depSample)
    try require(parsed.count == 3 && parsed.contains(sharedH.path),
                "Depfile parser must handle line continuations and escaped spaces")

    // Verify stripDepFlags removes pre-existing -MD/-MF/-MT flags.
    let stripped = BuildCache.stripDepFlags(["-O2", "-MD", "-MT", "a.o", "-MF", "a.d", "-c", "a.cpp"])
    try require(stripped == ["-O2", "-c", "a.cpp"], "stripDepFlags removes existing dep flags cleanly")

    // Record per-unit depfiles & metadata.
    let argsLauncher = ["-O2", "-c", launcherSrc.path, "-o", launcherObj.path]
    let argsOther = ["-O2", "-c", otherSrc.path, "-o", otherObj.path]
    let argsLifted = ["-O2", "-c", liftedSrc.path, "-o", liftedObj.path]
    try depSample.write(to: BuildCache.depfileURL(for: launcherObj), atomically: true, encoding: .utf8)
    try "\(otherObj.path): \(otherSrc.path)\n".write(to: BuildCache.depfileURL(for: otherObj), atomically: true, encoding: .utf8)
    try "\(liftedObj.path): \(liftedSrc.path)\n".write(to: BuildCache.depfileURL(for: liftedObj), atomically: true, encoding: .utf8)

    try BuildCache.recordUnit(output: launcherObj, source: launcherSrc, args: argsLauncher)
    try BuildCache.recordUnit(output: otherObj, source: otherSrc, args: argsOther)
    try BuildCache.recordUnit(output: liftedObj, source: liftedSrc, args: argsLifted, pchDigest: "pch-v1")

    // Initially all 3 are up to date.
    try require(!BuildCache.needsUnitCompile(output: launcherObj, source: launcherSrc, args: argsLauncher),
                "Freshly recorded launcher object is cached")
    try require(!BuildCache.needsUnitCompile(output: otherObj, source: otherSrc, args: argsOther),
                "Freshly recorded other object is cached")
    try require(!BuildCache.needsUnitCompile(output: liftedObj, source: liftedSrc, args: argsLifted, pchDigest: "pch-v1"),
                "Freshly recorded lifted object is cached")

    // 1. Runtime implementation edit (metal_device.mm): affects ZERO units!
    try Data("// metal v2".utf8).write(to: metalMm)
    try require(!BuildCache.needsUnitCompile(output: launcherObj, source: launcherSrc, args: argsLauncher) &&
                !BuildCache.needsUnitCompile(output: otherObj, source: otherSrc, args: argsOther) &&
                !BuildCache.needsUnitCompile(output: liftedObj, source: liftedSrc, args: argsLifted, pchDigest: "pch-v1"),
                "Editing unreferenced metal_device.mm retains all cached objects")

    // 2. Targeted header edit (rt_denoise.h): invalidates ONLY launcher, retains other & lifted!
    try Data("#define DN 2".utf8).write(to: denoiseH)
    try require(BuildCache.needsUnitCompile(output: launcherObj, source: launcherSrc, args: argsLauncher),
                "Editing rt_denoise.h invalidates launcher_mac.mm.o")
    try require(!BuildCache.needsUnitCompile(output: otherObj, source: otherSrc, args: argsOther),
                "Editing rt_denoise.h retains unaffected other.cpp.o")
    try require(!BuildCache.needsUnitCompile(output: liftedObj, source: liftedSrc, args: argsLifted, pchDigest: "pch-v1"),
                "Editing rt_denoise.h retains unaffected lifted object")

    // 3. PCH digest change: invalidates ONLY PCH consumer (liftedObj), retains otherObj!
    try require(BuildCache.needsUnitCompile(output: liftedObj, source: liftedSrc, args: argsLifted, pchDigest: "pch-v2"),
                "Changed PCH digest invalidates PCH-consuming lifted object")
    try require(!BuildCache.needsUnitCompile(output: otherObj, source: otherSrc, args: argsOther),
                "Changed PCH digest retains non-PCH object")

    // 4. Changed compile args or missing meta record: conservative invalidation!
    try require(BuildCache.needsUnitCompile(output: otherObj, source: otherSrc, args: argsOther + ["-DFOO=1"]),
                "Changed compile args force recompile")
    try fm.removeItem(at: BuildCache.metaURL(for: otherObj))
    try require(BuildCache.needsUnitCompile(output: otherObj, source: otherSrc, args: argsOther),
                "Missing .meta record conservatively forces recompile")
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
