# Installing on the iPad, iPhone and Apple TV

## iPad

After the Mac install (the iPad build uses the game's code it translated),
with the iPad connected:

```bash
./install-ios.sh YOUR_TEAM_ID
```

`install-ios.sh` builds the iPad's libraries (SDL3, FFmpeg, glslang,
SPIRV-Cross), makes a signing profile with those capabilities, builds the app
with its icon and installs it, then copies the game's files (15 GB) into it
over the cable, and your mods if you have any on the Mac.
The first run takes about 40 minutes.

Then open **Liberty Pro Max** on the iPad, check the settings, press
**Play**. The defaults are two thirds of the iPad's own screen (1820×1364
of 2732×2048, say) with SMAA at 60 fps; the game's own graphics menu
decides the rest: lower its view and detail distance if busy streets drop
below 60. **Frame limit** offers 60, 40, 30, Off or Custom. For a custom cap,
enter an integer from 10 to 999 and tap **Save**. Off leaves the pace to
the screen, up to 120 fps on a 120 Hz one. The game's log is
`log.txt` in the app's Documents (Files › On My iPad, or `devicectl`).

## iPhone (experimental)

The same, with the iPhone connected instead (with both connected,
`--iphone` picks the phone):

```bash
./install-ios.sh --iphone YOUR_TEAM_ID
```

The launcher's resolutions are the phone's own screen at half, two
thirds (the default), five sixths and full size: 1912×880 of 2868×1320,
say. Play it with a controller or a keyboard: the touch controls are laid out
for the iPad's screen and come out small on a phone.

## Apple TV (experimental)

After the Mac install, with the Apple TV paired:

```bash
./install-ios.sh --tv YOUR_TEAM_ID
```

The same steps as for the iPad, built for tvOS. Before gameplay, a native
launcher offers Game, Graphics, Fixes and Extras tabs, with a shared Play
button. The default is 1920×1080 with SMAA and no software frame limit.
Choose **Graphics → Frame limit → Custom**, enter 10–999 FPS with the remote
and select **Save**. Choose **Off** to remove the cap.
Graphics also offers 1280×720 and 1600×900. The fourth-generation Apple TV
4K (A19) adds 3840×2160 under **Graphics → Resolution**. The episodes are on
by default and can be changed in Extras. Their folders are copied with the
game's.

On the A15, DXT textures are decoded on upload, which increases texture
memory use. The default texture quality helps fit the A15 model's 2.1 GB
app memory limit. On the A19, Metal samples DXT1, DXT3 and DXT5 as BC1,
BC2 and BC3. Keeping these textures compressed avoids CPU decompression
and reduces texture memory use. 4K still uses larger render targets.
The log is `log.txt` in the app's Library/Caches (`devicectl`).

If a copy is interrupted, run the uploader again with the same state file
to resume it. Play warns when the transfer marker is not ready. After the
transfer has stopped, **Try Existing Files** can start an existing install
without removing the marker; incomplete game files may still fail to load.
The recovery action is unavailable when `GTAIV.exe` is missing or empty.
A `GTAIV.exe` that is not version 1.0.8.0 does not disable it: the app
then closes at Play, and `log.txt` names the file.

The app's icon is made on your Mac from the logo in your own game files,
as on the iPad.
