// Purpose: Verify and stage the original radio archives and local FusionFix.

import Foundation

struct PackageFile {
   let relativePath: String
   let source: URL?
   let isRadio: Bool
}

struct ModPackage: Sendable {
   private struct Archive: Decodable {
      struct Member: Decodable {
         let path: String
         let size: Int
      }
      let sha256: String
      let size: Int
      let files: [Member]
   }

   static let release = "23 May 2025"
   private let resources: URL

   init(resources: URL) {
      self.resources = resources
   }

   /// Validates the supplied archive size for the folder picker.
   func hasPayload(at path: URL) -> Bool {
      let actual = try? path.resourceValues(forKeys: [.fileSizeKey]).fileSize
      let expected = try? catalog()["data1.dat"]?.size
      return actual != nil && actual == expected
   }

   /// Extracts approved files and overlays episode overrides in script order.
   func stageRadio(
      options: RadioOptions, payload: URL, directory: URL,
      progress: (String) -> Void
   ) throws -> [String: PackageFile] {
      let catalog = try catalog()
      var result: [String: PackageFile] = [:]

      for name in options.archives {
         guard let archive = catalog[name] else {
            throw InstallerError("The app is missing a preset for \(name).")
         }
         let zip = directory.appendingPathComponent(name)
         let contents = directory.appendingPathComponent(name + "-files")
         let source =
            name == "data1.dat"
            ? payload
            : payload.deletingLastPathComponent().appendingPathComponent(name)

         progress(
            name == "data1.dat"
               ? "Verifying the original radio archive…"
               : "Checking playlists…")
         guard
            let values = try? source.resourceValues(forKeys: [.fileSizeKey]),
            values.fileSize == archive.size
         else {
            throw invalidArchive(name)
         }
         try GameFiles.copy(source.resolvingSymlinksInPath(), to: zip)
         guard try GameFiles.digest(of: zip) == archive.sha256 else {
            throw invalidArchive(name)
         }

         if name == "data1.dat" {
            progress("Extracting the radio and episode audio…")
         }
         try extract(zip, to: contents)
         try GameFiles.manager.removeItem(at: zip)

         for member in archive.files {
            let extracted = try GameFiles.resolve(member.path, in: contents)
            let values = try extracted.resourceValues(forKeys: [.fileSizeKey])
            guard values.fileSize == member.size else {
               throw invalidArchive(name)
            }
            let path = normalizedPath(member.path)
            result[path.lowercased()] = PackageFile(
               relativePath: path, source: extracted, isRadio: true
            )
         }
      }
      if !options.split {
         for archive in ["opSPLITbase.dat", "opSPLITVANILLA.dat"] {
            for member in catalog[archive]?.files ?? [] {
               let path = normalizedPath(member.path)
               let key = path.lowercased()
               if result[key] == nil {
                  result[key] = PackageFile(
                     relativePath: path, source: nil, isRadio: true
                  )
               }
            }
         }
      }
      return result
   }

   /// Copies the local FusionFix distribution, limiting its top-level paths.
   func stageFusionFix(
      from source: URL, into directory: URL
   ) throws -> [String: PackageFile] {
      guard try GameFiles.fusionVersion(at: source) != nil else {
         throw InstallerError("Choose an extracted GTA IV FusionFix folder.")
      }

      let roots = [
         "dinput8.dll", "d3d9.dll", "vulkan.dll", "plugins", "update",
      ]
      var result: [String: PackageFile] = [:]
      for path in roots {
         let folder = path == "plugins" || path == "update"
         let item = try GameFiles.resolve(path, in: source, directory: folder)
         if try GameFiles.type(of: item) != nil {
            try stageFusionItem(
               item, path: path, directory: directory, into: &result
            )
         }
      }
      return result
   }

   /// Stages a dependency file or visits each regular file in its folder.
   private func stageFusionItem(
      _ item: URL, path: String, directory: URL,
      into result: inout [String: PackageFile]
   ) throws {
      switch try GameFiles.type(of: item) {
      case .typeDirectory:
         let children = try GameFiles.manager.contentsOfDirectory(
            at: item, includingPropertiesForKeys: nil,
            options: [.skipsHiddenFiles]
         )
         for child in children {
            try stageFusionItem(
               child, path: path + "/" + child.lastPathComponent,
               directory: directory, into: &result
            )
         }
      case .typeRegular:
         let key = path.lowercased()
         guard result[key] == nil else {
            throw InstallerError(
               "FusionFix contains conflicting names at "
                  + path + ".")
         }
         let staged = directory.appendingPathComponent(path)
         try GameFiles.copy(item, to: staged)
         result[key] = PackageFile(
            relativePath: path, source: staged, isRadio: false
         )
      default:
         throw InstallerError("Unexpected FusionFix file at \(item.path).")
      }
   }

   /// Reads the manifest built from the release verified with REA.
   private func catalog() throws -> [String: Archive] {
      let url = resources.appendingPathComponent("Catalog.json")
      return try JSONDecoder().decode(
         [String: Archive].self, from: Data(contentsOf: url)
      )
   }

   /// Keeps one spelling for each episode on case-sensitive disks.
   private func normalizedPath(_ path: String) -> String {
      var components = path.split(separator: "/").map(String.init)
      if components.count >= 2 {
         switch components[1].lowercased() {
         case "tbogt": components[1] = "TBoGT"
         case "tlad": components[1] = "TLAD"
         default: break
         }
      }
      return components.joined(separator: "/")
   }

   /// Uses the ZIP decoder shipped with macOS.
   private func extract(_ source: URL, to destination: URL) throws {
      try GameFiles.createDirectory(destination)
      let process = Process()
      process.executableURL = URL(fileURLWithPath: "/usr/bin/unzip")
      process.arguments = ["-qq", "-n", source.path, "-d", destination.path]
      process.environment = ["PATH": "/usr/bin:/bin", "LC_ALL": "C"]
      process.standardInput = FileHandle.nullDevice
      process.standardOutput = FileHandle.nullDevice
      process.standardError = FileHandle.nullDevice
      try process.run()
      process.waitUntilExit()

      guard process.terminationReason == .exit,
         process.terminationStatus == 0
      else {
         throw InstallerError(
            "Could not extract \(source.lastPathComponent). "
               + "Check available disk space and the game folder permissions.")
      }
   }

   /// Identifies the archive that failed the release integrity check.
   private func invalidArchive(_ name: String) -> InstallerError {
      InstallerError(
         "\(name) is missing or differs from the \(Self.release) release. "
            + "Keep the extracted DAT files together."
      )
   }
}
