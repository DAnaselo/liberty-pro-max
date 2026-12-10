# Fixes and options

Apple TV now opens a remote-friendly launcher with Game, Graphics, Fixes and Extras tabs. Its existing settings persist between launches; the title and Play button stay fixed while tabs change. Compile Shaders is the last Game option. It prepares pipelines recorded by earlier runs, shows shader-function and pipeline progress separately, and supports cancellation with saved work retained. Play stays locked until compilation and archive writes finish. A ready cache disables the action; an empty cache asks you to play first. Previously unseen pipelines may still compile during gameplay. Metal HUD support is enabled only when Performance overlay is on; enabling it after cache inspection may require relaunching the app.

The Mac's launcher has four tabs. **General**: the game folder, full screen
or a window (on a display with a notch, also the whole screen), vertical sync,
a frame limit (off, 30, 60 or 120 fps), anti-aliasing (TAA, SMAA, MetalFX)
with the MetalFX resolution and sharpening, the console gamma (off, the
Xbox 360's or the PS3's contrast), the performance overlay,
skipping the logo screens, continuing the last save, the game's language,
mods (**Open Mods Folder**) and the saves' folder (**Open Saves Folder**).
The Mac launcher can give the title and pause **Game** menus control of
**Windowed**. Menu changes and Alt+Enter use the game's display reset and
save that choice for the next launch. In Windowed mode the window fits
inside the desktop. The game's render resolution is kept. Explicit game
arguments can choose the starting mode for a launch.
**Borderless window** in Mac General is Off by default. On removes the
window frame from the game window. **Use in-game setting (Game)** gives
title and pause menus a **Borderless** choice. It is saved independently
of **Windowed** and takes effect again when returning from fullscreen.
A window that would extend off its display is fitted to the display.
**Extra Night Shadows** in Mac Advanced defaults to **Stock**. **Off**
turns off outdoor night shadows and keeps indoor lamp shadows. **Lamps**
keeps the game's lamp shadows and frees the slots normally used by traffic
headlights. **Lamps + Headlights** also lets the player's headlights cast
shadows. The game's **Night Shadows** quality setting still applies.
**Use in-game setting (Game)** puts **Night Shadows+** in the title and
pause menus. With the experimental extended vehicle shaders installed and
enabled, the menu also offers **Lamps+Beams+Car**. It adds vehicle shadows
from local lights while keeping the player's own car and its occupants out
of local shadow maps while its headlights cast shadows. Ray tracing uses
its own light and shadow settings.
**Seasonal Events** in Mac Advanced is Off by default. On uses the local date
to load FusionFix's Halloween lighting from October 30 through November 1 or
winter lighting from December 30 through January 2. The matching base and
extended timecycle files must be present in the FusionFix update folder.
**Use in-game setting (Game)** gives the title and pause menus control of the
switch. Changes take effect in the loaded world. The installed FusionFix
text files supply the event notices.
**Falling snow during the winter event** in Extras replaces rain and storm
particles with snow, suppresses rain surface audio, and keeps surfaces dry
during the event. Turn it off to keep the winter lighting with the game's
usual precipitation.
**Snow on vehicles during the winter event** in Extras uses the snow
variants for windows, glass dirt, tyre sidewalls, and car and truck mud.
It requires the textures in FusionFix's `update/pc/textures/fx_rain.wtd`.
A missing variant falls back to the original texture.
**Winter surface effects** in Extras gives selected roads and other
surfaces grass and dirt effect groups during winter. It also suppresses
six sand, mud, and tyre particle effects. The original material effects
return at the end of the event.
**Snow on world surfaces during the winter event** in Extras adds FusionFix's
snow to scene materials before lighting. The Builder extracts the snow texture
from the selected FusionFix archive. With a manual install, place the tagged
FusionFix `source/resources/snow/snow.dds` at
`update/pc/textures/fusionfix-ground-snow.dds`. A missing texture skips the
ground effect.
**Light shafts from streetlamps during winter** in Extras adds shafts to
eligible spotlights in windy, cloudy, rainy, drizzly, foggy, and stormy
weather. Their strength blends with weather changes and fades with distance.
**Quieter pedestrian reactions to driving during winter** in Extras suppresses
pedestrian reactions to driving on the pavement and erratic driving during
the winter event. Both reactions return when the event ends.
**Seasonal cheats** in Extras enables `SCARYFACE` or `266-555-0100` for
Halloween and `LETITSNOW` or `766-555-0100` for winter. Enter the same
code again to turn that event off. A manual choice suspends calendar
switching until the game restarts without changing the saved Game setting.
To start with a manual event, set `HalloweenCheat = 1` or
`SnowCheat = 1` under `[CHEATS]` in `plugins/GTAIV.EFLC.FusionFix.ini`.
**Skip Intro** can use the launcher's On or Off choice, or the title and
pause **Game** menus. A choice made in the game takes effect on the next launch.
**Skip Menu** uses the same ownership choices for continuing from the last save.
Hold Shift through startup to keep the menu for that launch. With episodes enabled
and no save, the episode chooser still opens.
The Mac Advanced tab can delegate **Focus Loss** to the in-game **Game** menu.
On pauses the simulation when the game window is minimized.
**Cutscene Letterbox** in Mac Advanced defaults to **Stock**. **On** frames
cutscenes at 16:9 on narrower displays, and **Off** removes their top and
bottom borders. **Use in-game setting** gives the title and pause **Game**
menus control of **Letterbox**, with a separate saved choice.
**Pillarbox** in Mac Advanced keeps the existing cutscene switch. **Use
in-game setting** gives the title and pause **Game** menus control of the
side borders in both cutscenes and loading screens. Loading art stays centred.
**Transparent Map Menu** is Off by default. Mac Advanced can delegate it to
**Transparent Map** in the title and pause **Game** menus. On shows the blurred
paused scene behind the map.
**FPS Counter** is Off by default. Mac Advanced can give the title and pause
**Game** menus control of the episode-colored counter. With in-game control,
the counter previews on its settings row and on **Display**. **Show memory usage
with the FPS counter** adds the streaming and virtual heap sizes and the
game process footprint when the counter is visible.
**Extras**: this port's own additions, the episodes, turn indicators, pad
icons, the DualSense's triggers and light bar, phone cheats and full damage,
each off until you turn it on, and the episodes' radio songs kept to their
own episode and Spatial Audio, on. Local achievements are off until you
turn them on. The list and the toast style are on the **Achievements** tab.
**Advanced**: shadow and reflection resolution, field of view, fast loading,
**Combat** (stun punch and executions on anyone), then every fix below, each
a switch. Most fixes follow FusionFix's and ZolikaPatch's (by what they do;
their code is not used), some are this port's own.

