# Using it

## Compiling shaders on iPhone and iPad

On iPhone and iPad, Compile Shaders is the last Game option. It prepares missing recorded pipelines with a full-screen progress dialog and Cancel, and locks the launcher until compilation and archive writes finish. Progress separates shader-function work from a fixed pipeline total, completed work survives cancellation, and a ready cache disables the row. An empty cache asks you to play first. Metal HUD support is enabled only when Performance overlay is on. Enabling it after cache inspection may require relaunching the app.

## Saves on every device

With iCloud Drive on, the iPad and the iPhone keep a copy of every save in
their iCloud folder (**Liberty Pro Max** in iCloud Drive) and the Mac uses the
same folder: each device takes the newer saves when the game starts and sends
its own while it runs and when it quits. Per save the newer one wins; the
one it replaces, on either side, is kept in that folder's `Backups`.
`install-ios.sh` turns on iCloud for the app (its signing profile then
needs your Apple ID signed in to Xcode). The Apple TV has no iCloud Drive:
the Mac copies its saves to and from it at start and quit, over the cable
or the network, when Xcode is installed. The launcher's "Saves synced"
option turns both off.

## Saves from elsewhere

A save from another PC, or one downloaded (a completed story, say), goes into
the folder the game reads its saves from. On the Mac the launcher's **Open
Saves Folder** opens it:

`~/Library/Application Support/gtaiv/drive_c/Documents and Settings/Player/Local Settings/Application Data/Rockstar Games/GTA IV/savegames/user_ee000000deadc0de`

