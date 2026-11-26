// Purpose: Display native macOS controls for radio restoration.

import AppKit
import SwiftUI

struct InstallerView: View {
   @ObservedObject var model: InstallerModel

   var body: some View {
      VStack(spacing: 0) {
         ScrollView {
            VStack(alignment: .leading, spacing: 20) {
               title
               Picker("Install for", selection: $model.exportForLiberty) {
                  Text("Liberty Pro Max").tag(true)
                  Text("Complete Edition with FusionFix").tag(false)
               }
               .pickerStyle(.segmented)
               .disabled(model.busy)
               locations
               playlists
            }
            .padding(.horizontal, 26)
            .padding(.vertical, 22)
            .frame(maxWidth: .infinity, alignment: .leading)
         }
         Divider()
         footer
      }
      .frame(minWidth: 580, idealWidth: 660, minHeight: 513, idealHeight: 574)
      .confirmationDialog(
         "Install Radio Restoration?", isPresented: $model.confirming,
         titleVisibility: .visible
      ) {
         Button("Install") { model.install() }
      } message: {
         Text(installMessage)
      }
      .confirmationDialog(
         "Remove Radio Restoration?", isPresented: $model.confirmingRemoval,
         titleVisibility: .visible
      ) {
         Button("Remove", role: .destructive) { model.remove() }
      } message: {
         Text(
            "This restores any previous files backed up by the app "
               + "and removes files it added, including FusionFix if added."
         )
      }
      .alert("Radio Restoration", isPresented: errorPresented) {
         Button("OK", role: .cancel) { model.error = nil }
      } message: {
         Text(model.error ?? "")
      }
   }

   /// Identifies the mod and release above the install controls.
   private var title: some View {
      HStack(spacing: 15) {
         Image(systemName: "radio")
            .font(.system(size: 25, weight: .semibold))
            .foregroundStyle(Color.accentColor)
            .frame(width: 54, height: 54)
            .background(
               Color.accentColor.opacity(0.12),
               in: RoundedRectangle(cornerRadius: 13)
            )
            .accessibilityHidden(true)

         VStack(alignment: .leading, spacing: 3) {
            Text("Radio Restoration")
               .font(.system(size: 25, weight: .semibold))
               .accessibilityAddTraits(.isHeader)
            Text("Grand Theft Auto IV radio mod")
               .foregroundStyle(.secondary)
         }
      }
   }

   /// Shows the target and the files the installer uses.
   private var locations: some View {
      GroupBox {
         VStack(spacing: 0) {
            if !model.exportForLiberty {
               gameLocation
               Divider()
            }
            location(
               "Radio archive", symbol: "archivebox", url: model.payload,
               empty: "Choose data1.dat from \(ModPackage.release)",
               status: nil, action: model.choosePayload
            )
            if !model.exportForLiberty {
               Divider()
               fusionLocation
            }
         }
      }
      .disabled(model.busy)
   }

   private var gameLocation: some View {
      location(
         "Game folder", symbol: "folder", url: model.game,
         empty: "Choose the folder containing GTAIV.exe",
         status: model.gameVersion.map { "Complete Edition \($0)" }
            ?? model.gameIssue,
         action: model.chooseGame
      )
   }

   @ViewBuilder private var fusionLocation: some View {
      if let version = model.fusionVersion {
         location(
            "FusionFix", symbol: "puzzlepiece", url: nil,
            empty: "Version \(version) detected in game folder",
            status: nil, action: nil
         )
      } else {
         location(
            "FusionFix", symbol: "puzzlepiece", url: model.fusionSource,
            empty: "Choose an extracted FusionFix folder",
            status: model.localFusionVersion.map {
               "Version \($0) will be installed with the radio mod"
            },
            action: model.chooseFusionFix
         )
      }
   }

   /// Displays one file or folder and keeps its full path available as help.
   private func location(
      _ label: String, symbol: String, url: URL?, empty: String,
      status: String?, action: (() -> Void)?
   ) -> some View {
      HStack(alignment: .center, spacing: 11) {
         Image(systemName: symbol)
            .foregroundStyle(.secondary)
            .frame(width: 21)
            .accessibilityHidden(true)

         VStack(alignment: .leading, spacing: 3) {
            Text(label).fontWeight(.semibold)
            Text(url?.path(percentEncoded: false) ?? empty)
               .font(.subheadline)
               .foregroundStyle(.secondary)
               .lineLimit(1)
               .truncationMode(.middle)
               .help(url?.path ?? empty)
            if let status {
               Text(status)
                  .font(.caption)
                  .foregroundStyle(.secondary)
            }
         }
         Spacer(minLength: 10)
         if let action {
            Button("Choose…", action: action)
               .accessibilityLabel("Choose \(label)")
         }
      }
      .padding(.vertical, 9)
      .padding(.horizontal, 8)
   }

