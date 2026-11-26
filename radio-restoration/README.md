# Radio Restoration for GTA IV

Radio Restoration is a macOS app for Tomasak's 23 May 2025 release. The app
supports Liberty Pro Max and the Windows Complete Edition with FusionFix.

## Use with Liberty Pro Max

1. Build Liberty Pro Max and choose **Open Mods Folder** in its launcher.
2. Extract `Resources/Radio Restorer` from the original release. Keep
   `data1.dat` and the playlist DAT files together.
3. Open Radio Restoration and select **Liberty Pro Max**. Choose `data1.dat`
   and your playlist. **Pre-cut** restores the pre-cut playlist.
   **Separate GTA IV and Episodes** keeps separate station playlists.
4. Click **Export Mod** and choose the Mods folder. The app creates a
   `Radio Restoration` folder there. Enable **Load mods** in the Liberty Pro
   Max launcher and start the game.

Keep about 2.5 GB free for extraction. To change the playlist, move the
existing `Radio Restoration` folder out of Mods before you export again.
To remove the mod, move that folder out of Mods while the game is closed.

## Use with the Windows game

Select **Complete Edition with FusionFix**. Choose your game folder and the
same radio archive. If the app asks for FusionFix, choose an extracted
FusionFix folder. Select the playlist and click **Install**. Launch the game
through your Windows compatibility setup with FusionFix enabled.

The app stores backups in `.radio-restoration` in your game folder. **Remove**
restores those backups and removes the files the app added. Keep the backup
folder until you remove the mod. The app checks for other edits before it
changes a managed file.

## Build and check

The app runs on macOS 13 and newer. To build it, install GNU Fortran and
Apple's Command Line Tools with Swift 6. Run `make app` to build and sign
`build/Radio Restoration.app` for your Mac. Use `ARCH` and a matching `FC`
for a different target. Use `SDK` to select a macOS SDK for the build.

```sh
make app
make lint
make check PAYLOAD="/path/to/Radio Restorer/data1.dat" \
  GAME="/path/to/GTAIV" FUSIONFIX="/path/to/extracted/FusionFix"
make check BUILD=build/runtime-checked SWIFT_OPT="-Onone -g" \
  FFLAGS="-O0 -g -fcheck=all,no-recursion" \
  PAYLOAD="/path/to/Radio Restorer/data1.dat" \
  GAME="/path/to/GTAIV" FUSIONFIX="/path/to/extracted/FusionFix"
```

The checks use a temporary game folder. They cover playlist selection,
installation, preset changes, recovery, removal and export. The Fortran
routine selects the playlist. Swift handles file verification, export and
the interface. The app checks each DAT file's SHA-256 before extraction.
The app and this repository use the DAT files you extract from the original
release.

The Fortran code uses explicit declarations and argument intent. The build
treats compiler warnings as errors. `make lint` checks the Swift format and
79-character source width. [NASA NPARC programming guidelines](https://www.grc.nasa.gov/www/winddocs/guidelines/pgmstds.pdf)

Tomasak, ICan'tReadYourMind and the Radio Restoration contributors made the
original mod and Windows installer. [Original release](https://github.com/Tomasak/GTA-Downgraders/releases/tag/iv-latest) · [Project and credits](https://downgraders.rockstarvision.com/)