The game lists 15 slots there, files named `SGTA400` to `SGTA414` (no
extension; `SGTA400` is the menu's first slot).

A save loads when it is laid out as this version of the game (1.0.8.0) lays
its own out, whether it was made with Games for Windows Live or without it.
Which other versions of the game write that layout was not checked. A save
made with Live carries a checksum only Live can read; the port checks the
save's own sum of its data instead ("Saves made with Games for Windows Live
can be loaded (checked by their own sum)", on by default).

Saves of the Complete Edition (1.2.0.x) do not load: some of their blocks
are larger and this version of the game cannot read them. Where a download
offers saves for several versions, take the one for 1.0.8.0.

A save that does not load gives the game's message ("Load failed. Please
check your hard drive and try again.") and, in `~/Library/Logs/gtaiv.log`,
lines starting `warning: gtaiv: save:` with the game's error code, the file
and the reason: another version's save, or a damaged one.

## The episodes

The episodes are off until you turn them on: "The episodes" on the launcher's
**Extras** tab (in its Extras section on the iPad and iPhone). The Apple TV
has them on by default and offers the same switch in Extras. Then, if your game folder has the `TLAD`
and `TBoGT` folders, The Lost and Damned and The Ballad of Gay Tony work: the
game opens with its own screen to choose what to play. Their saves sit with
IV's, in the same slots. With the episodes off their saves are kept, and
"Continue from the last save" goes on from your newest IV save instead, or
starts a new IV game if you have none; turn the episodes on to continue an
episode.

The game shows an episode only if its folder has the episode's list of files,
`TLAD/E1_List.txt` and `TBoGT/E2_List.txt`. The Complete Edition's folders have
them (the game itself stays 1.0.8.0). With the `TLAD` and `TBoGT` folders of
the standalone Episodes from Liberty City (Steam depot 12221) the game shows no
episodes; those Steam gives with `download_depot 12210 12212` work. If a list
is missing, the launcher says so by "The episodes" (Mac, iPad, iPhone), and so
does the log; on the Apple TV, missing episode lists are reported in the log.

With the episodes on and "Continue from the last save" on, the game goes on
from your newest save, in the game it was made in (IV or an episode). With no
save yet it opens on that screen. To play another game than your newest save's,
untick "Continue from the last save". If an episode's folder is missing (say
only IV was copied to the iPad, and that episode's saves came through iCloud),
the game goes on from the newest save of a game that is there.

An `-episode` in your `commandline.txt` (`-episode 1` starts The Lost and
Damned's newest save, `-episode 2` The Ballad of Gay Tony's) works with the
episodes on. With the episodes off it is left out and IV starts; the log says
so.

The episodes also bring radio songs, which the game would add to the same
stations in IV and in the other episode. They play only in their own episode,
so IV's stations keep IV's songs; the option "Episodes' radio songs only in
their own episode, not in IV" turns that off.

In an episode, the `update` folder gives its archives for that episode, such as
`TLAD/...img`, and those named for all of them (`EFLC`). IV's archives and data
files, and the mods folder's archives, stay out of the episodes, as they stop
them from loading.

## The game's language

The game speaks the language your Mac, iPad, iPhone or Apple TV is set to
(the first of your preferred languages): English, French, German, Italian,
Spanish, Russian or Simplified Chinese (with converted files, below). Any other language gives the game in
English, as before.
Choose **Language** in the Mac launcher's General tab or the iPad and iPhone
launchers' Game section. The choices are **Same as the system**, **English**,
**French**, **German**, **Italian**, **Spanish**, and **Russian**. An explicit
choice applies at startup, even when the game settings or profile store a
different language. With **Same as the system**, a language previously chosen
in the game's own menu can still take precedence. On Apple TV, the Game tab
offers the **Game in the device's language** switch for the system language or
English. Russian appears in the game's own language menu when the system or
launcher selects it. In German, the game hides a few statistics entries, as
it does on Windows.

Russian needs the Russian files in your game folder: `common/text/russian.gxt`,
`common/data/fonts_r.dat`, and in `pc/textures` `fonts_r.wtd`,
`fonts_r_streamed_1.wtd` (with the episodes on, also their
`common/text/russian.gxt`). If a localized title image is missing, the game can
use its English artwork while keeping the selected text language. If the
required Russian files are missing, the game stays in English. The Russian
text is older than the English: the few lines it lacks (some radio song names,
messages about downloadable content, one mission's subtitles) show in English.
Saves are the same in every language.

Simplified Chinese needs converted files in your game folder:
`common/text/schinese.gxt` and `pc/textures/fonts_sc.wtd` (with the episodes
on, also `TLAD/common/text/schinese.gxt` and `TBoGT/common/text/schinese.gxt`).
No release of the game has them. The text uses the Japanese text's form
(glyph cells, not Unicode) and the atlas is the Japanese font's, grown to
4096×4096 so that the 3,215 characters the translation needs fit
(`src/cjk_font.cpp`). The game then runs its own Japanese text path, with its
reads of `fonts_j.wtd` and `title_offline_ja.wtd` pointed at `fonts_sc.wtd`
and the English title screen. The stock Japanese files are not touched, and
without the Chinese files the game stays in English. The larger atlas is only
used in Chinese, so the Japanese text draws as before.

## Your own music

Independence FM plays your own music, as on Windows. Put the files in the
game's User Music folder: on the Mac `~/Library/Application
Support/gtaiv/drive_c/Documents and Settings/Player/My Documents/Rockstar
Games/GTA IV/User Music`; on the iPad and iPhone the same path below `gtaiv`
in the app's Documents (Files › On My iPad, or On My iPhone, › Liberty Pro
Max). Make the folders that are not there yet. Then run **Complete Scan** in
the game's audio settings. Tracks from 20 seconds to two hours long are
taken. The app the Builder makes and the iPad's and iPhone's read MP3 only;
one built with `install.sh` (Homebrew's full FFmpeg) also reads WMA.

## Bloom and Screen Filter on Mac

In the launcher's **Advanced** tab, choose **On** or **Off** to control
bloom from the launcher. **On** is the game's default. **Use in-game setting
(Display)** gives control to the Display menu in the game. The game remembers
that menu choice for the next time you delegate control. The first time,
it starts from your last launcher On or Off choice.

**Screen Filter** in the same tab offers FusionFix's **Off**, **GTA IV**,
**TLAD**, and **TBoGT** presets. **Default** follows the launcher's
**Colour** setting.
Choose **Use in-game setting (Display)** to add Screen Filter to the title
and pause Display menus. The game remembers your menu choice and uses your
last launcher preset the first time you delegate control. The palettes are
built into the app.

## Instant Stop Taxi on Mac

**Instant Stop Taxi (FusionFix)** in the launcher's **Advanced** tab stops
the taxi immediately after you skip the ride. It starts **Off**. **Use
in-game setting (Controls)** adds **Stop Taxi** to the title and pause
Controls menus. The game remembers that choice. This uses the taxi script in the
episode's FusionFix IMG archive. Keep the archive from your FusionFix
release under the game's `update/GTAIV.EFLC.FusionFix/` folder, in its
original **IV**, **TLAD**, or **TBOGT** subfolder. Each game uses its own
archive.

## FPS Limiter on Mac

In the launcher's **Frame limit** selector, **Use in-game setting
(Graphics)** adds **FPS Limiter** to the title and pause Graphics menus.
It starts from your last launcher cap and then remembers the in-game
choice. The menu offers **Off**, **Custom**, and FusionFix's presets
from 30 through 240 FPS. **Custom** uses the launcher's rate or a rate
supplied through `GTAIV_FPS_LIMIT`. With neither set, it uses the game's
reported refresh rate minus two FPS, or 58 FPS when the refresh rate is
unknown. Minigames with a lower cap keep it.

## Disable Wardrobe Transition on Mac

**Disable Wardrobe Transition (FusionFix)** in **Advanced** skips the
screen fade when changing clothes or buying an outfit. It starts **Off**.
**Use in-game setting (Controls)** adds **No Outfit Fade** to the title and
pause Controls menus for GTA IV and The Ballad of Gay Tony. The game
remembers the menu choice. It uses the wardrobe and shop scripts from
the corresponding local FusionFix IMG archive, in the same update
folder described above.

## Centered cameras on Mac

The launcher's **Advanced** tab has separate switches for the vehicle and
on-foot cameras. **On** removes the vehicle's side offset or the player's
shoulder offset. Each switch starts **Off**. Choose **Use in-game setting
(Controls)** to add **Center Car Cam** or **Center Foot Cam** to the title
and pause menus. The game remembers each menu choice separately.

## Field of view on Mac

In the launcher's **Advanced** tab, set **Field of view** to **Use in-game
setting (Display)** to add the FusionFix **Field of View** slider to the
title and pause Display menus. It adds up to 45 degrees to the gameplay
camera in steps of five. The first time, it starts at your last launcher
value. The game remembers later changes to the slider.

## Always Run on Mac

In the launcher's **Advanced** tab, choose **Use in-game setting (Controls)**
for **Always Run** to add the switch to the title and pause Controls menus.
It starts **Off** and remembers the in-game choice. With **Always Sprint**
set to **Hold** in **Keyboard/Mouse Options**, normal movement runs by
default. Tap the sprint key to switch between running and jogging, or
hold it to sprint.
**Always Run** also allows sprinting indoors.

## Auto Climb Ladders on Mac

Use the **Auto Climb Ladders** selector in the launcher's **Advanced** tab.
Choose **Use in-game setting (Controls)** to expose **Auto Ladders** in the
title and pause menus. It starts **Off** and remembers the in-game choice. With it
on, approach a ladder on foot or in water to grab it without pressing the
climb button. The normal climb button still works.

## Camera Shake on Mac

In the launcher's **Advanced** tab, choose **Use in-game setting (Display)**
to add **Camera Shake** to the title and pause Display menus. It starts
with the last launcher choice, On by default, then remembers changes made
in the game. Turning it off takes effect immediately for the player camera.
Helicopter searchlights keep their shake.

## Action Camera on Mac

In the launcher's **Advanced** tab, choose **Use in-game setting (Display)**
to add **Action Camera** to the title and pause Display menus. It starts
with the last launcher choice, On by default, then remembers changes made
in the game. Turn it off to keep the normal camera while vaulting fences
and taking occupied vehicles.

## Stunt Jump Camera on Mac

In the launcher's **Advanced** tab, choose **Use in-game setting (Display)**
to add **Stunt Jump Camera** to the title and pause Display menus. It starts
with the last launcher choice, On by default, and saves changes made in
the game. Off skips the cinematic camera and its slow motion. The jump
can still count toward your progress.

## Turn Indicators on Mac

In the launcher's **Extras** tab, choose **Use in-game setting (Controls)**
to add **Turn Indicators** to title and pause Controls. It starts with
the last launcher choice, Off by default, and saves changes made in the
game. The manual and GPS route options are also in Extras. With manual
indicators enabled, tap `[` or `]` or a controller bumper to signal. Tap
both together to toggle the hazards.

## Always Show Bullet Traces on Mac

In the launcher's **Advanced** tab, choose **Use in-game setting (Controls)**
under **Always Show Bullet Traces** to add **Bullet Traces** to title and
pause Controls. The game starts with the last launcher choice, Off by
default, and saves changes made during play. The separate TBoGT tracer
placement option remains available in Advanced.

## Sniper controls on Mac

In the launcher's **Advanced** tab, choose **Use in-game setting (Controls)**
for **Allow Movement When Zoomed** or **Extended Sniper Controls**. The
title and pause Controls menus show **Scoped Movement** or **Extended Scope**.
Scoped Movement starts **On**, allowing movement while scoped and moving
controller zoom to the D-pad. Extended Scope starts **Off**. Turn it on to
aim over the shoulder with lighter recoil by default. Press Jump while
aiming to switch between the shoulder camera and the scope. The game
saves each choice independently.

## If something goes wrong

The game's log is `~/Library/Logs/gtaiv.log` on the Mac (written anew at every
start), `log.txt` in the app's Documents on the iPad and iPhone, and in its
Library/Caches on the Apple TV.

An environment variable the launcher does not set itself, given when you start
the app from the Terminal, reaches the game. `GTAIV_MEM_REPORT=30` writes two
`mem:` lines to the log every 30 seconds, saying what fills the game's address
space (all of it and the process heap, then its textures, buffers and shared
heap); `GTAIV_FPS_REPORT=30` writes the frame rate:

```bash
GTAIV_MEM_REPORT=30 "/Applications/Liberty Pro Max.app/Contents/MacOS/gtaiv"
```

Every option of the launcher's table, shown or hidden, is set by the launcher
when you press **Play**, over the same variable given this way. To give one
yourself, start the game without the launcher. Its log then goes to the
Terminal, and the options you do not give take the code's defaults, which are
not all the launcher's (continuing the last save, for one, is off; the Metal
renderer needs `GTAIV_GFX=metal`):

```bash
GTAIV_GFX=metal GTAIV_NAME=1 "/Applications/Liberty Pro Max.app/Contents/MacOS/gtaiv" \
  --no-launcher --game-dir "/path/to/Grand Theft Auto IV"
```

## Mods

Each folder in `~/Library/Application Support/gtaiv/drive_c/mods` is a mod (the
launcher's **Open Mods Folder** opens it). Its files replace the game's at the
same path, such as `pc/...` or `common/...`, wherever they are inside it, so a
mod pack's `update` folder can go there whole. Its `.img` archives are added to
the game's. A file in an episode's folder (`TLAD`, `TBoGT`) replaces that
episode's file; archives there, and the files left out for IV, are left out for
the episodes too. If two mods have the same file, the later name wins. Your game
folder is not changed, and **Load mods** turns them off.

The game's own `update` folder is read the same way, so mods already there keep
working.

Liberty Pro Max loads mod data files. Windows `.asi` plugins and `.dll`
libraries require the Windows game. Get mod data from its original
distributor. Add mods before `install-ios.sh` to copy them to the iPad,
iPhone or Apple TV.

## Local achievements

The PC game reports an achievement through Games for Windows Live
(`XUserWriteAchievements`, ordinal 5278). This build keeps that on the
machine. A new id is appended to `~/Library/Application Support/gtaiv/achievements.json`
with the time, and a toast is drawn for a few seconds with a short chime.
Nothing is sent anywhere. Save files are not read or written.

Achievements already earned in a save from before this feature are not
filled in. The game does not ask Live for those again, and the save's own
statistics were not used: there is no checked layout for them here.

The names, descriptions and points are the public GFWL set for IV (1000G),
The Lost and Damned (250G) and The Ballad of Gay Tony (250G). Sources are
cited in `src/achievements.cpp`. An id that is not in that table is still
stored and shown as "Achievement N". On PC the three games share one id
list (1–50, 51–55, 56–65), so one file holds all of them.

**Achievements (local)** is on the launcher's Extras tab, and in the Extras
section on the iPad, iPhone and Apple TV. It is off until you turn it on,
like the other Extras. Off, writes are ignored the way the port did before.
The **Achievements** tab (on the iPad and iPhone, the Achievements row)
lists all 65, grouped into GTA IV, The Lost and Damned and The Ballad of
Gay Tony, with the description, points, locked or unlocked, and the unlock
time. Each game shows how many are unlocked and the gamerscore so far.
All, Unlocked and Locked filter the list, which refreshes when
`achievements.json` changes. Reset asks first and clears only that file.

**Achievement style** on that tab is `classic` (a dark capsule), `silver`,
`minimal` (flat), `glass` (translucent), `gold`, `crest` (top right) or
`card` (bottom right). The preview is the resting toast. The launcher
passes it as `GTAIV_ACHIEVEMENT_STYLE`. **Achievement position** on the
same tab (and on the iPhone and iPad achievements screen) is `default`,
which keeps each style's own corner, or `top_left`, `top_right`,
`bottom_left`, `bottom_right`, `top` or `bottom`. The launcher passes it
as `GTAIV_ACHIEVEMENT_POSITION`.

`GTAIV_ACHIEVEMENT_TEST` shows one toast and does not record it. A number
is an achievement id (`1`, `40`). A style name (`silver`, `crest`, `card`)
previews that style with Off The Boat. It waits until a few seconds after
the first scene, so the loading screen does not use it up. Lines starting
`achievement:` and `achievements:` go to stderr, the same place as
`gfx: first scene` (`~/Library/Logs/gtaiv.log` when the launcher started
the game). From a Terminal, set `GTAIV_GFX=metal` and
`GTAIV_ACHIEVEMENTS=1` as well: without Metal the game uses the slower GPU
path, and with the option off nothing is recorded.

```bash
GTAIV_GFX=metal GTAIV_ACHIEVEMENTS=1 GTAIV_ACHIEVEMENT_TEST=classic \
  "/Applications/Liberty Pro Max.app/Contents/MacOS/gtaiv" \
  --no-launcher --game-dir "/path/to/Grand Theft Auto IV"
```

The same command with `silver`, `minimal`, `glass`, `gold`, `crest` or
`card`.

The toast is drawn in the Metal present, on the Mac and on iOS. The glass
style is a translucent fill, not a live blur of the frame behind it.

The runtime hook is the commit in `X86RECOMP`
(`3f63a13`, [x86recomp pull request 26](https://github.com/Awis13/x86recomp/pull/26)).
`install.sh` clones `Awis13/x86recomp` and, until that pull request is
merged, fetches `refs/pull/26/head` so the pin can be checked out. After it
lands, set `X86RECOMP` to the merged commit on `liberty` and drop that
fetch. The port then calls `recomp::SetAchievementHandler` and
`recomp::SetPresentOverlay`. Saves, settings and `achievements.json` stay
in `~/Library/Application Support/gtaiv`, not in the app.