In Mac Advanced, **Radar zoom hold (ms)** sets how long the radar stays
zoomed out after release. The default is 3000 ms. Enter a value from 0
to 60000 ms. Zero gives the game its usual hold-to-zoom behavior, as does
turning the checkbox off. When starting without the launcher, set the
duration with `GTAIV_RADAR_ZOOM_DELAY_MS`.

On the iPad and iPhone the settings screen has the same in sections: **Game**
(touch controls, continuing the last save, skipping the start screens, the
game's language, mods, fast loading, stun punch and executions on anyone), **Extras**, **Graphics**
(resolution, anti-aliasing, sharpening, console gamma, frame limit, shadows, reflections, field of view,
the performance overlay) and **Fixes**.

**Pad icons** need the other pads' button pictures, which the game does not
have: the update folder's `update/pc/textures/buttons_360.wtd` must hold,
beside the game's own Xbox 360 button textures, each other pad's set under
the same names with a prefix: `XBONE_` (Xbox One and Series), `PS3_`, `PS4_`,
`PS5_` and `SWITCH_` (`PS4_A_BUTT`, say). A set with a texture missing is not
used. The game's own `pc/textures/buttons_360.wtd` has only the Xbox 360 set,
so without such a file the option changes nothing.

**DualSense** (the PlayStation 5 pad; other pads are left alone): with the
option on, the triggers and the light bar follow the game.

| When | Left trigger | Right trigger | Light bar |
|---|---|---|---|
| Menus, the pause menu, cutscenes | free | free | the pad's own colour |
| Driving (not helicopters) | brake: pushes back | accelerate: pushes back lightly; shakes for a moment on a gear change | the pad's own colour |
| On foot with a gun in hand, not shooting | free | fire: pushes back from early in its travel, then gives way with a click, differently for pistols, submachine guns, rifles, shotguns, sniper rifles and heavy weapons | the pad's own colour |
| Shooting (as the game counts shots, not the trigger) | free | vibrates low in its travel: submachine guns and rifles as long as they fire, at about their rate of fire; pistols, shotguns, sniper rifles and rocket launchers one short kick a shot (shotguns and sniper rifles the strongest); released, the click again | the pad's own colour |
| On foot with fists, a melee or a thrown weapon | free | free | the pad's own colour |
| Wanted, while playing | as above | as above | flashes red and blue, faster from three stars |

The light bar is not touched until you are first wanted; when the stars are
gone, in the pause menu and when the game quits it goes back to the pad's own
colour and the triggers are freed. The game's own vibration (engine, crashes,
gunfire) is the game's, as on any pad, with or without the option. The
option is new and has not been tried on every setup yet: the code handles the
pad by cable and by Bluetooth on the Mac, and through the system's controller
support on the iPad and iPhone. On Apple TV, it can be enabled in Extras
for supported controllers. Not yet: gyro aiming.

