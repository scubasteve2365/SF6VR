<p align="center"><img src="docs/SF6VR.png" alt="Street Fighter 6 VR cover art" width="600"></p>

# Street Fighter 6 VR

Play Street Fighter 6 offline in your VR headset: full 3D (both eyes drawn from the same moment), the HUD fixed in the room, and fights at the game's normal 60 frames a second while your headset runs at its own rate.

**[Download the latest release](https://github.com/scubasteve2365/SF6VR/releases/latest)** · [Support the mod](https://buymeacoffee.com/scubasteve2365)

> Tested on a Pimax through SteamVR. **Not yet tested on Quest 3 through Virtual Desktop**: it should work, but please report how it goes.

## What you need

- Street Fighter 6 on Steam (Windows).
- A PC VR headset with SteamVR (for example Pimax, Index, Vive) or a Quest with Virtual Desktop.
- A gamepad. Xbox pads are the reference. No motion controls.
- The Microsoft Visual C++ runtime (x64). The installer checks for it and offers the download.

## Offline only

The mod blocks the game's online features while it is installed. Capcom treats mods online as cheating. Uninstall the mod (run the installer, choose 2) before you play online.

## Install

1. Download `SF6VR_v1.0.3.zip` from the [releases page](https://github.com/scubasteve2365/SF6VR/releases/latest) and extract the whole zip anywhere.
2. Double-click `SF6VR_install.bat` and type `1`. It finds Street Fighter 6 through Steam, backs up any file it replaces, copies the mod's files and checks them.
3. Start SteamVR (Pimax and other SteamVR headsets) or Virtual Desktop (Quest) and wait until it is ready.
4. Launch Street Fighter 6 from Steam.

Windows Defender or your antivirus may flag `dinput8.dll` (all REFramework mods use that name) or `sf6vr_eyesize.exe` (a small helper the mod starts to ask your headset for its picture size). Only allow them if you downloaded the mod from this page.

**Uninstall:** run `SF6VR_install.bat` and type `2`. It removes the mod's files, puts back anything it replaced, and offers to put the game's graphics and window settings back.

## The mod menu

Open or close: hold both thumbsticks in for half a second, or press Insert. Move with the D-pad, change with D-pad left/right, select with A, close with B, switch tabs with LB / RB. Every change is saved at once.

| Tab | Settings |
|---|---|
| General | Recenter, Fighter size (30 to 400 %), Fight camera (Follow or Steady), Smooth motion, Outside fights, Slow fights |
| Graphics | Resolution, Screen filter, Screen shake, World Tour fights 30 FPS, Letterbox, Picture, Load VR baseline, Load best VR performance |
| HUD | Fixed or follows head, size and placement |
| Mod menu | Click volume, size and placement |
| Developer | Snapshot of both eyes for bug reports |

The full list with explanations is in `README.txt` inside the zip.

<p align="center">
  <img src="docs/menu_general.png" alt="General tab" width="380">
  <img src="docs/menu_graphics.png" alt="Graphics tab" width="380">
  <img src="docs/menu_hud.png" alt="HUD tab" width="380">
  <img src="docs/menu_modmenu.png" alt="Mod menu tab" width="380">
  <img src="docs/menu_developer.png" alt="Developer tab" width="380">
</p>

## Known issues

- Leaves on some stages (for example the cherry trees on Genbu Temple) shimmer between the eyes.
- Some background props have low resolution textures; they are like that in the game.
- World Tour runs below the headset rate on many PCs: it is heavy on the CPU in VR (about 45 frames a second in Metro City at 72 Hz on an RTX 5090 with a Core Ultra 9). Fights there still play at normal speed (General > Slow fights: Catch up). Set NPCs to Few in the game's Graphics options. Battle Hub is online, so it is blocked.
- The game's light shafts (sun rays through windows) are hidden in VR, because they were drawn differently in each eye.

## Reporting a problem

Open an issue with `re2_framework_log.txt` from the game folder, your headset, and what you did.

## Credits and licences

Street Fighter 6 VR by scubasteve2365, MIT licence.

Built on [REFramework](https://github.com/praydog/REFramework) by praydog (MIT). This repository is a fork of REFramework; its original README is in [README_REFramework.md](README_REFramework.md).

Menu font: Barlow Semi Condensed by The Barlow Project Authors (SIL Open Font License 1.1). OpenXR loader by the Khronos Group (Apache License 2.0).

Street Fighter 6 is a trademark of Capcom. This mod is not made or endorsed by Capcom.
