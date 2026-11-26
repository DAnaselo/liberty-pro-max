      ! Purpose: Select the original installer archives for the playlist.
      Subroutine radio_archives (post_cut, beta, split, base, episodes)
         Implicit none

         Integer, intent(in) :: post_cut  ! Keep post-cut Vladivostok
         Integer, intent(in) :: beta      ! Add restored beta tracks
         Integer, intent(in) :: split     ! Use separate episode playlists
         Integer, intent(out) :: base     ! Index of the base playlist
         Integer, intent(out) :: episodes ! Zero for a shared playlist

         Integer, parameter :: CLASSIC = 1, MIXED = 2
         Integer, parameter :: CLASSIC_BETA = 3, MIXED_BETA = 4
         Integer, parameter :: SHARED = 0, EPISODES_BASE = 1
         Integer, parameter :: EPISODES_BETA = 2

         If (post_cut == 0) Then
            If (beta == 0) Then
               base = CLASSIC
            Else
               base = CLASSIC_BETA
            End if
         Else
            If (beta == 0) Then
               base = MIXED
            Else
               base = MIXED_BETA
            End if
         End if

         episodes = SHARED
         If (split /= 0) Then
            episodes = EPISODES_BASE
            If (beta /= 0) episodes = EPISODES_BETA
         End if
      End subroutine radio_archives
