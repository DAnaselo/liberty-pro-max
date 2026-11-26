// Exercise both inputs without publishing an app or editing a game install.

import Foundation

@main
struct GameInputCheck {
  static func main() async throws {
    guard CommandLine.arguments.count == 2 else {
      throw Failure("Pass Rockstar's GTA IV Patch 8 installer.")
    }
    let patch = URL(fileURLWithPath: CommandLine.arguments[1])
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
    let completeEdition = Data([0x4D, 0x5A, 0xBD, 4, 0xEF, 0xFE, 0, 0, 1, 0,
                                2, 0, 1, 0, 59, 0, 0, 0])
    try completeEdition.write(to: executable)
    let input = try GameInput.inspect(root)
    try require(input.needsPatch, "Complete Edition requires Patch 8")
    try await rejectPatch(nil, input: input, staging: staged,
                          message: "Choose Rockstar's Patch 8 installer.")
    try await rejectPatch(executable, input: input, staging: staged,
                          message: "Choose the GTA IV Patch 8 installer")
    let extracted = try await input.executable(patch: patch, staging: staged)
    try require(extracted == staged.appendingPathComponent("GTAIV.exe"),
                "The build uses a staged copy")
    try require(Data(contentsOf: executable) == completeEdition,
                "The Complete Edition executable stays intact")

    try fm.removeItem(at: executable)
    try fm.copyItem(at: extracted, to: executable)
    let stock = try GameInput.inspect(executable)
    try require(!stock.needsPatch, "Stock 1.0.8.0 needs no installer")
    let original = try await stock.executable(patch: nil, staging: staged)
    try require(original.path == executable.path, "The stock path is used")
    try await rejectChangedInstaller(patch, input: input, root: root)
    print("PASS: Complete Edition, verified Patch 8, and stock 1.0.8.0")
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
