// Purpose: Apply a radio preset, preserving replaced files and recovery data.

import Darwin
import Foundation

struct Installation {
   private struct Backup: Codable {
      let path: String
      let digest: String
   }

   private struct InstalledFile: Codable {
      let path: String
      let digest: String?
      let original: Backup?
      let isRadio: Bool
   }

   private struct Receipt: Codable {
      var options: RadioOptions?
      var files: [String: InstalledFile] = [:]
      var lastOperation: String?
   }

   private struct Change: Codable {
      let path: String
      let previous: String?
      let next: String?
      let backup: String
   }

   private struct Journal: Codable {
      let operation: String
      let changes: [Change]
   }

   struct Status {
      let options: RadioOptions?
      let needsRecovery: Bool
   }

   private let game: URL
   private let state: URL
   private static let receiptName = "receipt.json"
   private static let journalName = "pending.json"

   init(game: URL) {
      self.game = game.resolvingSymlinksInPath()
      self.state = self.game.appendingPathComponent(".radio-restoration")
   }

   /// Reads the installed preset and checks for an interrupted operation.
   func status() throws -> Status {
      try validateStateLocation()
      let receipt = try readReceipt()
      let journal = try readJournal()
      return Status(options: receipt.options, needsRecovery: journal != nil)
   }

   /// Stages the selected options and any requested local FusionFix install.
   func install(
      _ options: RadioOptions, payload: URL, fusionSource: URL?,
      package: ModPackage, progress: (String) -> Void
   ) throws {
      try withLock {
         let current = try readyReceipt()
         let operation = UUID().uuidString
         let work = state.appendingPathComponent(operation)
         try removeWorkWhenFinished(work) {
            var files: [String: PackageFile] = [:]
            if try GameFiles.fusionVersion(at: game) == nil {
               guard let fusionSource else {
                  throw InstallerError("Choose an extracted FusionFix folder.")
               }
               progress("Preparing FusionFix…")
               files = try package.stageFusionFix(
                  from: fusionSource.resolvingSymlinksInPath(),
                  into: work.appendingPathComponent("fusion")
               )
            }
            let radio = try package.stageRadio(
               options: options, payload: payload,
               directory: work.appendingPathComponent("archives"),
               progress: progress
            )
            files.merge(radio) { _, overlay in overlay }
            try commit(
               files: files, options: options, current: current,
               operation: operation, progress: progress
            )
         }
      }
   }

   /// Restores each managed file to the state before the first install.
   func remove(progress: (String) -> Void) throws {
      try withLock {
         let current = try readyReceipt()
         guard current.options != nil else { return }
         let operation = UUID().uuidString
         try removeWorkWhenFinished(state.appendingPathComponent(operation)) {
            try commit(
               files: [:], options: nil, current: current,
               operation: operation, progress: progress
            )
         }
      }
   }

   /// Rolls back an interrupted operation or clears a committed journal.
   func recover() throws {
      try withLock {
         try recoverLocked()
         try cleanWork()
      }
   }

   /// Prepares backups before making any individual game file changes.
   private func commit(
      files: [String: PackageFile], options: RadioOptions?, current: Receipt,
      operation: String, progress: (String) -> Void
   ) throws {
      progress("Checking files and preparing backups…")

      var next = Receipt(options: options, lastOperation: operation)
      var changes: [Change] = []
      var staged: [String: URL] = [:]
      let keys = Set(files.keys).union(current.files.keys).sorted()

      for key in keys {
         let existing = current.files[key]
         let incoming = files[key]
         if let existing, !existing.isRadio, incoming == nil, options != nil {
            next.files[key] = existing
            continue
         }
         guard let path = existing?.path ?? incoming?.relativePath else {
            throw InstallerError(
               "A file in the installation is missing a path.")
         }
         let target = try GameFiles.resolve(path, in: game)
         let previous = try GameFiles.digest(of: target)
         if let existing, existing.digest != previous {
            throw InstallerError(
               "Another tool changed \(path). "
                  + "Restore the installed version before making changes here."
            )
         }

         let backup = operation + "/before/" + UUID().uuidString
         let original =
            existing == nil
            ? previous.map { Backup(path: backup, digest: $0) }
            : existing?.original
         var replacement = incoming?.source

         if incoming == nil, let original {
            let copy = state.appendingPathComponent(
               operation + "/restore/" + UUID().uuidString
            )
            let source = try GameFiles.resolve(original.path, in: state)
            guard try GameFiles.digest(of: source) == original.digest else {
               throw InstallerError("The backup for \(path) is damaged.")
            }
            try GameFiles.copy(source, to: copy)
            replacement = copy
         }

         let installed = try replacement.flatMap {
            try GameFiles.digest(of: $0)
         }
         if replacement != nil, installed == nil {
            throw InstallerError("The staged file for \(path) is missing.")
         }
         if let incoming, installed != nil || original != nil {
            next.files[key] = InstalledFile(
               path: path, digest: installed,
               original: original,
               isRadio: incoming.isRadio
            )
         }

         // A pre-existing identical file still needs a snapshot for removal.
         let needsOriginal =
            original?.path == backup
            && next.files[key] != nil
         if previous != installed || needsOriginal {
            if previous != nil {
               try GameFiles.copy(
                  target, to: state.appendingPathComponent(backup)
               )
            }
         }
         if previous != installed {
            changes.append(
               Change(
                  path: path, previous: previous, next: installed,
                  backup: backup
               ))
            staged[path] = replacement
         }
      }

      let journal = Journal(operation: operation, changes: changes)
      try write(journal, named: Self.journalName)

      do {
         progress(
            options == nil ? "Restoring files…" : "Applying preset…")
         for change in journal.changes {
            let target = try GameFiles.resolve(change.path, in: game)
            if let source = staged[change.path] {
               try GameFiles.replace(target, with: source)
            } else {
               try GameFiles.manager.removeItem(at: target)
            }
         }
         try write(next, named: Self.receiptName)
      } catch {
         do {
            try recoverLocked()
         } catch let recoveryError {
            throw InstallerError(
               "Installation recovery needs attention. "
                  + recoveryError.localizedDescription)
         }
         throw error
      }

      // The receipt establishes commit even if post-commit cleanup fails.
      try? recoverLocked()
   }

