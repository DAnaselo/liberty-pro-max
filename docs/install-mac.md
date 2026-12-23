# Installing on the Mac

## Mac, with the Builder

See [Quick start](../README.md#quick-start). The Builder carries the runtime, libraries,
translator and 7-Zip. It uses Apple's compiler. Run `builder/make_builder.sh`
to package the Builder from source.
[7-Zip 26.06 source](https://github.com/ip7z/7zip/releases/tag/26.06)

Run `builder/check_builder.sh` on macOS with Apple's Command Line Tools
to check Complete Edition detection, rejection of malformed executables,
that a Complete Edition app carries the build's executable and the game
folder's is left unchanged,
the radio preset mappings, build readiness with radio disabled, the
choice of developer tools and where the Builder looks for a Steam install.
The checks use test data in place of game files and radio archives.

### Complete Edition with the Builder

1. Drop the Complete Edition folder on the Builder. Use the folder that
   contains `GTAIV.exe`, or its parent if it contains a `GTAIV` subfolder.
2. Click **Download Rockstar's GTA IV Patch 8 installer**. Choose the
   downloaded `GTA_IV_EFIGS_PATCH_8.exe` in the Builder.
   [Rockstar Patch 8 notes](https://support.rockstargames.com/articles/4DH92vTMXDygNI5nFQGoy6/grand-theft-auto-iv-patch-8-title-update-notes-pc-only)
3. Choose the optional radio settings before you click **Build Liberty Pro Max**.
   The Builder verifies the installer and uses its bundled 7-Zip to extract
   `GTAIV.exe` 1.0.8.0 to a temporary folder. It keeps that executable
   inside the app it builds, and the game starts from it. Your game folder
   is not changed. The launcher reads your Complete Edition game data.

To play an episode, enable **Episodes** in the launcher's **Extras**. The
game uses the 1.0.8.0 save format. See [Saves from elsewhere](using.md#saves-from-elsewhere)
for details.

### GTA IV from Steam

When you have not chosen a game folder yet, the Builder looks for GTA IV in
Steam's folders by itself. The first card then says where it found the game.
A folder you drop or choose always wins over the one found.

It looks in every Steam library on this Mac (a library on a drive that is
not connected is skipped), and where Steam's console is expected to put a
`download_depot` download. Steam lists the game's download in parts called
depots: 12211 holds the base game and 12212 the episodes. Steam's console
can usually be opened with the link `steam://open/console` (in Terminal:
`open steam://open/console`), or by starting Steam with `-console`; neither
was tried on a Mac here.

If the game and its episodes came as two separate folders, the Builder names
both and has a button to show each in Finder. Copy the `TLAD` and `TBoGT`
folders from the episodes' folder into the game folder (the one with
`GTAIV.exe`), then drop the game folder on the Builder or click **Choose…**.

Where it looks, for reference: the libraries listed in
`~/Library/Application Support/Steam/steamapps/libraryfolders.vdf` (and
`config/libraryfolders.vdf`), each with the game's folder named in its
`steamapps/appmanifest_12210.acf` (`steamapps/common/Grand Theft Auto IV`
when there is none); and `steamapps/content/app_12210/depot_12211` and
`depot_12212`, where a `download_depot` download is expected, in
`~/Library/Application Support/Steam` and in
`~/Library/Application Support/Steam/Steam.AppBundle/Steam/Contents/MacOS`.

### GTA IV with SteamCMD

GTA IV has no Mac version on Steam. SteamCMD, Valve's command-line Steam
client, downloads the Windows game from your own account without the
Windows Steam client. Replace `YOUR_STEAM_LOGIN` with the name you sign in
to Steam with (not your profile name):

```sh
brew install --cask steamcmd
steamcmd +@sSteamCmdForcePlatformType windows +force_install_dir "$HOME/Games/GTAIV" \
  +login YOUR_STEAM_LOGIN +app_update 12210 validate +quit
```

`+@sSteamCmdForcePlatformType windows` asks for the Windows files.
`+force_install_dir` takes a full path and comes before `+login`. SteamCMD
asks for your password and Steam Guard code. Choose that folder in the
Builder; the Builder also looks in a `GTAIV` subfolder inside it. Steam's
current download is the Complete Edition: see
[Complete Edition with the Builder](#complete-edition-with-the-builder).
These steps follow SteamCMD's documentation and were not tried here.

### Restore the radio

1. Download Tomasak's 23 May 2025 Radio Restoration archive
   (`Radio.Restoration.Mod.23-05-2025.rar`).
   [Original Radio Restoration release](https://github.com/Tomasak/GTA-Downgraders/releases/tag/iv-latest)
2. In the Builder, turn on **Restore the radio** and drop or choose
   `Radio.Restoration.Mod.23-05-2025.rar`. The Builder verifies the
   archive and uses its bundled 7-Zip to extract the radio archive,
   station listings and episode audio directly from it.
3. Choose **Pre-cut** or **Pre-cut + post-cut Vladivostok**. You can include
   restored beta songs. **Separate GTA IV and Episodes** gives GTA IV its
   original station lineup and uses a different playlist for the episodes.
   **Share GTA IV and Episodes playlists** keeps all stations available.
4. Click **Build Liberty Pro Max**. The Builder installs the radio files
   under `Radio Restoration` in the Mods folder and applies the playlist
   mode in the launcher. Leave **Load mods** enabled in the launcher.

To change the playlist, close the game and move the existing
`Radio Restoration` folder out of Mods before building again. The launcher's
**Open Mods Folder** button opens its location; when a build stops on the
folder, **Show in Finder** beside the Builder's message reveals it. Set up
the radio before running `install-ios.sh` to copy it to another Apple device.

Tomasak, ICan'tReadYourMind and the Radio Restoration contributors made
the radio mod. [Original project and credits](https://downgraders.rockstarvision.com/)

## Mac, from the Terminal

If your game is the Complete Edition, duplicate the game folder in Finder
first. Extract the executable from Rockstar's Patch 8 installer. The command
below uses the copy of `7zz` inside the Builder app. Set the path to match
where you downloaded or moved the Builder.

```sh
(
  set -e
  tmp=$(mktemp -d)
  trap 'rm -rf "$tmp"' EXIT
  "/path/to/Liberty Pro Max Builder.app/Contents/Resources/7zz" \
    x -so -bsp0 -- "/path/to/GTA_IV_EFIGS_PATCH_8.exe" '$0/GTAIV.exe' > "$tmp/GTAIV.exe"
  cd "$tmp"
  printf '%s  GTAIV.exe\n' \
    3d90e7c516fa450ca002e5031e62c0f66b404590f33e6cc9793b0da4fffbfd0f | shasum -a 256 -c
  cp GTAIV.exe "/path/to/GTAIV-copy/GTAIV.exe"
)
```

Use the duplicate in the next command and when the launcher asks for the
game folder.

```bash
git clone https://github.com/Awis13/liberty-pro-max
cd liberty-pro-max
./install.sh "/path/to/Grand Theft Auto IV"
```

`install.sh` installs the build tools from Homebrew, fetches the pinned
x86recomp, checks your `GTAIV.exe`, translates the game's code, builds, and
puts **Liberty Pro Max** in `/Applications`, with an icon made from the logo
in your game files. The first run takes about 15
minutes on an M-series Mac. Run it again after `git pull` to update.

### Offline builds and optional FusionFix data

With Apple’s Command Line Tools 16.3 or newer installed, or Xcode 16.3 or
newer selected as the developer tools, and the Builder app and game files
already on disk, the Builder can build and install the Mac game offline.
Complete Edition also needs a local Patch 8 installer. Radio Restoration
and FusionFix are optional local inputs.

In the Builder, leave **FusionFix data** empty for a stock build or choose the
official FusionFix 5.1.2 release ZIP. The Builder checks its SHA-256 and uses its
bundled 7-Zip to import only the update data. To use those files, turn on
**Use FusionFix data imported by the Builder** under **Advanced** in the game
launcher. This is off by default. Existing update folders still work through
the launcher’s separate mission and model fixes setting.

Run the same offline build from Terminal using the Builder app on disk:

```bash
./install.sh --offline "/path/to/Liberty Pro Max Builder.app" "/path/to/GTA IV"
```

The offline command accepts local inputs with `--patch FILE`,
`--radio RAR` and `--fusionfix ZIP`. Use a Builder release that includes
FusionFix import to use the last option.

To package the Builder itself offline, first put the pinned x86recomp checkout
and macOS build prerequisites on disk. Prepare the macOS libraries with
`PLATFORMS=macos tools/apple_deps.sh` in advance, and put the exact SoftFloat
CORE-MATH and Zydis revisions from the pinned x86recomp CMake files under
`out/apple/src/softfloat`, `out/apple/src/coremath` and `out/apple/src/zydis`. Include
the Zycore submodule in the Zydis checkout. Then run
`builder/make_builder.sh` with `BUILDER_OFFLINE=1` and point
`BUILDER_7ZZ_ARCHIVE` at the local official 7-Zip macOS archive. Offline
packaging uses ad hoc signing.

To cap the frame rate, choose **General → Frame limit → Custom** in the
game launcher. Enter a whole number from 10 to 999 and click **Play**.
The launcher remembers the value even if you later choose **Off**.

Saves and settings are kept in `~/Library/Application Support/gtaiv`; the
game's log is `~/Library/Logs/gtaiv.log`. Every graphics setting, high
texture quality too, can be chosen without a `commandline.txt`: the
launcher gives the game `-norestrictions -availablevidmem 2047` itself. A
`commandline.txt` in the game folder is still read, on every device, after
those two, so its own values win (another `-availablevidmem`, say); only
the resolution chosen in the iPad, iPhone or Apple TV launcher wins over
its `-width` and `-height`. Only the game
folder's own `commandline.txt` is read, not one inside a mod or the
`update` folder. Files it takes in with `@name` are read from the game
folder too; the installer copies only `commandline.txt` itself to the iPad,
iPhone and Apple TV, so copy such files there by hand. An `@name` given
after `--` is not read behind a launcher. The log's first lines show the
arguments the game was given.