**Ray tracing** (the Mac, experimental, off by default): the launcher's
Advanced tab has a row for it on Macs whose GPU traces rays in hardware (M3
and newer); elsewhere it is not shown. **Shadows** traces the sun's and the
moon's shadows and those of every lamp in view (street lamps, headlights,
sirens, shop lights) in place of the game's shadow maps, with the sun's
light bounced once off what it lights and fog in the low sun. **Shadows and
reflections** adds traced reflections on car paint, glass and wet
streets. It is heavy: about 40 fps in the city at
3440×1440 on an M3 Pro, less in a subway station full of lamps, and it is
made for TAA (the traced light is sampled sparsely and TAA averages it).
With it off the game runs as before. It is new: expect rough edges, and
tell us what you see.

**Colour filter** (`GTAIV_COLOUR_FILTER`; on the Mac, **Colour** on the
launcher's General tab): the timecycle's colour correction, which tints the whole picture
(the yellow days and evenings, the blue-green nights). `game` keeps the
game's own, the default without ray tracing. `natural` makes it neutral, the
default with ray tracing. `cool` takes the tint out and leans the picture a
little cool (red 0.90, blue 1.12), which balances the warm sunlight that
`natural` leaves yellow. Nothing else changes: desaturation, gamma and the
light's own colours stay the game's.

**Spatial Audio** (the Mac, on by default): the game's own 5.1 sound,
placed around your head. The game is told it has 5.1 speakers and mixes
its sound into six channels, as it does on a PC with a surround system: a
siren coming up from behind is in the back channels, gunfire to your left
in the left ones. The Mac's spatial audio renders those channels for what
is playing. It has been heard on AirPods Max, with head tracking (the
sound stays put when you turn your head) and the listener's personal
spatial audio profile in use. On other headphones it is rendered the same
way; on the Mac's own speakers through their own surround; a device set up
as surround speakers in Audio MIDI Setup gets the 5.1 as it is. The output
follows the device you choose while you play. Those last ones (other
headphones, Bluetooth speakers, which the Mac cannot tell from
headphones, a surround receiver, a change of device mid-game) are written
for but have not been tried yet. With the option on, the game mixes in
surround even when its audio menu's speaker setting says headphones or
stereo (which would put everything in front); the menu and your profile
keep your setting, and it applies again with the option off. The iPad and
iPhone already put the game's stereo around you on their own (Spatial
Audio in Control Center) and have no switch for it.

