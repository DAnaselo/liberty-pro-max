// Purpose: Launch the native installer and protect in-progress operations.

import AppKit
import SwiftUI

@MainActor
final class InstallerAppDelegate: NSObject, NSApplicationDelegate {
   weak var model: InstallerModel?

   /// Keeps the app running until its current file operation finishes.
   func applicationShouldTerminate(
      _ sender: NSApplication
   ) -> NSApplication.TerminateReply {
      model?.busy == true ? .terminateCancel : .terminateNow
   }
}

@main
struct RadioRestorationApp: App {
   @NSApplicationDelegateAdaptor(InstallerAppDelegate.self) private
      var delegate
   @StateObject private var model = InstallerModel()

   var body: some Scene {
      Window("Radio Restoration", id: "installer") {
         InstallerView(model: model)
            .onAppear { delegate.model = model }
      }
      .defaultSize(width: 660, height: 574)
   }
}
