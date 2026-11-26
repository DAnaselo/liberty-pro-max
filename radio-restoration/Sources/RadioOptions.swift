// Purpose: Translate playlist settings into the mod's archive order.

import Foundation

struct RadioOptions: Codable, Equatable, Sendable {
   var postCut: Bool
   var beta: Bool = false
   var split: Bool

   /// Returns sources in extraction order so split episode XML wins.
   var archives: [String] {
      var postCutFlag: Int32 = postCut ? 1 : 0
      var betaFlag: Int32 = beta ? 1 : 0
      var splitFlag: Int32 = split ? 1 : 0
      var playlist: Int32 = 0
      var episodes: Int32 = 0
      radio_archives_(
         &postCutFlag, &betaFlag, &splitFlag, &playlist, &episodes)

      let playlists = [
         "opCLASSIC.dat", "opVANILLA.dat", "opVANILLABETA.dat", "opALL.dat",
      ]
      var sources = ["data1.dat", playlists[Int(playlist) - 1]]
      if episodes != 0 {
         sources.append("opSPLITbase.dat")
         sources.append(
            episodes == 1 ? "opSPLITVANILLA.dat" : "opSPLITBETA.dat")
      }
      return sources
   }

   /// Names the selected playlist for status and confirmation text.
   var title: String {
      var parts = [postCut ? "Pre-cut + post-cut" : "Pre-cut"]
      if beta {
         parts.append("beta tracks")
      }
      parts.append(split ? "separate playlists" : "shared playlists")
      return parts.joined(separator: " · ")
   }
}