**Alternative Dialogues** plays alternate car banter in supported missions. On
the Mac, choose **Use in-game setting (Audio)** in Advanced to control it
from the title or pause Audio menu. The choice applies when a mission starts.

**Cutscene Audio Sync** in the Mac Advanced tab offers the three FusionFix
modes. **Off** favors the game timer, **Alternative** follows audio between
playing sections, and **On** follows audio during playback. Choose **Use
in-game setting (Audio)** to control the three modes from the title or pause
Audio menu. While a cutscene plays, Up Arrow or D-pad Up cycles the in-game
setting. After the window regains focus, Off and Alternative briefly follow
the audio clock. **Default** keeps the previous launcher preference. **Smooth**
selects the port's smoother clock for GTA IV and TLAD.

<details>
<summary>All fixes and options</summary>

<!-- fixes:begin -->
147 switches in the launcher (Advanced and Extras tabs; the iPad and iPhone have them on their settings screen, and Apple TV has Fixes and Extras tabs). Each one is also an environment variable, `GTAIV_` and the name in capitals in `src/launcher_options.h`. FusionFix shader choices (shadow filter, tree lighting, tree leaves, motion blur and extra dynamic shadows) are listed under FusionFix and take effect when FusionFix extended shaders are enabled.

#### High frame rates

The game was made for 30 fps; these keep it right at any frame rate.

| Option | Default |
|---|---|
| Ladders: no stalls before climbing at high frame rates | on |
| No speed-up above 300 fps | on |
| Vehicle and ragdoll physics steady at high frame rates | on |
| Scripted doors and gates move at the right speed | on |
| Camera shake as strong at any frame rate | on |
| Helicopter rotors break as easily at any frame rate | on |
| Loading screen pictures move at console speed | on |
| 30 fps in pool, air hockey, arm wrestling, bowling, drinking | on |
| Radar moves smoothly at high frame rates | on |
| Bonnet camera sway smooth at high frame rates | on |
| Final mission: helicopter climb not harder at high frame rates | on |
| Cutscene animations smooth and in sync with their audio | on |
| No water flicker | on |
| Crouch camera height transition smooth at high frame rates | off |

#### Cameras

Custom on-foot and vehicle camera delays set independent mouse and controller hold times from 0 to 4.5 seconds. Custom vehicle return speeds set separate mouse and controller values from 0 to 7. The delay still applies before return speed. Controller look, controller aim and mouse aim sensitivity each have 21 steps.

| Option | Default |
|---|---|
| No forced camera centring at the edge of cover | on |
| Keep camera shake (hand-held, drunk, vehicles) | on |
| Cutscene cameras steady, without sudden zooms or flicker at cuts | on |
| Car camera swings back faster with keyboard and mouse | on |
| Use the GTA IV motorcycle camera in TLAD | off |
| Cinematic camera when vaulting walls and jacking cars | on |
| Cinematic camera and slow motion on stunt jumps | on |
| On foot, the camera waits 2 s after the mouse before recentring | on |
| Car camera centred behind the car | off |
| On-foot camera centred behind the player | off |
| On foot with a gamepad: camera waits 2 s before recentring | off |
| In vehicles: camera waits 2 s before recentring | off |
| Custom on-foot camera delays | off |
| Custom vehicle camera delays | off |
| Custom vehicle camera return speeds | off |
| Custom look and aim sensitivity | off |
| Aiming zoom remembered between aims (as on Xbox) | off |
| First-person helicopter reticle with a gamepad | on |
| Stunt jumps: mouse wheel sets the slow motion | on |
| Video editor: free camera without bounds | on |
| Drive-by shots land in the crosshair when high up | on |
| No motion blur flicker while the camera shakes (drunk) | on |
| Raw mouse input (bypass 8-bit quantization and deadzone) | off |

