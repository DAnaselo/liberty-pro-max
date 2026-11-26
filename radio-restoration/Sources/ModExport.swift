// Purpose: Export radio files as a complete Liberty Pro Max mod directory.

import Darwin
import Foundation

enum ModExport {
   static let name = "Radio Restoration"

   /// Publishes the mod only after every archive and file has been checked.
   static func export(
      _ options: RadioOptions, payload: URL, parent: URL,
      package: ModPackage, progress: (String) -> Void
   ) throws {
      let manager = GameFiles.manager
      let target = parent.appendingPathComponent(name, isDirectory: true)
      guard try GameFiles.type(of: target) == nil else {
         throw InstallerError(
            "Move the existing Radio Restoration folder first.")
      }
      let work = parent.appendingPathComponent(".radio-" + UUID().uuidString)
      try manager.createDirectory(
         at: work, withIntermediateDirectories: false,
         attributes: [.posixPermissions: 0o700]
      )
      defer { try? manager.removeItem(at: work) }
      let files = try package.stageRadio(
         options: options, payload: payload,
         directory: work.appendingPathComponent("archives"), progress: progress
      )
      let output = work.appendingPathComponent("mod", isDirectory: true)
      progress("Preparing the Liberty Pro Max mod…")
      for file in files.values {
         guard let source = file.source else { continue }
         try GameFiles.replace(
            output.appendingPathComponent(file.relativePath), with: source
         )
      }
      guard renamex_np(output.path, target.path, UInt32(RENAME_EXCL)) == 0
      else {
         let reason = String(cString: strerror(errno))
         throw InstallerError("Could not create \(name). \(reason)")
      }
   }
}
