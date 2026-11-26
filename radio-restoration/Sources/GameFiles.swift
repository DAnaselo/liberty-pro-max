// Purpose: Read and write regular files within a GTA IV installation.

import CryptoKit
import Darwin
import Foundation

struct InstallerError: LocalizedError {
   let message: String

   var errorDescription: String? { message }

   init(_ message: String) {
      self.message = message
   }
}

struct GameFiles {
   static var manager: FileManager { FileManager.default }
   static let fusionPlugin = "plugins/GTAIV.EFLC.FusionFix.asi"
   static let fusionLoader = "dinput8.dll"
   static let overlay = "update"

   /// Verifies the Complete Edition folder and reads its file version.
   static func gameVersion(at root: URL) throws -> String {
      let executable = try resolve("GTAIV.exe", in: root)
      let version = try windowsVersion(of: executable)
      guard version[0] == 1, version[1] == 2 else {
         throw InstallerError("Select a GTA IV Complete Edition folder.")
      }
      for episode in ["TLAD", "TBoGT"] {
         let folder = try resolve(episode, in: root, directory: true)
         guard try type(of: folder) == .typeDirectory else {
            throw InstallerError("The game folder is missing \(episode).")
         }
      }

      return version.map(String.init).joined(separator: ".")
   }

   /// Checks for the FusionFix plugin, loader and update files.
   static func fusionVersion(at root: URL) throws -> String? {
      let plugin = try resolve(fusionPlugin, in: root)
      let loader = try resolve(fusionLoader, in: root)
      let marker = try resolve("update/update.txt", in: root)
      guard try type(of: plugin) == .typeRegular,
         try type(of: loader) == .typeRegular,
         try type(of: marker) == .typeRegular
      else {
         return nil
      }

      let version = try windowsVersion(of: plugin)
      return version.prefix(3).map(String.init).joined(separator: ".")
   }

   /// Resolves existing spelling while rejecting links and ambiguous casing.
   static func resolve(
      _ path: String, in root: URL, directory: Bool = false
   ) throws -> URL {
      let components = path.split(
         separator: "/", omittingEmptySubsequences: false)
      guard
         components.allSatisfy({
            !$0.isEmpty && $0 != "." && $0 != ".." && !$0.contains("\\")
         })
      else {
         throw InstallerError("Invalid relative path \(path).")
      }

      var current = root
      for (index, component) in components.enumerated() {
         let isDirectory = directory || index < components.count - 1
         let name = String(component)
         if try type(of: current) == .typeDirectory {
            let children = try manager.contentsOfDirectory(
               atPath: current.path)
            let matching = children.filter {
               $0.caseInsensitiveCompare(name) == .orderedSame
            }
            guard matching.count <= 1 else {
               throw InstallerError("Conflicting file names for \(path).")
            }
            current = current.appendingPathComponent(matching.first ?? name)
         } else {
            current = current.appendingPathComponent(name)
         }
         let expected: FileAttributeType =
            isDirectory
            ? .typeDirectory : .typeRegular
         if let actual = try type(of: current), actual != expected {
            throw InstallerError("Unexpected file type at \(current.path).")
         }
      }
      return current
   }

   /// Gets the entry type without following a symbolic link.
   static func type(of url: URL) throws -> FileAttributeType? {
      do {
         let attributes = try manager.attributesOfItem(atPath: url.path)
         return attributes[.type] as? FileAttributeType
      } catch let error as NSError
         where error.domain == NSCocoaErrorDomain
         && (error.code == NSFileNoSuchFileError
            || error.code == NSFileReadNoSuchFileError)
      {
         return nil
      }
   }

   /// Hashes a file in bounded chunks. A missing file has no digest.
   static func digest(of url: URL) throws -> String? {
      guard let entryType = try type(of: url) else {
         return nil
      }
      guard entryType == .typeRegular else {
         throw InstallerError("Expected a regular file at \(url.path).")
      }
      let file = try FileHandle(forReadingFrom: url)
      defer { try? file.close() }

      let chunkSize = 4 * 1024 * 1024
      var hasher = SHA256()
      while let bytes = try file.read(upToCount: chunkSize), !bytes.isEmpty {
         hasher.update(data: bytes)
      }
      return hasher.finalize().map { String(format: "%02x", $0) }.joined()
   }

   /// Copies a regular file to a new path, creating its parent if needed.
   static func copy(_ source: URL, to target: URL) throws {
      try createDirectory(target.deletingLastPathComponent())
      try manager.copyItem(at: source, to: target)
   }

   /// Creates a directory and any missing parents.
   static func createDirectory(_ url: URL) throws {
      try manager.createDirectory(at: url, withIntermediateDirectories: true)
   }

   /// Moves a staged file to its final location on the same filesystem.
   static func replace(_ target: URL, with staged: URL) throws {
      try createDirectory(target.deletingLastPathComponent())
      let result = staged.path.withCString { source in
         target.path.withCString { destination in
            rename(source, destination)
         }
      }
      guard result == 0 else {
         let reason = String(cString: strerror(errno))
         throw InstallerError("Could not write \(target.path). \(reason)")
      }
   }

   /// Confirms a PE file and reads the fixed version information signature.
   private static func windowsVersion(of url: URL) throws -> [UInt32] {
      guard try type(of: url) == .typeRegular else {
         throw InstallerError("Could not find \(url.lastPathComponent).")
      }
      let bytes = try Data(contentsOf: url, options: .mappedIfSafe)
      let peIdentifier = Data([0x4D, 0x5A])
      let versionSignature = Data([0xBD, 0x04, 0xEF, 0xFE, 0, 0, 1, 0])
      guard bytes.starts(with: peIdentifier),
         let match = bytes.range(of: versionSignature),
         match.upperBound + 8 <= bytes.count
      else {
         throw InstallerError(
            "Could not read the version of "
               + url.lastPathComponent + ".")
      }

      let version = bytes[match.upperBound..<(match.upperBound + 8)]
      let words = Array(version)
      return [0, 4].flatMap { offset in
         let major = UInt32(words[offset + 2]) | UInt32(words[offset + 3]) << 8
         let minor = UInt32(words[offset]) | UInt32(words[offset + 1]) << 8
         return [major, minor]
      }
   }
}
