# Known issues

- Mac, iPad and (experimental) iPhone and Apple TV for now. Linux and the Steam Deck are planned.
- iPad: busy streets need the game's view and detail distances lowered for a steady 60 fps.
- iPhone: best with a controller or a keyboard (the touch controls are the
  iPad's, small on a phone); which models have enough memory is not known yet.
- Apple TV: high texture quality does not fit its memory (DXT decoded
  on upload). The launcher offers tested resolutions up to 1920×1080.
- MetalFX temporal upscaling costs about 5 ms a frame at 3440×1440 output,
  more than it saves in this game; TAA at native resolution is the default.
- Ray tracing (experimental, the Mac, M3 and newer): about 40 fps in the city at
  3440×1440 on an M3 Pro and less in subway stations; short hitches while new
  parts of the city enter the traced scene; not on the iPad, iPhone or Apple TV.
- A few seconds of stutter right after loading, while the city streams in.
- Multiplayer: the game's LAN play works on the Mac (tested with two players in
  Free Mode, Deathmatch and Race); there is no online matchmaking, and it has
  not been tested on the iPad, iPhone or Apple TV. Paid features are not
  available and not planned.
- Complete Edition saves: loading them has not been tried with a real
  Complete Edition save yet. If one is refused, `~/Library/Logs/gtaiv.log`
  says why. If it says the save's checksum is not its data's, the Complete
  Edition may work its checksum out differently and the save may not be
  damaged: please open an issue with the save attached.