   /// Presents an optional base selection and the additional radio options.
   private var playlists: some View {
      GroupBox("Playlist options") {
         VStack(alignment: .leading, spacing: 13) {
            Picker("Base playlist", selection: $model.keepPostCutSongs) {
               Text("Choose a playlist…").tag(nil as Bool?)
               Text("Pre-cut").tag(false as Bool?)
               Text("Pre-cut + post-cut Vladivostok").tag(true as Bool?)
            }
            .pickerStyle(.menu)

            option(
               "Include restored beta songs",
               detail: "Add four tracks with their DJ introductions.",
               isOn: $model.includeBetaSongs
            )
            VStack(alignment: .leading, spacing: 4) {
               Picker("Playlist mode", selection: $model.splitRadio) {
                  Text("Choose a mode…").tag(nil as Bool?)
                  Text("Separate GTA IV and Episodes").tag(true as Bool?)
                  Text("Share GTA IV and Episodes playlists").tag(
                     false as Bool?)
               }
               .pickerStyle(.menu)
               Text(
                  "Separate mode keeps Episodes songs out of stations "
                     + "shared with GTA IV."
               )
               .font(.subheadline)
               .foregroundStyle(.secondary)
            }
         }
         .padding(.horizontal, 8)
         .padding(.vertical, 8)
         .frame(maxWidth: .infinity, alignment: .leading)
      }
      .disabled(model.busy || (!model.exportForLiberty && model.needsRecovery))
   }

   /// Labels each setting with its specific in-game effect.
   private func option(
      _ label: String, detail: String, isOn: Binding<Bool>
   ) -> some View {
      Toggle(isOn: isOn) {
         VStack(alignment: .leading, spacing: 2) {
            Text(label).fontWeight(.medium)
            Text(detail).font(.subheadline).foregroundStyle(.secondary)
         }
      }
      .toggleStyle(.checkbox)
   }

   /// Displays installation state next to the available actions.
   private var footer: some View {
      HStack(spacing: 12) {
         if model.busy {
            ProgressView().controlSize(.small)
         } else if !model.exportForLiberty && model.needsRecovery {
            Image(systemName: "exclamationmark.triangle").foregroundStyle(
               .orange)
         } else if !model.exportForLiberty && model.installed != nil {
            Image(systemName: "checkmark.circle").foregroundStyle(.green)
         }
         Text(footerStatus)
            .font(.subheadline)
            .foregroundStyle(.secondary)
            .lineLimit(2)
         Spacer()
         if model.exportForLiberty {
            Button("Export Mod…") { model.exportMod() }
               .buttonStyle(.borderedProminent)
               .keyboardShortcut(.defaultAction)
               .disabled(!model.canExport)
         } else if model.needsRecovery {
            Button("Recover") { model.recover() }
               .buttonStyle(.borderedProminent)
               .disabled(model.busy)
         } else {
            if model.installed != nil {
               Button("Remove…") { model.confirmingRemoval = true }
                  .disabled(model.busy)
            }
            Button(model.installed == nil ? "Install…" : "Apply Preset…") {
               model.confirming = true
            }
            .buttonStyle(.borderedProminent)
            .keyboardShortcut(.defaultAction)
            .disabled(!model.ready)
         }
      }
      .padding(.horizontal, 26)
      .padding(.vertical, 13)
   }

   private var footerStatus: String {
      if let status = model.status { return status }
      if model.exportForLiberty {
         if model.payload == nil { return "Choose the radio archive." }
         if model.selectedOptions == nil { return "Choose the playlist." }
         return "Export to the Liberty Pro Max Mods folder."
      }
      if model.needsRecovery { return "An installation was interrupted." }
      if let installed = model.installed {
         return "Installed · " + installed.title
      }
      if model.gameVersion == nil { return "Choose a GTA IV game folder." }
      if model.payload == nil { return "Choose the radio archive." }
      if model.fusionVersion == nil && model.localFusionVersion == nil {
         return "Choose an extracted FusionFix folder."
      }
      if model.keepPostCutSongs == nil { return "Choose a base playlist." }
      if model.splitRadio == nil { return "Choose a playlist mode." }
      return "Close GTA IV before installing."
   }

   private var installMessage: String {
      guard let options = model.selectedOptions, let game = model.game else {
         return ""
      }
      let extra =
         model.fusionVersion == nil ? " FusionFix will also be added." : ""
      return options.title + " will be applied to " + game.path
         + ". Replaced files will be backed up." + extra
   }

   private var errorPresented: Binding<Bool> {
      Binding(
         get: { model.error != nil },
         set: { if !$0 { model.error = nil } }
      )
   }
}