#### Wide screens and the interface

| Option | Default |
|---|---|
| Episode-colored FPS counter | off |
| Show memory usage with the FPS counter | off |
| Pause menu map fits wide screens | on |
| Draw the paused scene behind the map | off |
| Cutscenes framed 16:9 with side bars on wide screens | on |
| In-game internet and police computer fit wide screens | on |
| Mouse cursor scaled to the screen | on |
| Menu cursor hidden while playing with a gamepad | on |
| Target health on the reticle with the mouse | on |
| Keep the radar zoomed out after release | on |
| Pause menu opens and closes without delay | on |
| Skip the loading spinner | off |
| Right click goes back in menus and steps an option down | on |
| Pause menu shows the game's version, the archives open and memory use | off |
| Pause menu time and money spaced as on consoles | on |
| Menu lists show 32 rows before scrolling | on |

#### FusionFix

Its mission, model and extended shader fixes need its update folder in the game folder.

| Option | Default |
|---|---|
| Use FusionFix's mission and model fixes if installed (update folder) | on |
| Use FusionFix data imported by the Builder | off |
| Use FusionFix's extended shaders if installed (update folder) | off |
| FusionFix shaders: tone mapping (highlights not clipped) | off |
| FusionFix shaders: bloom keeps its colour with tone mapping | on |
| FusionFix shaders: exposure adapts as on consoles | on |
| FusionFix shaders: definition (sharper image) | on |
| FusionFix shaders: unclamped sunlight | off |
| FusionFix shaders: smooth shorelines | on |
| FusionFix shaders: smooth light volumes | on |
| FusionFix shaders: cascaded shadow fixes (atlas, ranges) | on |
| FusionFix shaders: high resolution cascaded shadows (heavy) | off |
| FusionFix shaders: volumetric fog | off |
| FusionFix shaders: pre-alpha depth buffer copy | on |
| FusionFix shaders: raindrop scene refraction | on |
| FusionFix shaders: stipple filter (smooth screen-door fades) | on |
| FusionFix shaders: separated depth of field | on |
| FusionFix shaders: sun shafts | on |
| Shadow filter (Sharp / Soft / Contact hardening) | Sharp |
| Tree lighting (PC / PC+ / Console) | PC+ |
| Tree leaves (PC / PC+ / Console) | PC |
| Motion blur (Off / 1/8 / 1/4 / 1/2 / Full) | 1/4 |

#### Lights, shadows and effects

| Option | Default |
|---|---|
| Neon signs glow from every angle | on |
| Distant city lights as on consoles (from 7 pm, street level) | on |
| Reflections and car dirt as on consoles | on |
| Mirrors show graffiti and other marks near them | on |
| Water surface tiling as on consoles | on |
| No flickering lights where there are many | on |
| Reversing lights at the back of the car | on |
| Rain lit as on consoles (visible at night) | on |
| Police helicopter searchlights do not flicker | on |
| The Night Shadows setting changes how sharp night shadows are | on |
| Street lamps keep the shadows of people and cars when the camera turns or cars drive by | on |
| Brake lights stay on while your car stands | off |
| Keep bloom (glow around bright lights) | on |
| Keep depth of field blur | on |
| Vehicles cast shadows from street lights (needs FusionFix shaders) | on |
| The glow of lamps and signs does not cut into what is in front of it | on |
| Every light casts moving shadows (very slow) | off |
| Shadow under cars at any distance | on |
| No shadow patch under cars | off |
| No shadow patch under cars in cutscenes | off |
| High detail reflections (heavy for the GPU) | off |
| Red and amber glass from broken tail lights and indicators | on |
| Tracer on every shot | off |
| TBoGT: tracers drawn in the right place | on |
| Trees and bushes cast real shadows (needs FusionFix shaders) | on |

#### Gameplay