   /// Restores all planned changes whose writes actually reached the game.
   private func recoverLocked() throws {
      guard let journal = try readJournal() else { return }
      let receipt = try readReceipt()
      if receipt.lastOperation != journal.operation {
         for change in journal.changes.reversed() {
            let target = try GameFiles.resolve(change.path, in: game)
            let actual = try GameFiles.digest(of: target)
            if actual == change.previous { continue }
            guard actual == change.next else {
               throw InstallerError(
                  "Recovery found an unexpected change at "
                     + change.path + ". Backups are in " + state.path + ".")
            }

            if let previous = change.previous {
               let backup = try GameFiles.resolve(change.backup, in: state)
               guard try GameFiles.digest(of: backup) == previous else {
                  throw InstallerError(
                     "The backup for \(change.path) is damaged.")
               }
               let temporary = state.appendingPathComponent(
                  journal.operation + "/recovery/" + UUID().uuidString
               )
               try GameFiles.copy(backup, to: temporary)
               try GameFiles.replace(target, with: temporary)
            } else {
               try GameFiles.manager.removeItem(at: target)
            }
         }
      }
      let journalURL = state.appendingPathComponent(Self.journalName)
      try GameFiles.manager.removeItem(at: journalURL)
   }

   /// Retains only snapshots referenced by the active installation.
   private func cleanWork() throws {
      guard try readJournal() == nil else { return }
      let receipt = try readReceipt()
      let kept = Set(
         receipt.files.values.compactMap { file in
            file.original?.path.split(separator: "/").first.map(String.init)
         })
      let children = try GameFiles.manager.contentsOfDirectory(
         at: state, includingPropertiesForKeys: nil
      )
      for child in children
      where UUID(uuidString: child.lastPathComponent) != nil {
         if kept.contains(child.lastPathComponent) {
            for part in ["archives", "fusion", "restore", "recovery"] {
               let extra = child.appendingPathComponent(part)
               if try GameFiles.type(of: extra) != nil {
                  try GameFiles.manager.removeItem(at: extra)
               }
            }
         } else {
            try GameFiles.manager.removeItem(at: child)
         }
      }
   }

   /// Discards incomplete staging and keeps any published recovery journal.
   private func removeWorkWhenFinished(
      _ work: URL, operation: () throws -> Void
   ) throws {
      defer { try? cleanWork() }
      try GameFiles.createDirectory(work)
      try operation()
   }

   /// Serializes game edits across running copies of the app.
   private func withLock(_ operation: () throws -> Void) throws {
      _ = try GameFiles.gameVersion(at: game)
      try validateStateLocation()
      try GameFiles.createDirectory(state)
      let url = state.appendingPathComponent("lock")
      let descriptor = open(url.path, O_CREAT | O_RDWR | O_NOFOLLOW, 0o600)
      guard descriptor >= 0 else {
         throw InstallerError("Could not open the game folder for writing.")
      }
      defer { close(descriptor) }
      guard flock(descriptor, LOCK_EX | LOCK_NB) == 0 else {
         throw InstallerError("Another copy of Radio Restoration is working.")
      }
      defer { flock(descriptor, LOCK_UN) }
      try operation()
   }

   /// Rejects symbolic links at the persistent state directory.
   private func validateStateLocation() throws {
      if let type = try GameFiles.type(of: state), type != .typeDirectory {
         throw InstallerError("Unexpected file at \(state.path).")
      }
   }

   /// Loads the current receipt once recovery has finished.
   private func readyReceipt() throws -> Receipt {
      guard try readJournal() == nil else {
         throw InstallerError("Recover the interrupted operation first.")
      }
      return try readReceipt()
   }

   private func readReceipt() throws -> Receipt {
      try read(Receipt.self, named: Self.receiptName) ?? Receipt()
   }

   private func readJournal() throws -> Journal? {
      try read(Journal.self, named: Self.journalName)
   }

   /// Decodes a persistent state file when present.
   private func read<Value: Decodable>(
      _ type: Value.Type, named name: String
   ) throws -> Value? {
      let url = try GameFiles.resolve(name, in: state)
      guard try GameFiles.type(of: url) != nil else { return nil }
      return try JSONDecoder().decode(type, from: Data(contentsOf: url))
   }

   /// Replaces a state file atomically after its contents are encoded.
   private func write<Value: Encodable>(_ value: Value, named name: String)
      throws
   {
      let url = try GameFiles.resolve(name, in: state)
      let contents = try JSONEncoder().encode(value)
      try contents.write(to: url, options: .atomic)
   }
}
