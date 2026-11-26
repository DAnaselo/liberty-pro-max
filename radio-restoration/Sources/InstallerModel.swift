// Purpose: Present game selection, install progress, and recovery state.

import AppKit
import Combine
import Foundation

@MainActor
final class InstallerModel: ObservableObject {
   @Published var exportForLiberty = true
   @Published var keepPostCutSongs: Bool?
   @Published var includeBetaSongs = false
   @Published var splitRadio: Bool?
   @Published var confirming = false
   @Published var confirmingRemoval = false
   @Published private(set) var game: URL?
   @Published private(set) var payload: URL?
   @Published private(set) var fusionSource: URL?
   @Published private(set) var gameVersion: String?
   @Published private(set) var fusionVersion: String?
   @Published private(set) var localFusionVersion: String?
   @Published private(set) var installed: RadioOptions?
   @Published private(set) var needsRecovery = false
   @Published private(set) var busy = false
   @Published private(set) var status: String?
   @Published private(set) var gameIssue: String?
   @Published var error: String?

   private let package: ModPackage

   /// Builds a preset after the user chooses a base playlist and radio mode.
   var selectedOptions: RadioOptions? {
      guard let keepPostCutSongs, let splitRadio else { return nil }
      return RadioOptions(
         postCut: keepPostCutSongs, beta: includeBetaSongs, split: splitRadio
      )
   }

   var ready: Bool {
      gameVersion != nil && payload != nil
         && (fusionVersion != nil || localFusionVersion != nil)
         && selectedOptions != nil
         && !busy && !needsRecovery
   }

   var canExport: Bool {
      payload != nil && selectedOptions != nil && !busy
   }

   init(bundle: Bundle = .main) {
      let resources = bundle.resourceURL ?? bundle.bundleURL
      package = ModPackage(resources: resources)
   }

   /// Opens Finder's native folder chooser and verifies the game selection.
   func chooseGame() {
      guard
         let directory = choose(
            title: "Choose GTA IV Complete Edition", folder: true
         )
      else { return }
      game = directory
      status = nil
      refresh()
   }

   /// Opens the native file picker for the release's data1.dat file.
   func choosePayload() {
      guard
         let url = choose(title: "Choose data1.dat", folder: false)
      else { return }
      guard package.hasPayload(at: url) else {
         error =
            "Choose data1.dat from the Radio Restoration release dated "
            + ModPackage.release + "."
         return
      }
      payload = url
   }

   /// Accepts a local FusionFix distribution for an unmodded game folder.
   func chooseFusionFix() {
      guard
         let url = choose(
            title: "Choose Extracted FusionFix", folder: true
         )
      else { return }
      do {
         guard try GameFiles.fusionVersion(at: url) != nil else {
            throw InstallerError(
               "Choose the folder that contains "
                  + "dinput8.dll, plugins and update.")
         }
         fusionSource = url
         refresh()
      } catch {
         self.error = error.localizedDescription
      }
   }

   /// Starts the selected install on a worker queue.
   func install() {
      guard ready, let game, let payload, let selected = selectedOptions else {
         return
      }
      let source = fusionSource
      let package = package
      run(
         initial: "Preparing installation…",
         success: "Radio restoration installed."
      ) {
         progress in
         try Installation(game: game).install(
            selected, payload: payload, fusionSource: source,
            package: package, progress: progress
         )
      }
   }

   /// Exports to the parent directory chosen in Finder.
   func exportMod() {
      guard canExport, let payload, let selectedOptions else { return }
      let mods = GameFiles.manager.homeDirectoryForCurrentUser
         .appendingPathComponent(
            "Library/Application Support/gtaiv/drive_c/mods")
      guard
         let parent = choose(
            title: "Choose the Liberty Pro Max Mods Folder", folder: true,
            initial: mods
         )
      else { return }
      let package = package
      run(
         initial: "Preparing export…",
         success: "Radio Restoration exported to \(parent.lastPathComponent)."
      ) { progress in
         try ModExport.export(
            selectedOptions, payload: payload, parent: parent,
            package: package, progress: progress
         )
      }
   }

   /// Undoes the app's installation on a worker queue.
   func remove() {
      guard let game, installed != nil, !needsRecovery else { return }
      run(initial: "Preparing…", success: "Previous files restored.") {
         progress in
         try Installation(game: game).remove(progress: progress)
      }
   }

   /// Recovers a previously interrupted transaction on a worker queue.
   func recover() {
      guard let game, needsRecovery else { return }
      run(
         initial: "Recovering files…", success: "Recovery complete."
      ) {
         _ in
         try Installation(game: game).recover()
      }
   }

   /// Reloads folder status and schedules the result on the main UI thread.
   private func run(
      initial: String, success: String,
      operation:
         @escaping @Sendable (@escaping (String) -> Void) throws -> Void
   ) {
      guard !busy else { return }
      busy = true
      status = initial
      DispatchQueue.global(qos: .userInitiated).async {
         let result = Result {
            try operation { message in
               DispatchQueue.main.async { self.status = message }
            }
         }
         DispatchQueue.main.async {
            self.busy = false
            self.refresh()
            switch result {
            case .success:
               self.status = success
            case .failure(let error):
               self.status = nil
               self.error = error.localizedDescription
            }
         }
      }
   }

   /// Refreshes the game version, dependency, and installation receipt.
   private func refresh() {
      gameVersion = nil
      gameIssue = nil
      fusionVersion = nil
      installed = nil
      needsRecovery = false

      localFusionVersion = fusionSource.flatMap {
         try? GameFiles.fusionVersion(at: $0)
      }
      guard let game else { return }
      do {
         gameVersion = try GameFiles.gameVersion(at: game)
         fusionVersion = try GameFiles.fusionVersion(at: game)
         let result = try Installation(game: game).status()
         installed = result.options
         needsRecovery = result.needsRecovery
      } catch {
         gameVersion = nil
         gameIssue = error.localizedDescription
      }
   }

   /// Runs a standard file or directory panel.
   private func choose(
      title: String, folder: Bool, initial: URL? = nil
   ) -> URL? {
      let panel = NSOpenPanel()
      panel.title = title
      panel.prompt = "Choose"
      panel.canChooseDirectories = folder
      panel.canChooseFiles = !folder
      panel.allowsMultipleSelection = false
      if let initial, GameFiles.manager.fileExists(atPath: initial.path) {
         panel.directoryURL = initial
      }
      return panel.runModal() == .OK ? panel.url : nil
   }
}
