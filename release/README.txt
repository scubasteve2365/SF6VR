STREET FIGHTER 6 VR  v1.0.3
===========================

Play Street Fighter 6 offline in your VR headset: full 3D (both eyes drawn from the same moment), the HUD fixed
in the room, fights at the game's normal 60 frames a second while your headset runs at its own rate.

Support the mod: https://buymeacoffee.com/scubasteve2365
Source and downloads: https://github.com/scubasteve2365  (MIT licence)


WHAT YOU NEED
-------------
- Street Fighter 6 on Steam (Windows).
- A PC VR headset with SteamVR (for example Pimax, Index, Vive) or a Quest with Virtual Desktop.
  Tested on a Pimax through SteamVR. Not yet tested on Quest 3 through Virtual Desktop: it should work, but
  please report how it goes.
- A gamepad. Xbox pads are the reference; the game's own pad support is used. No motion controls.
- The Microsoft Visual C++ runtime (x64). The installer checks and offers the download.


IMPORTANT: OFFLINE ONLY
-----------------------
The mod blocks the game's online features while it is installed. Capcom treats mods online as cheating.
Uninstall the mod (run the installer, choose 2) before you play online.


INSTALL
-------
1. Extract the whole zip anywhere (for example your Downloads folder).
2. Double-click SF6VR_install.bat and type 1.
   It finds Street Fighter 6 through Steam, backs up any file it replaces, copies the mod's files and checks them.
   Windows Defender or your antivirus may flag dinput8.dll (all REFramework mods use that name) or
   sf6vr_eyesize.exe (a small helper the mod starts to ask your headset for its picture size). Only allow them if
   you downloaded the mod from github.com/scubasteve2365. If you would rather not keep sf6vr_eyesize.exe, delete it:
   the mod still works, but the very first VR start (and the first start after you change headsets) will ask you to
   restart the game once.
3. Start SteamVR (Pimax and other SteamVR headsets) or Virtual Desktop (Quest) and wait until it is ready.
4. Launch Street Fighter 6 from Steam.

When the game starts, the mod asks your headset for its picture size (a second or two) and sets the game to it,
so the first start is already full size. If the headset is not ready yet, the mod uses the size from your last
VR start; only if it has none (or you changed headsets and SteamVR was not ready) will the menu ask you to
restart the game once.

UNINSTALL: run SF6VR_install.bat and type 2. It removes the mod's files, puts back anything it replaced, and
offers to put the game's graphics and window settings back to how they were.


THE MOD MENU
------------
Open or close: hold both thumbsticks in for half a second, or press Insert.
Move: D-pad. Change: D-pad left/right. Select: A. Close: B. Tabs: LB / RB.
Every change is saved at once. The bottom of the menu explains the selected row.

GENERAL
  Recenter            Puts the view, HUD and menu in front of you, at your head's height (use it if the room looks too high or low).
  Fighter size        30% to 400%. 100% is life size; higher makes everything bigger, lower is a tabletop arena.
  Fight camera        Follow (as on a monitor) or Steady (ignores small pans and zooms; cuts still happen).
  Smooth motion       Predict (default), Blend or Off: how the fighters are drawn between the game's 60 frames.
  Outside fights      Headset rate (default): in World Tour and the menus the game runs at your headset's rate.
                      60 a second: the v1.0 behaviour (some pictures shown twice, slower in World Tour).
  Slow fights         Catch up (default): when the game runs below 60 frames a second (World Tour street fights
                      on many PCs), the fight takes an extra step now and then so it still plays at normal speed.
                      Off: the fight plays in slow motion when the game drops below 60 (the v1.0.2 behaviour).
GRAPHICS
  Resolution          Picture sharpness per eye, in percent of what your headset asks for. Next launch.
  Screen filter       Off (default): the game's gray brush-stroke filter after a win is not drawn.
  Screen shake        Off (default): sets the game's own Screen Shake option.
  World Tour fights 30 FPS   Off (default): holds the game's "Limit World Tour Battles to 30 FPS" option off.
  Letterbox           Off (default): no black bars while the fighters walk in before a fight.
  Picture             Auto, Steady or Panel: how this menu is shown. Auto picks for your headset software.
  Load VR baseline    Press A twice: the VR-unfriendly effects off again (ambient occlusion, reflections,
                      bloom, motion blur, depth of field, film grain, colour fringes, VSync).
  Load best VR performance   Press A twice: the same plus lowest shadows and contact shadows off.
HUD
  HUD                 Fixed (stays in the room) or Follows head.
  Size, Left/right, Up/down, Distance   Where the health bars and timer sit.
MOD MENU
  Click volume        Off, Low, Medium, High.
  Size, Left/right, Up/down, Distance   Where this menu sits.
DEVELOPER
  Snapshot            Saves what both eyes see, 3 seconds later, to reframework\data\snapshots (for bug reports).


GAME SETTINGS
-------------
The mod turns these off when VR starts: ambient occlusion, screen space reflections, bloom, chromatic aberration,
film grain, depth of field, motion blur. It keeps TAA (anti-aliasing) on, because the game's skin, cloth and
shadow detail needs it in VR. You can turn effects back on in the game's options; Load VR baseline turns them off again.


PERFORMANCE TIPS
----------------
- SteamVR: Settings > Video > per-application settings for Street Fighter 6: set Throttling Behavior to
  "Fixed" or set the limit to your headset's refresh rate, not Auto.
- Resolution in the mod menu is the setting that matters most. The game's quality settings change little.
- The fight logic always runs at 60 frames a second, whatever your headset's rate.
- World Tour is heavy on the CPU in VR (every eye is drawn in full). On a fast PC (RTX 5090, Core Ultra 9)
  Metro City runs at about 45 frames a second at 72 Hz. Fights there still play at normal speed (Slow fights:
  Catch up). Set NPCs to Few in the game's Graphics options.


KNOWN ISSUES
------------
- Leaves on some stages (for example the cherry trees on Genbu Temple) shimmer between the eyes.
- Some background props (signs, cars) have low resolution textures; they are like that in the game.
- World Tour runs below the headset rate on many PCs (see the performance tips). Battle Hub is online, so it is blocked.
- The game's light shafts (sun rays through windows) are hidden in VR, because they were drawn differently in each eye.


REPORTING A PROBLEM
-------------------
Please include re2_framework_log.txt from the game folder (Steam: right-click Street Fighter 6, Manage,
Browse local files), your headset, and what you did. If VR does not start, the game shows a notice on the
monitor saying why.


CREDITS AND LICENCES
--------------------
Street Fighter 6 VR by scubasteve2365, MIT licence.
Built on REFramework by praydog (MIT): https://github.com/praydog/REFramework
Menu font: Barlow Semi Condensed by The Barlow Project Authors (SIL Open Font License 1.1).
OpenXR loader by the Khronos Group (Apache License 2.0).
See THIRD-PARTY-NOTICES.txt and the licences folder.
Street Fighter 6 is a trademark of Capcom. This mod is not made or endorsed by Capcom.