| Option | Default |
|---|---|
| Weapon recoil with the mouse as with a gamepad | on |
| Health from a save at most a full bar (trainer saves) | on |
| Saves made with Games for Windows Live can be loaded (checked by their own sum) | on |
| Saving from the phone works in vehicles | on |
| Radio keeps playing after cutscenes | on |
| Cars do not swerve under trains | on |
| Date does not go back after dying or arrest | on |
| Helicopters fly up to 770 m (as in TBoGT) | off |
| Cops take off their hats in vehicles (as on consoles) | on |
| No double death animation after a melee counter | on |
| Bikes: feet down when stopped on the phone and when reversing | on |
| Walk while zoomed in with a sniper rifle | on |
| Climb ladders by walking into them | off |
| Death and arrest music (cut on PC) | off |
| Cars roll to a stop instead of freezing (costs CPU) | off |
| Parked vehicles keep their wheels turned | off |
| Always run (tap sprint: run or jog, hold: sprint) | off |
| Sniper rifles aim over the shoulder; Jump toggles the scope | off |
| Lighter recoil during Extended Scope shoulder aim | off |
| Distant traffic on every road at any height | on |
| Missions play the alternative car banter | off |

#### Limits, streaming and stability

| Option | Default |
|---|---|
| Draw distance settings apply from the start (costs fps) | off |
| More kinds of cars in traffic (no streets full of taxis) | on |
| Twice the game's limits for people's actions and object lists | on |
| No crash in "In the Crosshairs" at long draw distance | on |
| City not held back from loading by the game's memory limit | on |
| More memory for loading the city | off |
| No crash on phone calls in The Lost and Damned | on |
| Game errors only to the log, no error box (may crash later) | off |
| No crash when someone other than the player aims a thrown weapon | on |

#### Mac, iPad, iPhone and Apple TV

| Option | Default |
|---|---|
| Saves synced with your iPad, iPhone and Apple TV at start and quit (Apple TV: needs Xcode) | on |
| Keep running when the window is not in front | off |
| Ignore gameplay input when a windowed game loses focus (Mac) | off |

#### Extras

This port's own additions, on the launcher's Extras tab (a section of their own on the iPad and iPhone). The Apple TV enables the episodes by default; its Extras tab can change this.

| Option | Default |
|---|---|
| The episodes, when their folders are in the game's | off |
| Episodes' radio songs only in their own episode, not in IV | on |
| Turn indicators when steering, hazard lights after a crash | off |
| Turn indicators by hand: [ and ] or bumpers, both for hazards (needs Turn indicators) | off |
| Route indicators: with a GPS route, the turn indicator comes on before the turn and towards the kerb on arriving (needs Turn indicators, not by hand) | off |
| Pad icons: PlayStation, Xbox, Switch and Steam buttons on screen (needs their textures in the update folder) | off |
| DualSense: adaptive triggers when driving and with a gun in hand, light bar flashes red and blue while wanted | off |
| Spatial Audio: the game's 5.1 sound around your head, with head tracking on AirPods | on |
| Phone cheats: beta gloves (458-555-0100), beta hair (288-555-0100) | off |
| Seasonal cheats | off |
| Falling snow during the winter event | on |
| Snow on vehicles during the winter event | on |
| Winter surface effects | on |
| Snow on world surfaces during the winter event | on |
| Light shafts from streetlamps during winter | on |
| Quieter pedestrian reactions to driving during winter | on |
| Full damage: the player takes bullet damage ×3, explosion, fire and thrown object damage ×1.5 | off |
| Achievements (local) | off |

<!-- fixes:end -->

</details>

With turn indicators on, flick the left stick to set an indicator before a
turn; flick the same way to turn it off.

Not yet here from FusionFix: its ambient occlusion (SAO), the console gamma's
dithered variant and its brightness change, HDR output, depth effects through transparent surfaces (pre-alpha depth), MSAA in
reflections, camera sensitivity ranges and ragdoll on demand. The episodes'
vehicles and weapons in IV are not here yet. On a Mac, FusionFix's raw input,
keyboard lighting, graphics API choice and plugin loaders have nothing to do.
