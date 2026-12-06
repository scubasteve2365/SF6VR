# SF6VR RE notes (RigB)

Game: Street Fighter 6, `StreetFighter6.exe` FileVersion 1.0.0.34, 632,956,832 bytes, sha256
`26095ad815bca8c58205814348315f132e74a74650c63fe1b2801c752643627c`, Steam build 25071972 (checked on RigB 2026-11-25).
Every finding below is on this build unless it says otherwise. Fresh start: nothing here comes from attempt 1.

## 2026-11-25: first look and the feasibility evening

### Game folder and settings (vanilla check)
- RigB folder `E:\SteamLibrary\steamapps\common\Street Fighter 6` was vanilla at the start: no `dinput8.dll`, no `reframework\`.
  Files as in the brief. Game settings live in the folder's own `config.ini` (on RigB `WindowMode=Borderless`, `MaxFramerate=120`,
  `VSync=False`, `UpscaleType=None`).
- Since then the lab added `dinput8.dll`, `openxr_loader.dll`, `re2_fw_config.txt`, `re2_framework_log.txt`, `reframework\`,
  `reframework_accessed_files.txt`, `reframework_loose_files.txt`, `ref_ui.ini`, `steam_appid.txt`. All lab files; remove them to go
  back to vanilla.

### Options menu (verified, screenshots `evidence\SF6VR\2026-11-25\1119*` to `1123*`)
- Tabs: General, Interface, Battle, Overworld, Audio, Language, Graphics.
- Graphics page: Basic Display Settings (Screen Shake for the Overworld camera, Subtitles, Subtitle Background Opacity), Screen Brightness,
  Quality preset, Output Display, Resolution (1280x720 to 3840x2160), Basic Graphic Settings, Detailed Graphics Settings,
  **Input Delay Reduction** (Off; "reduces the delay between making an input and that input being reflected on the screen").
- Basic Graphic Settings: Fighting Ground Background Object Density, Internal Resolution (slider, 5), Display Mode, **Maximum Frame Rate
  30 / 60 / 90 / 120**, Ambient Occlusion, Screen Space Reflections, Motion Blur, VSync, NPCs, Battle Hub Participants, Subsurface
  Scattering (Skin Effect), Antialiasing, Depth of Field Effect, Limit World Tour Battles to 30 FPS.
- Detailed Graphics Settings: Lighting, Texture, Mesh, Shadow, Shader, Effects, Sampling Quality, Bloom (quality levels).
- No upscaler in the menu (no DLSS, FSR or XeSS), as the brief found on disk.
- The frame rate help text says: "in Fighting Ground (FG), online battles, and the Game Center, the framerate is locked to 60 FPS.
  This setting affects all other parts of the game." Measured: title and menus run at the menu setting (120), fights at 60.
- Of the six VR-unfriendly effects: ambient occlusion, SSR, motion blur and bloom have menu options (bloom as quality levels;
  `config.ini` also has `BloomEnable`). No chromatic aberration or film grain option seen. Depth of field also has an option.
- Keyboard in menus: W/A/S/D move, F confirm, Esc back, Q/E change tabs, Tab Multi Menu, T and R on some screens. Arrow keys did
  nothing through the lab's key tool. The full rebindable list (Control Settings) is **not checked yet**.

### Modes and where the game goes online (verified, offline choice only)
- **Every launch asks "Confirming your CAPCOM ID"** with View Privacy Policy / Agree and play online / **Don't use CAPCOM ID and play
  offline**. Offline goes straight to the main menu, which then says "Currently offline. Log in for the latest information!".
- Once, on the vanilla game with no mod loaded, a dropped pad press left "Agree and play online" selected and it was confirmed. The game
  answered "Could not confirm link" (the VR Lab account has no CAPCOM ID) and offered the CAPCOM ID site, which opened in the Steam
  overlay browser and was closed. Nothing else happened. Since then the lab picks offline with checked steps.
- Offline: World Tour (selectable, not entered), Battle Hub tile selectable (it is the online lobby; not entered), Fighting Ground:
  Arcade, Practice (Training, Tutorials, Character Guides, Combo Trials), Versus (One on One, Team Battle), Special Match, Online.
  Multi Menu tiles CFN, Tournament, Servers, Room, Rewards, Shop and the rest ask "Cannot select while being offline. Log in?" (No is
  the default). Training's popup lists "Standby Matchmaking".
- Network while offline, in a Versus fight with the lab build: **no TCP connections** from the game process; 30 UDP sockets bound
  locally (0.0.0.0:56886 and 65116 to 65134, likely PlayFab Party and Steam networking), no remote ends (`netstat -ano`, read only).
- Data Collection & Analysis is "No, I Don't Agree" on the lab account.
- Not yet found: the code paths (Capcom ID login, PlayFab, HTTP) the mod will block. That is build 1 work.

### Lab tools (all in `games\SF6VR\tools`, lab only, never shipped)
- `sf6_probe.lua` (copied to `reframework\autorun` for tests): every 2 s logs presents, game ticks (UpdateBehavior), DeltaTime sum,
  MaxFps, FramerateSetting, VSync, GlobalSpeed, Scene TimeScale, entry counts, and the fight clock; commands in
  `reframework\data\sf6probe_cmd.txt` (`maxfps`, `speed`, `dump`). Drives itself from BeginRendering, because `re.on_frame` stops
  when REFramework's present hook re-hooks.
- `speed_steps.py`, `stereo_check.py`, `small.py`, `ps.sh`, `keys.sh`; `to_game.py --vr --versus` drives the pad into a Versus fight
  (keys do not reach the game while REFramework's VR runs, the pad does; pad presses need a 1.5 s lead-in and a 250 ms hold).

### The fight clock (gBattle, found by the probe's dump)
- Static class `gBattle` holds the battle objects. `gBattle.Round` (app.BattleRound): `play_timer` (seconds left) and `play_timer_ms`
  (frames within the second, 60 per second). `gBattle.Chronos` (app.BattleChronos): `DeltaTime` 1.0 per tick in a fight, 0.0333
  during the KO slow motion. `gBattle.Game` (nBattle.sGame): `fight_st` 3 ready, 4 fighting, 5 and 6 KO and round end, 7 match end;
  `stage_timer`. Others seen: Setting (GameMode 3 in Versus, IsOnline false), Rollback, System (_IsPause), Judge, Camera.
- Fight frames per second = drop of (play_timer x 60 + play_timer_ms) per real second.

### Game speed: time scale does not work (flat, REFramework nightly 01451, Versus vs CPU level 4, Metro City Downtown)
| MaxFps | GlobalSpeed | Game ticks/s | Fight frames/s | Speed |
|---|---|---|---|---|
| 60 (game's lock) | 1.0 | 60.0 | 60.0 | 1.00 |
| 120 | 1.0 | 119.9 | 119.9 | 2.00 |
| 120 | 0.5 | 119.9 | 119.9 | 2.00 |
| 72 | 0.833 | 73.2 | 73.2 | 1.22 |

The fight advances one fight frame per engine tick whatever the time scale (DeltaTime halves, the fight does not). Time scale is ruled
out, as the brief expected. Log: `evidence\SF6VR\2026-11-25\log_pacing_run.txt` is the VR run; the flat run's lines are in this
section only.

### praydog's stereo on SF6 (nightly 01451, commit 22c713ce, the control)
- Mainline renders the right eye by running the render chain again inside EndRendering, without a game tick (VR.cpp
  `on_end_rendering`). In VR at the title: 120 renders and 60 game ticks a second; in a fight: 60 ticks, 60 stereo pairs.
  So **both eyes come from one game tick by design**, and the headset gets 60 pairs a second, not 72.
- SF6-specific mainline code: `ForceFPS` (MaxFps 600) and asynchronous rendering are skipped for SF6, and delay render is forced
  on ("or left eye gets stuck").
- **Eye size bug**: the game's back buffer stays at the window size (1920x1080 borderless on the 1920x1080 virtual display), and
  REFramework's "Backbuffer size inconsistency" fix fires thousands of times a second (a 423 MB log in about 4 minutes, 1.6 million
  lines in 2 minutes). The eye images are 1920x1080, not the headset's 3432x2984. `WindowMode=Windowed` made it worse (800x600).
  Must be fixed in build 1 (standards "Render exactly the eye size"). RigB `config.ini` is back to Borderless.
- REFramework's desktop menu: in VR it sometimes starts open and then takes every key; the lab config now has
  `REFrameworkConfig_RememberMenuState=true`, `MenuOpen=false`.
- RigB's fake headset does not hold the game to 72: at the title (MaxFps 120) the game ran about 98 stereo pairs a second.

### Tick pacing (lab build on branch `feasibility` of the SF6VR repo, `src\mods\vr\SF6Lab.hpp`)
- After each tick's normal pair, a pacing credit (headset rate / 60 per tick) decides whether one more pair is rendered from the same
  tick: the left eye of the extra pair runs the render pass with a fresh head pose and xrWaitFrame, and its EndRendering renders the
  right eye the same way praydog does. The mod caps stereo pairs at the headset rate itself (deadline cap). Lab commands in
  `reframework\data\sf6vr_cmd.txt`: `pace <hz>`, `maxfps <f>`, `snap`.
- Each eye records the game tick its render started from (taken at BeginRendering on the main thread; the copy happens later at present,
  on the render thread). Counted per 5 s as "pairs with eyes from different ticks".

Results, VR, RigB fake headset 72 Hz, session state 5, Versus fight, eye images 1920x1080 or 800x600 (see the eye size bug):

| Run | Game MaxFps | Pace | Stereo pairs/s | Extra pairs/s | Game ticks/s | Fight frames/s | Pairs with eyes from different ticks | Cap wait per pair |
|---|---|---|---|---|---|---|---|---|
| Control (no pacing) | 60 | off | 60.0 | 0 | 60.0 | 60.0 | 0 | 0 |
| Pacing, game lock kept | 60 | 72 | 69.4 | 10.0 | 59.4 | 59.5 | 0 | 0.9 ms |
| **Pacing, MaxFps 72** | 72 | 72 | **72.0** | **12.0** | **60.0** | **60.0** | **0** | 6.7 ms |
| Pacing, MaxFps 600 | 600 | 72 | 72.0 | 10.4 | 61.6 | **0 (fight clock froze)** | 0 | 7.1 ms |
| No pacing, MaxFps 600 | 600 | off | 100 | 0 | 100 | **0 (froze)** | 0 | 0 |

- **Result: fights at normal speed at 72 Hz work with tick pacing and MaxFps 72**: 72 stereo pairs, exactly 60 game ticks and 60.00 fight
  frames a second, both eyes from one tick in every pair (0 of about 1,080 pairs per 15 s).
- Unlocking the game fully (MaxFps 600) in VR freezes the fight clock (fight_st stays 4, play_timer stops, no pause flag set); setting
  MaxFps back to 60 resumes it at once. Flat at MaxFps 120 it did not freeze. Cause not found; the mod keeps MaxFps at the headset rate.
- An earlier accounting bug (the extra pair's own right eye took credit again) gave 61.6 ticks; fixed, then 60.0.
- Snapshots (both eyes, PNG, game tick in the log): `evidence\SF6VR\2026-11-25\snapshots\snap_1795626020_*` (control, tick 64301 both),
  `snap_1795626041_*` (pacing, tick 65588 both), `snap_1795626517_*` and `snap_1795626537_*` (windowed, 800x600). Stereo by script
  (`stereo_check.py`): vertical offset 0.05 px mean, max 1 px; horizontal parallax all toward the left in the right eye, -4 to -60 px,
  bigger for near objects. Side by side: `evidence\SF6VR\keep\SF6VR_feasibility_both_eyes.jpg`.
- Not verified: input latency with pacing (input is still read once per tick, the extra pair only re-shows the tick with a new head pose),
  a real headset's pacing, Training mode (the runs were Versus vs CPU because the menu path landed there; same 60 fps lock), World Tour.

### Seen in passing
- The game's HUD in VR is drawn into the 3D view: health bars appear skewed in the eye images. HUD capture to a panel is build 1 work.
- Pragmata VR's `RE_NOTES.md` mentions an `eyes_same` switch "as SF6VR's" and "SF6VR found the same on the same engine". Those are
  attempt 1 references inside Pragmata's notes; not followed.

## 2026-11-26 (UTC; evening of 11-25 Eastern): build 1 work, branch `build1`

### Eye size (fixed, verified)
- SF6 sizes its swap chain from its own config, not from the window REFramework enlarges. In Borderless it never resizes
  (WM_SIZE ignored). In Windowed (`WindowMode=Normal`) it creates the swap chain at `NormalWindowResolution` (default (0,0) gives 800x600).
- Hooking ResizeBuffers alone to the eye size gives the right buffer but the game draws at its own size in the top-left corner
  (seen in `evidence\SF6VR6-11-25\snapshots\snap_1795652473_left.png`). Do not rely on it alone.
- Fix (commit af01e92e): at the very start of REFramework's startup thread (`src\SF6Startup.hpp`, before the game reads config.ini) the mod
  sets `WindowMode=Normal` (first original kept in `reframework\data\sf6vr_original_windowmode.txt`) and `NormalWindowResolution` = the eye
  size, asked from the runtime with a throwaway OpenXR instance (recommended size x `VR_OpenXRResolutionScale`). Log line
  `[SF6VR] WINDOWMODE ... EYESIZE NormalWindowResolution (0,0) -> (3431,2983) (4200x3652 recommended, Resolution 0.817)`.
  From a vanilla config, first launch: back buffer 3431x2983, full picture in both eyes, no inconsistency log lines.

### Pacing in the mod (verified)
- Pacing follows the runtime's display period (highest rate kept, 1/2, 2/3, 1/3 reports treated as smoothing), sets the game's MaxFps to it.
  Log `[SF6VR] PACING ...` and `[SF6VR] SPEED ...` every 5 s.
- Versus fight, full eye size: 72 Hz: 72.0 pairs, 60.0 ticks, 60.00 fight frames a second, cap wait 6.7 ms per pair.
  90 Hz (fake headset set with `tools\nullhz.py 90`, put back to 72 after): 90.0 pairs, 60.0 ticks, 60.00 fight frames, cap wait about 2 ms per pair.

### OPEN: some stereo pairs show two different moments
- 90 Hz, five snapshot pairs: four matched, `snap_1795653885` and `snap_1795653928` show the fighters at different poses in the two eyes
  (`evidence\SF6VR\keep\pose90.jpg`, `SF6VR_build1_90hz_fight.jpg`), although the tick check logged the same tick for both eyes
  and 0 mismatched pairs. So the tick check is not reading what each eye really shows (the game renders on its own thread with delay
  render on; the eye's parity and tick are read at present). Next: write the game tick into the eye image itself (a pixel stamp) and read it
  back from snapshots; test pacing off vs on, 72 vs 90, praydog's nightly as control.
- Follow-up the same evening: an event trace (lab command `trace`) showed every present following its own BeginRendering in order with the
  right tick, so the tick check itself is sound; the game's next tick (UpdateBehavior) does start while the render thread still draws the
  previous right eye. Added render sync (before each tick, wait until every eye started has been presented; 50 ms cap; lab `syncrender 0/1`):
  at 72 Hz about 13 to 160 ms waited per second, 72 pairs still held, no timeouts.
- Snapshot series in a Versus fight, crops in `evidence\SF6VR\keep\pose_on.jpg`, `pose_off.jpg` (72 Hz) and `pose_on90.jpg`,
  `pose_off90.jpg` (90 Hz): 32 pairs, sync on and off, no visible mismatch. The 2 mismatched pairs of the earlier 90 Hz run are **not
  reproduced**; cause not proven. Render sync stays on as a precaution. Not verified in a real headset. `tools\pose_check.py` (patch
  matching) is too noisy to judge alone (5 to 17 percent unmatched on good pairs because of particles).
- Lab driving note: pressing A during the splash once left the game on a black screen for the whole launch (eye images all 0); a relaunch
  without early presses was fine.


## 2026-11-26: build 1 follow-ups on RigB (Steve had not run build 1 on RigA yet; RigA had no SF6 log)
- Multi Menu, Profile tile, "Cannot select while being offline. Log in?" answered Yes: the mod blocked
  `app.LoginManager.StartContext` again (block 2) and took the offline path; the game stayed offline with 0 TCP connections.
- World Tour (intro gym with the lab account's avatar), 72 Hz: SPEED 1.000, 72.0 pairs a second; heavier than a fight (pair interval max
  22 to 34 ms, 2 to 6 late pairs per 5 s, cap wait 1.9 to 2.7 ms per pair at RigB's Medium settings).
- GPU timing in the PERF line (`src\modsr\SF6GpuTime.hpp`, commit after b0c3a2a0): timestamp on the game's queue at each eye's present,
  interval between right-eye timestamps. 72 Hz fight: 13.89 ms average, 27 ms maximum (capped run, so it equals the pair interval; it
  includes GPU idle when not GPU-bound).
- Evidence cleaned (CLEANUP_LOG.md 2026-11-26). Cited snapshot pairs now in `evidence\SF6VR6-11-25\snapshots`.


## 2026-11-26: Steve's build 1 report and build 2
- Steve (RigA, Pimax on SteamVR "lighthouse", 72 Hz, about 1.5 minutes): "a really small screen in my upper left far periphery ...
  glued to headset position". Log `evidence\SF6VR\2026-11-26\riga_20261126_135717_re2_framework_log.txt`: `EYESIZE no
  NormalWindowResolution line`, eye size 4848x4216 (100%), back buffer stayed 1920x1080 (36 nudge lines). Online block worked, SPEED 1.000,
  72.0 pairs, cap wait 2 to 8 ms per pair at the 1920x1080 picture. fpsVR files fetched to `evidence\SF6VR\2026-11-26\fpsvr`.
- Cause: (1) his config.ini had no NormalWindowResolution line, so the mod changed nothing; (2) a race: the mod's startup thread asks the
  runtime for the eye size (slow while SteamVR starts) and the game reads config.ini about a second after start. When the game wins, it draws
  at its own size and the copy into the eye leaves a small picture top-left. Reproduced on RigB with the lab switch SF6VR_LAB_SKIP_EYESIZE
  (`evidence\SF6VR\keep\skip_left.jpg`).
- Tried and dropped: a CreateFileW hook to hold the game's read (the game's opens of config.ini never went through it: 0 seen); setting
  RenderConfig.set_NormalWindowResolution / set_WindowMode at run time (no resize follows).
- Build 2 (dinput8 sha256 755dc89d..., commit after b0c3a2a0 on `build1`): the line is added when missing; the eye size of the last VR start
  (`reframework\data\sf6vr_eyesize.txt`) is written at once, then the runtime is asked and the file updated; if the game still asked
  ResizeBuffers for another size, the menu opens with a red "restart the game once" notice (`evidence\SF6VR\keep\menu_notice.jpg`).
  RigB: start without line or cache, start from the cache, forced lost race: all as expected. Handed to RigA 2026-11-26 (deployed).


## 2026-11-27: build 2 would not start on RigA; build 3
- Steve: Steam showed SF6 running, no window ever appeared, twice (after RigB's leftover SF6 CrashReport.exe was closed; that reporter had
  kept Steam's family copy busy since a lab stop on 2026-11-26 14:02).
- Evidence: RigA's newest REFramework log was still the 2026-11-26 run (`evidence\SF6VR\2026-11-27\riga_20261127_094844_re2_framework_log.txt`),
  and RigA's config.ini had no NormalWindowResolution line (`riga_20261127_104502_config.ini`): build 2's startup code stopped before
  it wrote config.ini and before REFramework created its log. The step between is the OpenXR runtime query on the startup thread (loads
  the OpenXR loader and SteamVR's runtime while the game is starting). Not proven which call hung (no dump), but it is the only step there.
- Build 3 (dinput8 sha256 ad9e851c..., handed to RigA 2026-11-27, deployed, not tested on RigB because RigB was busy with AI Limit and
  Steve held the family copy): no OpenXR call at startup. The eye size comes from the last VR start; once OpenXR runs, VR.cpp saves it
  (`reframework\data\sf6vr_eyesize.txt`) and writes NormalWindowResolution into config.ini for the next start. First start: restart notice.

- Build 3 on RigA: first start small picture with the restart notice (log 11:14), second start full 4848x4216 (log
  `riga_20261127_121212_re2_framework_log.txt`): SPEED 0.96 to 1.00, 0 mixed-tick pairs, render sync wait 170 to 590 ms a second and
  cap wait 0 to 3 ms per pair, 5 to 7 late pairs in some 5 s windows: close to the GPU limit at 4848x4216 per eye.
- Steve (second start): "pretty good for a first run"; picture offset to the right and down even after recentering (SteamVR and menu);
  fighters not solid in motion (fine when still). Asked for a snapshot button.
- Build 4 (dinput8 sha256 f826c029..., deployed 2026-11-27): Snapshot row (GENERAL tab, third row) closes the menu, 3 s later saves both
  eyes as PNG and JPG in `reframework\data\snapshots` (`[SF6VR] SNAPSHOT saved ...` lines name the files; fetch with
  `lab.py SF6VR riga_files game reframework\data\snapshots\<name>.jpg`). EYEVIEW lines log each eye's FOV and offset at VR start
  (RigB fake headset: +-45 deg both ways, 31.5 mm each side).
- Lab note: the game rewrites config.ini on exit with its own NormalWindowResolution; the mod's eye size cache covers that.

- Steve's build 4 snapshots (`evidence\SF6VR\2026-11-27\riga_*_snap_*`, montage `steve_snaps_b4.jpg`) were taken in a run where SteamVR's
  recommended size had changed (eyes 4280x3724, game picture 4848x4216 from the cache): the forced ResizeBuffers cut the picture right and
  bottom, which looked like an offset right and down and clipping. Pimax view (EYEVIEW): left eye -47.56/+43.56, up/down +-41.56 deg, IPD 64 mm.
- Build 5 (dinput8 sha256 8c06f851..., deployed 2026-11-27): no forced swap chain size; when the picture is not the eye size it is
  stretched to the eye (sprite batch into an eye-size texture). RigB: 3000x2608 picture stretched to 3431x2983, whole and centered
  (`evidence\SF6VR\keep\stretch_left.jpg`). Note: this RigB test ran while Steve was starting SF6 on RigA; closed at once.
- Open: smooth motion at 72 Hz (60 ticks: some moments shown twice; Pimax can't do 120); HUD tilting with head movement (praydog's world
  UI plane tied to the game camera); asked Steve whether his Pimax has 60 Hz.


## 2026-11-27: fractional battle step test (Steve: run the fight at the headset's tick rate; Pimax has no 60 or 120 Hz)
- app.BattleChronos (gBattle.Chronos) has `DeltaTime` (1.0 per tick, 0.0333 in the KO slow motion), `UpdateDelta()`, `SetDelta(int, float)`,
  `GetDelta(int)`, `RequestSlow(uint, uint)`, `UpdateSlow()`, `SetSlowNormal()` and the World (super freeze) methods.
- Test 1 (lab probe `bdt`, RigB, Training, 72 ticks a second, pacing off): writing DeltaTime = 0.8333 before each tick (UpdateBehavior pre)
  does nothing: a dump read DeltaTime 1.0 again, so the game recomputes it inside the tick (UpdateDelta). stage_timer advanced 72 a second
  either way (it counts ticks, not fight frames).
- Test 2 prepared, not measured: the probe's `bdt2` sets DeltaTime and SetDelta(0/1) right after UpdateDelta. The launch for it crashed
  while loading a Versus fight before the command was sent: access violation in StreetFighter6.exe at exe+0x6F4F100 (thread 28728),
  dump and log in `evidence\SF6VR\2026-11-27\crash_1406`. Probe hooks were not active yet; cause not known (build 5, pacing on).

- Try 2 (2026-11-27 afternoon, RigB, Training via the main menu's X = Training Mode shortcut, which is a dependable path): the fighters'
  logic is fixed point per frame: nBattle.cWork (base of nBattle.cPlayer, gBattle.Player.mcPlayer[]) holds `pos`, `pos_old`, `speed`,
  `alpha` as via.Sfix3 (via.sfix = 32-bit fixed point: get_Raw, get_I, get_F); hit stun, timers and windows are SByte/Int16 frame counts.
  Walk tests with snapshots were too coarse (walk start delay, the fighters met within 1.1 s), and reading pos.x from Lua returned a
  constant (the value type copy is not read correctly that way). The fractional step is therefore NOT measured. Strong hint against it:
  everything the fight simulates is whole frames and fixed point, so a 0.833 step most likely only changes effects and the KO slow motion
  (which can simply hold frames).


## In-between frames (Steve chose 2026-11-27): feasibility plan, branch `interp` (built, not run)
Idea: on the headset frames between two fight ticks, draw the fighters with their joints blended between the last two ticks (positions
and rotations), so motion is even at 72 Hz while the fight logic stays at 60. Costs about one tick (16.7 ms) of display delay.
Question 1 (the gate): does a render pass with no game tick (our extra pair, the chain WaitRendering..EndRendering) read the fighters'
joint world matrices at render time, or were the skinning matrices already prepared in the tick? Lab build `interp` (`src\mods\vr\SF6Interp.hpp`):
1. `fighters`: findComponents(via.motion.Motion), log objects with 50+ joints, keep the two biggest as the fighters.
2. `lift 0.3`: on extra pairs only, joint world matrices +0.3 m in Y (saved and restored around the pair).
3. `snapextra`: snapshot both eyes of the next extra pair. Fighters 30 cm up in that picture = question 1 answered yes.
Run in Training at 72 Hz (pacing on). If yes: question 2, blend prev/current tick matrices on every pair by display time. If no: find where
skinning is prepared (UpdateMotion / LateUpdateBehavior / PrepareRendering) and whether that step can be re-run for the extra pair.

- Gate test, 2026-11-27 15:40 to 16:15 (RigB), not completed:
  - On SF6 in the universal build the raw RETransform joint array reads 0 joints for every motion object (44 objects in a Versus stage,
    6 at the title); the probe now uses the managed via.Transform API (get_Joints, get/set_Position).
  - Two runs got into the stage but a large black panel (a game UI plane drawn black) covered the fighters and did not go away with A, B
    or Start; in an earlier run the same panel went away with A. The extra-pair snapshot with the first probe showed no change, but the
    lift moved nothing (0 joints kept), so it says nothing.
  - One run went to SteamVR's dashboard (session state 4) mid-drive and the game ignored the pad until `vrcmd --hidedashboard`.
  - Stopped after about four launches without an answer (lab rule). Staging folder back to build 5 (rebuild of commit 6a76bab5, sha256
    99ea996b...; RigA has the original 8c06f851...).

- Later the same evening: the black panel is the GUI object `fade` (SF6's fade to black; praydog's VR turns screen GUIs into a world plane
  and his keep-as-is list has other games' fade names but not SF6's). Lab `hidegui fade` removes it. Behind it the Training room was
  empty: gBattle.Game fight_st 0, stage_timer 0, the battle never started, A/B/Start did nothing. Same with a fresh build 5 (not caused by
  the interp probe). GUI objects drawn there include LoadingUI, InputGuide, SaveUI, ConnectingUI, the BattleHud_* set and BattleAnnounceHud_*.
  The X = Training Mode shortcut now goes straight to the Training room (characters remembered) and stalls there; it worked once at 14:3x.
- Next: run the bone test at Character Select (3D fighters animate there, no battle needed), reached through Fighting Ground > Versus;
  find why Training stalls (a hidden prompt behind `fade`?). Also for build 6: add SF6's `fade` to the GUIs left as screen overlays.


## 2026-11-27: Character Select bone test (gate question 1), RigB, interp build with the fade fix
- Path that works: title A, main menu right x3, A (Fighting Ground), A x7 (popups, Versus, One on One, players, stage) -> Character Select with
  the 3D fighters animating. The SteamVR dashboard kept taking focus (state 4); `vrcmd --hidedashboard` before every press fixed it.
- `fighters`: 13 motion objects (joint counts 580, 347, 277 x4, 227, ...), all 13 kept. `lift` moves each object's via.Transform position
  up (set_Position) just before the extra pair and puts it back after.
- Result: extra-pair snapshots with lift 0 and lift 1.0 m look the same (`evidence\SF6VR\2026-11-27\interp\snap_1795814491_left.png`,
  `snap_1795814495_left.png`; also 0.3 m: `snap_1795814462` normal vs `snap_1795814469` extra). So moving objects before our extra pass does
  not change what it draws: the pass draws scene data prepared in the tick (most likely at LockScene / PrepareRendering), not live
  transforms. Caveat: the lift has no log line of its own, so "the move did not happen" is not fully ruled out.
- Consequence for in-between frames: blending the fighters' bones for the extra frames needs the render data rebuilt for that pass
  (re-run the preparation step, e.g. include PrepareRendering / LockScene in the extra chain) or the blend done in the tick's own motion
  step with the extra pass removed. Both are deeper engine work; not tried.


## 2026-11-28 (RigB evening 11-27): fights stalling = 144 Hz fake headset; option 2 feasibility (exe 1.0.0.34, Steam build 25071972)
- **Fight stall cause:** RigB's null driver had been set back to 144 Hz (the lab default in TESTING.md). The mod paced to 144 and forced
  MaxFps 144; at that rate the fight never started (fight_st 0, stage_timer 0) and menus ran 63 ticks a second. Same family as the earlier
  "MaxFps 600 freezes the fight clock". With the null driver at 72 fights start. **Build 6 must cap the game's MaxFps (and pacing) so a
  120 or 144 Hz headset cannot freeze fights** (not yet decided how: cap at 90, or pace extra pairs above it).
- **Lab recipe for 72 Hz on RigB:** the virtual display (`\.\DISPLAY9`, Virtual Display Driver) offers only 30/60/90/120/144/165/244 Hz.
  Null driver 72 on the 144 Hz display gives 48 pairs a second (every third vblank), fights at 40 frames a second (looks like a GPU
  limit but is not: 0.5 resolution gave the same 48.0). Per-app `throttling 1` did not change what OpenXR reports (144). What works:
  null driver 144 and the mod's lab commands `pace 72` + `maxfps 72` (sf6vr_cmd.txt) right after `PACING game logic`: 60.0 ticks,
  72.0 pairs, 60.00 fight frames/s. `pace 0` with MaxFps 72 = 72 game ticks a second. Tools: `tools\nullhz.py`, `tools\vddhz.py`.
- **Per-tick fight update found** (lab probe `hookcount` + `hcreport`, Versus fight): `app.BattleFlow.Update` and its
  `UpdateFrameBegin/Main/MidMain/End/Term`, `app.BattleChronos.UpdateDelta/UpdateWorld/UpdateSlow/UpdateSystemStop`,
  `app.FBattleMediator.PostUpdate/LockNotify/UnlockNotify/UpdateGameInfo`, `nBattle.sGame.prepare_rule/beforeRunAction/updateRunAction/
  hit_check/check_finish` all run once per fight frame (about 59/s with the hooks on). Not verified live: which one is the top caller.
- **Hold test:** 72 game ticks a second (pace 0, MaxFps 72) and probe `hold app.BattleFlow.Update 6` (skip the call on every 6th tick):
  **fight frames 60.00/s, round timer real time, 72 pairs a second**, no glitches seen. Without the hold: 72 fight frames/s (fast).
- **On a held tick the fighters repeat the last frame exactly** (`mtrace`: root x and joint 30 world position identical to the previous
  tick, every 6th tick). Fighters: `esf021v00` (151 joints) and `esf002v00` (148 joints) in this match (Luke vs Jamie).
- **Bone writes inside the tick render:** writing joint local positions in `UpdateMotion` (post) shows in the picture: with the fight
  frozen (`hold ... 1`) and the first two joints raised 0.6 m both fighters render raised (`evidence\SF6VR\keep\frozen.jpg`
  vs `frozen_lift.jpg`). So option 2's in-between pose is feasible without touching the render chain.
- Half-step extrapolation on held ticks (Lua, per joint: pos + (pos - prev) * 0.5, rotation nlerp the same way): runs, 72 pairs held,
  about 1 ms per tick in Lua for both fighters (C++ will be far less). Not yet judged visually; root GameObject position not yet blended.
- Open for option 2: blend the root position too; fight camera also moves only on fight frames (check it judders on held ticks and blend
  it the same way); 90 Hz pattern (hold 1 in 3); whether to place every tick at its exact time (fractional extrapolation on every tick)
  or only fill held ticks; cloth/hair physics on held ticks.

- **Build 6 (smooth motion in the mod, C++)**, RigB 2026-11-27 21:20: 144 Hz (build 1 pacing, MaxFps capped 90): fights start, 36 ticks /
  72 pairs (GPU bound at full eye size). Lab `fakehz 72`: SMOOTH on, 72.0 ticks, 60.0 updates run + 12.0 held, fight frames 60.00/s, 24
  poses/s at 0.011 ms. `fakehz 90` and `120`: GPU gives 72 ticks, fight still 60.0 (real-time credit). `smooth 0`: back to 59.3 ticks +
  12 extra pairs. Mid-fight snapshots with poses on look normal (`evidence\SF6VR6-11-28\smooth\sheet2.jpg`). Handed to RigA as build 6.

## 2026-11-28 build 7 (smooth motion at each tick's real time)
- Steve's build 6 run (RigA, Pimax Dream Air 72 Hz, RTX 5090, 22:40-22:46): 72.0 pairs/s, SMOOTH 60.0 run / 12.0 held, mod waits 0 ms;
  fpsVR 26,809 frames, 0 dropped, 3% reprojected, GPU avg 10.0 ms, CPU avg 16.0 ms (fpsVR spans both eye renders). Fighters still looked
  disconnected while the stage looked smooth. Cause (analysis, not measured): build 6 showed real fight frames on the 5 normal ticks at
  up to 0.67 frame (11 ms) timing error; only the held tick was fixed.
- Build 7: every tick poses the fighters at the tick's real time, t = 1 + credit fraction along prev -> cur (Predict) or t = fraction
  (Blend, one fight frame late). Menu Smooth motion Off / Predict / Blend; lab `smoothmode 1/2`. RigB fakehz 72: Predict 136 poses/s,
  Blend 144/s, 0.017 ms each, 60.0 fight frames, 72.0 pairs; snapshots normal (`evidence\SF6VR\keep\b7_sheet.jpg`).
  dinput8 sha256 70008669..., mod branch build6 commit f14d85bc. Handed to RigA (deployed).

## 2026-11-28 ~00:00: right eye draws the fighters from another tick (Steve's "eye swim", build 7 report)
- Steve (RigA, build 7): neither Predict nor Blend fixed the fighters; it feels like the eyes desync, fighters only. Also: the pre-fight
  fighter intro windows (2-3 s) show it, and the main menu (World Tour / Fighting Ground) is all black except the HUD. His log: 72.0 held,
  SMOOTH 60/12, fpsVR CPU 16 ms flat.
- Block match of snapshot pairs (`tools\eye_blocks.py`, DY=30): fight frozen (`hold app.BattleFlow.Update 1`): fighter blocks dx -30/-32,
  dy 0 (match). Fight moving: fighter blocks dx -48..-52 and dy up to 30 px while the background is dy 0. Same with smooth off (since build 1).
- **Decisive test** (probe `interp 3`: fight frozen, fighters' first two joints raised 0.6 m on every other tick only): in every snapshot
  pair except a few, one eye shows them raised and the other not (`evidence\SF6VR\keep\alt_base_sheet.jpg`, `tools\vest_y.py`).
  **The right eye's pass draws the fighters' skinned pose from a different game tick than the left eye.** Not yet known which eye is stale.
- Right-eye chain (praydog's synchronized pass, after removals, 11 steps): BeginRendering, RenderGUI, RenderLandscape, UploadEffect,
  UpdatePrimitiveGUI, UpdatePrimitive, EndUpdatePrimitive, EndUpdatePrimitiveGUI, GUIPostPrimitiveRender, UpdateMame, EndRendering.
  Whole tick (61 steps) logged as `RIGHTEYE whole tick` in the log.
- Tried, no change (lab `chainpre <step>` before the pass, `chainpos 1` = right after BeginRendering): RenderDynamics (both positions),
  UpdateJointExpression (both), PrepareRendering, BeforeLockSceneRendering (both), LockScene (both). Skipping UpdatePrimitive /
  UploadEffect / RenderLandscape from the pass: inconclusive (fight ended). About 4 launches without a fix: stop and check references.

## 2026-11-28 morning: which eye is stale, and fix attempts (RigB, lab build on mod branch build6)
- Lab `altlift 1` (C++, SF6Smooth): raise the fighters' first two joints 0.6 m on even game ticks only, fight frozen; snapshots carry the
  game tick of each eye. 8 of 8 pairs: **left eye = current tick, right eye = previous tick** (`alt\who_sheet.jpg`, `who2_sheet.jpg`).
  `altlift 2` (move the whole fighter object, transform position) gives the same: so the right eye's pass draws the previous tick's
  copy of every moving object, not only skinning. Detector: `tools\feet_y.py` (Jamie's feet height per eye).
- Tried, no fix (0-1 of 4 pairs matching, same as baseline): re-run PrepareRendering after BeginRendering; BeforeLockSceneRendering +
  UpdateJointExpression + LockScene + PrepareRendering after BeginRendering; `redirty 1/2` (write the fighters back unchanged before the right
  eye) with and without LockScene before/after BeginRendering.
- **An extra BeginRendering before the right eye's pass makes both eyes match (4 of 4)**, but it costs badly (14 ticks/s with pacing) and
  hung the game in smooth mode. Calling EndRendering too hung the game at once.
- Renderer frame counter: `via.render.Renderer.get_RenderFrame` value lives at renderer + 0x2378 (one offset, verified over 20 frames).
  Stepping it back or forward by one before the right eye crashed the game both times (dumps `evidence\SF6VR\2026-11-28\crash_rfdec\`).
- praydog's Alternate Frame Rendering (`VR_AlternateFrameRendering=true`): 144 ticks, 72 pairs, GPU fine on RigB, but at MaxFps 144 the
  game stops calling app.BattleFlow.Update (fight frozen), even with smooth motion's 60/s hold. Config put back to false.
- Calling the game's own BeginRendering (bypassing REFramework's callbacks, lab `chainpre !BeginRendering`) before the right eye: game hung.
- praydog forces `via.render.Renderer.set_DelayRenderEnable(true)` on SF6 ("left eye gets stuck" otherwise). Lab `delayrender 0` live:
  ran (56 ticks), but the right eye was still one tick old in 2-3 of 4 pairs (`alt\dr_off*`). Not the fix (not tested from launch).
- `delayrender 0` sent at the main menu (before the fight loads): 2/4 and 3/4 pairs matching (baseline 0-1/4), 45 ticks a second. Partial,
  costly; not a fix as is.

## 2026-11-28 Fable pass (Steve approved one): `FABLE_SCENE_BUFFER.md`, tested on RigB
- Fable: BeginRendering entry 0x14b447cc0 is plain code; Renderer::BeginRendering 0x14835b9b0 runs RenderLayer::update() (vtable 15) on all
  layers in a parallel-for, then draw(); no single flipped index. Renderer singleton RVA 0x118F0B98: +0x2378 RenderFrame, +0x27e8 two frame
  contexts, +0x28f8 = ctx[RenderFrame & 1]. G2 singleton RVA 0x118F0B60: +0x180 = (+0x1d ? +0x178 : +0x170).
- Test (a) `layerupd 1/2`: RenderLayer::update() on every via.render.layer.Scene before the right eye's pass or right after its
  BeginRendering: no cost, no change (0/4 pairs matching, `alt\lu*`).
- Test (b) `g2log`: G2 +0x1d stays 1 on every render (not alternating). `g2flip 1` for the right eye: 0/4 matching, 45 ticks/s. Not it.
- Open: the right eye's frame context ctx[RenderFrame & 1] is the other one (RenderFrame steps at the end of each render on the render
  thread), so the right eye probably reads the context filled at the previous tick. Unproven.

## 2026-11-28 Fable pass 2 (`FABLE_SCENE_BUFFER.md` "Second static pass"), tested on RigB
- Fable: the per-mesh matrix copy is in via.render.EntityRenderer's jobs, registered from its protected constructor (0x15a88a4b0), not
  readable. RenderLayer::draw's ctx is a per-worker RenderContext, not the +0x27e8 ring. LockScene is a no-op unless the scene dirty
  list is non-zero. RenderFrame crash explained (resource release stamps vs GPU-completed counter +0x237c): never touch +0x2378/+0x237c.
- Direction check (`altlift 4`: whole fighter lifted on ticks divisible by 3, `tools\dir_check.py`): right eye = previous tick in 13 of 16
  pairs; the others fit "same" or "next" only once each (noise or a race). Left eye matched its own tick in every pair.
- Bisection, each before the right eye's pass, none fixed it (right eye still previous): `bisect 2` (EntityRenderer 0x14847db70 + wait
  job ER+0x9b0), `bisect 3` (the nine begin-frame calls as one block), `chainpre UpdateMotion`, `chainpre UpdateMotionFrame`,
  `layerupd 11/12` (RenderLayer::update on every layer under the root). No crashes. Step 4 (per-camera pre-render loop) not tried
  (argument shapes uncertain). About 45 ticks a second in these lab runs (lift and pacing on), not a fix cost.

## 2026-11-28 midday: EntityRenderer jobs read (Opus helper, `OPUS_ENTITY_JOBS.md`), run-time follow-up
- Live read (`jobdump`, read only): job structs keep their function at +0x28. ER jobs: +0xf0 exe+847b600, +0x2b0 exe+847b5f0,
  +0x9b0 exe+847dbc0, +0xb70 exe+847dd50: all in readable code. Opus: none of them copies matrices; mesh data is submitted by the cull
  job R+0x39c0 (fn 0x14835c260, kicked at the end of BeginRendering, handle R+0x3b90, waited first thing in EndRendering), which calls
  mesh->vtable[0xa0] per visible mesh, reading live transforms.
- Mesh vtables in ER+0xd50 (94 meshes, 8 vtables): +0xa0 = exe+845b990 (x61), exe+7f378b0 (x17), exe+83a2920 (x8), exe+8451b40 (x4),
  exe+83b1e20, exe+8478680, exe+847a9a0, one empty. All readable addresses. Raw: `JOBDUMP.txt`.
- `bisect 8` (extra BeginRendering, then wait job [R+0x3b90] and clear it, as EndRendering does): **no hang**, right eye matches the
  current tick in the clear pairs (`alt\w8*`), but the game drops to 14-24 ticks a second. So the extra pass's useful work is somewhere
  inside BeginRendering, and its cost is the problem.

## 2026-11-28 afternoon: EYE FIX FOUND (build 8)
- Opus helper 2 (`OPUS_MESH_SUBMIT.md`): fighters (via.render.Mesh) are drawn through G2; each mesh's joint palette offset
  (mesh+0x2bc, +0x2c0) is picked from one of two halves by a parity in its joint block ([mesh+0xf8]+0x10, counter +0x18) that steps on
  every BeginRendering. Live log (`eyelog`): +0x10 0 at tick start, 1 after the left eye's BeginRendering; +0x2bc alternates between two
  offsets (for one mesh 0xacf15 / 0x246b).
- Fixes tested (`eyefix`): 1 restore +0x10 before the right eye: no; 3 restore +0x10 and +0x18: no; **4 copy the left eye's +0x2bc/+0x2c0
  into the mesh right after the right eye's BeginRendering: yes** (lift test 20/20 pairs on the current tick).
- Build 8 (`eyefix 5`, default): after the tick's first BeginRendering remember every via.render.Mesh's +0x2bc/+0x2c0, write them back
  after every later BeginRendering of that tick (right eye and extra pairs). Mesh list rebuilt every tick (no stale pointers).
- Ramp test (`altlift 5`, fighter climbing 5 cm a tick, `tools\ramp_check.py`): feet height left vs right **0, 0, 0, 0, 0, 1 px with the fix,
  17 to 19 px without**, in pacing mode and smooth mode. Cost: 106 meshes, 0.036 ms a tick + 0.001 ms a pass. Fight: 71.9 pairs, 60 fight
  frames. Build 8 dinput8 sha256 9bebb083..., mod branch build6 commit 7ec4b604, on RigA (deployed).
- Not covered yet: objects drawn by other paths (effects, GUI-in-world). Motion vectors of the right eye (for DLSS later) not checked.

## 2026-11-28 evening: black main menu fixed (build 9)
- Steve's snapshot (`evidence\SF6VR\2026-11-28\riga_*snap_1795837273_left.jpg`) and RigB: main menu black, only help text and a tiny
  purple patch in the middle. Lab `caminfo`: cameras Cam_RenderTarget (FOV 20), ess_DefaultCamera (FOV 90, primary), Main Camera,
  capture_camera, DefaultCamera. Lab `keepgui *` (all screen GUIs left on screen) did not bring the panels back.
- Cause: praydog's projection hook gives every camera the headset's projection (his primary-camera check is commented out); the menu's
  mode panels are drawn by Cam_RenderTarget (FOV 20) into a texture, so they came out tiny. Build 9: headset projection on the primary
  camera only (lab `projall 1` = old behaviour). RigB: panels full size (`menu_fix.jpg` vs `menu_projall.jpg`); fight stereo unchanged
  (background blocks dy 0), intro and Character Select look right (`b9\sheet.jpg`).
- Build 9 = build 8 + this: dinput8 sha256 e05c87e5..., mod branch build6 commit ea7026b7, on RigA (deployed).

## 2026-11-29: Steve's build 9 issues (exe 1.0.0.34, Steam build 25071972), RigB
- Lab GUI probe `tools\sf6_gui_probe.lua` (names, dump, view, type, flat, rc/rcset, masks/nomask; commands in
  `reframework\data\sf6gui_cmd.txt`). Lab switches added: `hudz <f>` (depth scale of world GUI planes), `hudoff <x> <y>`,
  `headyaw <deg> [pitch]` (fake head turn on the null driver), `guimat <n>` (log GUI plane placements).
- **Issue 2 (tilted gauges, sliver bottom gauge):** SF6's HUD parts are tilted in 3D inside the GUI: `BattleHud_VitalGaugeSingle`
  c_bg_0/c_damage_0/c_vital_0 rot (50, 37, 0), drive gauge parts the same, slashes (35, -35). The flat game draws them with the GUI's
  own perspective (via.gui.View has VanishingPoint); as praydog's world plane they are seen with real perspective, so the bars form a
  V and the drive gauge is edge-on. Setting X/Y rotations to 0 (probe `flat`) levels them but mirrors the P2 name. Fix: scale the world
  GUI plane's depth to 0.001 (`hudz 0.001`): bars level, drive gauges visible, text not mirrored (`evidence\SF6VR\keep\z_sheet.jpg`).
  Every GUI is on the same plane (guimat: same position and scale for all), so this applies to menus too. Build 10 default.
- **Issue 4 (crosshatch):** praydog forces TAA off (VR_ForceAntiAliasing). SF6 dithers skin, cloth and shadows; with TAA on the grid
  is gone (`taa_cmp.jpg`: top off, bottom on), stereo check 38 patches dy 0, 72 pairs a second, no ghosting seen in two moving shots.
  Steve's RigA log: GAMESET AntiAliasing 4 (NONE) at VR start, so his game setting was saved as Off. Build 10 forces TAA (1) on for SF6.
- **Issue 2a/5 (low-res textures):** RenderConfig TextureLoadLevelBias / StreamingTextureLoadLevelBias are 2 with TextureQuality
  STANDARD and 0 with HIGHEST (Steve's setting, his GAMESET matches RigB's HIGHEST run). The setter is unsigned (-3 reads back 12:
  never write negatives). No cheap fix found; the fight-camera car looks soft at bias 0 on RigB. Open.
- **Issue 3 (menu row highlight cut on the left):** not visible with the fake headset looking straight ahead. With `headyaw 30` the
  training menu's highlight box and its text separate (`hy30_crop.jpg`) although every GUI plane has the same placement and the menu
  GUIs have no depth offsets (dump of OptionSettingMenu and ui11200). Cause not found. Open.
- **Issue 1 (hex pattern after a fight):** not reproduced (the CPU won both test fights; Steve's shot had his winner close to the
  camera). Guess, not verified: the game's screen-door fade of a fighter near the camera, a screen-space dither like issue 4, so TAA
  may fix it too.
- Candidate build 10 (TAA forced on + hudz 0.001), RigB with the game's AA saved as NONE: log `TAA forced on (was 4)`, Versus fight
  HUD level (`b10_fight.jpg`), stereo check 46 patches dy 0, 72.0 pairs a second.

## 2026-11-29 afternoon: Steve's build 10 report, build 11 (exe 1.0.0.34, Steam build 25071972)
- Steve (RigA): 2b, 2c, 3, 4, 5 (menu) fixed. Item 1 is a real full-screen filter after a win, not dithering. Gate passed (Steve: native
  stereo dialed in). Still wanted: sharper textures up close, a world scale option.
- **Item 1 found:** reproduced on RigB by forcing a player 1 win (probe `pset`: gBattle.Player.mcPlayer[1] vital_new/heal_new held at 50,
  [0] at 10000; index 0 = player 1; `tools\force_win.sh`). The gray world, brush-stroke sky and hex screen on the winner come from the main
  camera (ess_DefaultCamera)'s `via.render.CustomFilterBeforeTransparent`: disabling it brings the colours back (`yc_sheet.jpg`, left).
  Not a GUI (no result GUI uses UseSourceImage), not `Result_Shutter` (the mesh behind the result panels). The game re-enables the
  component after the result GUIs appear, so it must be held off every frame. ResultMenu_1P / ResultTitle draw hidden during fights too,
  so they cannot mark the result screen. Build 11: menu row "Screen filter" (default Off) holds the component off everywhere.
- **Textures:** via.render.Renderer has DisableStreamingTexture (false), TextureLoadLevelCutBias (4 with Highest textures),
  DisableLod (false), setLodMaximumSize, useLegacyTextureMipBias. Build 11 menu row "Textures" (default Full) sets streaming off and the
  cut bias to 0 (Game restores the game's value); applies at the next stage load. RigB fight: 72.0 pairs a second, loads hitch more.
  No same-view A/B on RigB proves it sharper: Steve's headset check.
- Build 11 = build 10 + both rows: dinput8 sha256 fb88ad078c07d2855a498e5e8867cfded85f201e18d0766b95c3623567ae67b1. RigB: fight stereo 46 patches max |dy| 1 px, 72 pairs a second; forced win
  shows colours (`b11_win.jpg`). Note: one launch got "Could not create openxr instance: -2" (SteamVR's vrserver not running); a
  plain relaunch fixed it.
- Probe additions: rn (Renderer get/set), camcomps, comp, objs/hideobj/showobj, pfield/pset, flags.

## 2026-11-29 evening: build 12, Fighter size (world scale), RigB
- GENERAL tab row "Fighter size" (30-400 %, default 100 %, saved as world_scale in sf6vr.ini). The game camera's eye offsets
  (get_current_eye_transform) and head movement (apply_hmd_transform) are multiplied by 1/size; the OpenXR views sent to the
  runtime are untouched. Log line FIGHTERSIZE.
- RigB, Training room via the X shortcut, same view: 100 %: disparity min -72, median -8 px; 200 %: min -35, median -3 px (about
  half, as expected); both dy 0; 72.0 pairs a second. Build 12 dinput8 sha256 44f743c12efa3b4ce5abb97585bab87821a865ed98eb4d9e67de20c474afdc00, on RigA (deployed, replaces build 11).
- **Lab hazard:** to_game.py plus blind A presses landed on Battle Hub at the main menu and the game asked "Cannot select while
  being offline. Log in?" with Yes highlighted. Declined with right + A (B does nothing there). Use the main menu's X (Training Mode
  shortcut) and look at a snapshot before every A at the main menu.

## 2026-11-29 night: builds 13 and 14 (RigB)
- Build 13: styled menu (see HANDOFF). Font from REFramework::init_fonts (log MENUFONT; the SF6 guard macro is not defined in
  this build, so the block runs unconditionally in this fork).
- Build 14: GENERAL row "Fight camera" Follow / Steady. Steady keeps a separate view pose that follows the game camera on a rope
  with slack (0.5 m, 8 deg; jumps over 2 m or 35 deg are taken at once as cuts, log STEADY); the headset view and the HUD use it,
  the game's own camera joint is untouched. RigB Training, P1 walks right 0.6 s, three times (`tools/steady_test.sh`,
  `tools/bg_shift.py`): background moved 6, 22, 16 px with Follow and 0, 0, 0 px with Steady; 72.0 pairs a second.
- Bug fixed in build 14: smooth_motion and world_scale were read from sf6vr.ini but never written (Fighter size reset every launch).
- Seen, not changed: sf6vr.ini resolution_pct 85 becomes 82 after a run on RigB (EYESIZE says "Resolution 0.82"); pre-existing.
- Build 14 dinput8 sha256 22d4a018a60b931a35b4b93086f134df86a16a8970b1549875be3706f678eff1, on RigA. Twice today a launch got "Could not create openxr instance: -2"; a relaunch fixed it.

## 2026-11-29 late: leaf flicker hunt (Genbu Temple, Steve's item; RigB, lab builds on top of build 14)
- Stage path that works: Versus pause menu > Return to Stage Select (Metro City is first; Genbu Temple is 9 to the right; in
  Training the list starts at Training Room, Genbu is 11 to the left). `tools/stage_peek.sh`, `stage_sheet.sh`.
- Metric `tools/leaf_check.py` (32 px patches, best match L vs R with a 2 px search; fight frozen with the sf6_probe `hold
  app.BattleFlow.Update 1`): tree vs ground. Baseline TAA on: tree 20-23, ground 2.7-5. TAA off: tree 30 (worse). Not changed by:
  camera RoughTransparentUpdater off, Renderer ShaderTimerScale 0, Renderer PauseEnvironmentTimeEnable (leaves still sway),
  via.render.Mesh set_ForceAlphaTest true on the 36 tree meshes (probe `meshset`), syncing mesh +0x130/+0x150 too (lab `syncx 3`).
- Lab `meshdiff N` (read only): fields of every via.render.Mesh that change between a tick's first and second BeginRendering:
  +0x130 (all), +0x2bc/+0x2c0 (all, already synced since build 8), +0x150 (most), +0x2ac/+0x2b0/+0x2b4 (one mesh).
- Fighter size 400 % (a quarter of the eye distance): tree 16.6, ground 4.2. So most of the leaf difference does not come from
  normal depth (parallax): it is per-eye noise. Zoomed crops (`leaf_lr400.png`): same leaves, but the dithered leaf edges (alpha
  dither resolved by TAA) differ between the eyes. Likely cause: the dither / TAA pattern follows a per-render-pass frame counter,
  so each eye gets a different pattern. Not fixed. Ideas: material switch to alpha test (needs a material reload, not tested),
  TAA settings per eye, or giving the right eye's pass the left eye's noise seed (RenderFrame itself must not be touched: crashes).
- One crash (17:59, build 14, Versus pause > Return to Stage Select): access violation in a render worker, exe+0x8631950 called
  from exe+0x835c6be (the cull job) / exe+0x830c9a5; dump in `evidence\SF6VR\2026-11-29\crash_1759`. The same path did not crash in
  two later runs. Open.

## 2026-11-29 night: build 15 (letterbox, click sounds), RigB
- Letterbox (Steve: black bars while the fighters walk in): not a GUI (hiding "fade" did nothing). Turning the camera's
  via.render.LDRPostProcess off removed them; its sub-effect ImagePlane (via.render.LDRImagePlane: Base, Alpha, Color, LevelRate,
  BlendType) is Enabled on ess_DefaultCamera through the walk-in and VS screen and off in the fight. Holding ImagePlane off: walk-in
  without bars, colours kept (`lbi_ab.jpg`, `lbj_sheet.jpg`). One snapshot right after shows a flat gray frame with the VS letters
  (the VS flash, may look different without the image plane): Steve to check. GENERAL row "Letterbox" (default Off), log LETTERBOX.
- Click sounds: generated WAV tones (PlaySound, as PragmataVR), MOD MENU row "Click volume" Off/Low/Medium/High (default Low).
  RigB has no audio check; menu open/close and moves ran without errors.
- Probe additions: `sub <cam> <comp> <getter> <method> [value]`.
- Build 15 dinput8 sha256 86af556b8680009eafaa2dc0c260b4760b08c21c65bea96adc9903904ff22713, 72.0 pairs a second on RigB, on RigA.
- Standards 2.18 (no Actions on push) pulled. The inherited .github/workflows (build-pr.yml, dev-release.yml) are still in the
  repo (Steve disabled them on GitHub); deleting them from the repo was refused by this session's permission check.

## 2026-11-29 night: game speed at 90 / 120 Hz, VR start notice (RigB)
- Game speed (lab `fakehz`, Training, smooth motion Predict; SMOOTH lines, 5 s windows): 72 Hz: 60.0 fight updates a second.
  90 Hz: 59.0, 59.7, 59.4. 120 Hz: 59.3, 58.8, 58.4 (0.973 to 0.995). RigB's GPU only reaches 73 to 85 pairs a second at those
  rates with full eye size, so the windows are uneven; at Steve's 72 the fight is exact. Not re-measured with the game's own
  defaults yet.
- Build 16 candidate: when OpenXR fails to start (m_openxr->error set), a notice "VR DID NOT START" with the error and one step is
  drawn on the monitor (log line VR DID NOT START). Failure path NOT verified: pointing XR_RUNTIME_JSON at a missing file did not
  fail (the loader fell back to the registry runtime and VR started).
- VR DID NOT START notice VERIFIED (2026-11-29 20:44): a launch hit "Could not create openxr instance: -2" by itself; the monitor
  showed the notice with the error (`evidence\SF6VR\keep\204406_ssflat.png`; REFramework's own small black window covers
  the first words of the title, to fix by moving the notice down).
- Screen shake: SF6's options live in the managed singleton app.OptionManager, field ValueDataList (List of
  app.Option.OptionValueData: TypeId, Value, SubValue). TypeId names are the enum app.Option.ValueType; screen shake is
  DisplayVibration = 490 (also PadVibration 290, MotionBlur 750, DepthOfField 764, AntiAliasing 763, Vsync 770, ...). RigB had
  DisplayVibration Value 0 while the menu showed Screen Shake On, so 1 is most likely Off: not yet confirmed in the menu.
  Probe commands: optlist [substr], optset <index> <field> <n>, enum <type>|opt [substr], sing, sfields <singleton> [substr].
  Not yet known: whether writing Value takes effect live or needs OptionManager.UpdateOptionProperty / SaveValueData.
- Build 16: GENERAL row "Screen shake" (default Off) holds DisplayVibration (TypeId 490) at Value 1, checked once a second
  (log SHAKE). RigB: the game's own Options > Graphics > Basic Display Settings then shows Screen Shake Off (`sk3.jpg`), so
  1 = Off is confirmed. The VR notice moved below REFramework's small window. dinput8 sha256 acaed0d02775f0650f200d1274839d9c8f34789fe64814fb4d37ab8602976d35, on RigA.

## 2026-11-29 late night: build 17 (Picture row), lab menu commands
- GRAPHICS row "Picture" Auto / Steady / Panel (standards "Flat panels: quad or projection layer"): Auto = the VR-start pick
  (Virtual Desktop: Steady, else Panel), Steady = the menu drawn into the eye images, Panel = its own quad layer; live, saved as
  picture= (log PICTURE). RigB: Steady shows the menu in both eye snapshots (`pic_sheet.jpg` left), Panel not (quads do not show
  in RigB's eye snapshots, as expected). The HUD is unaffected (it is the game's GUI in the world).
- RigB's keyboard Insert and the pad's both-sticks chord did not reach the mod menu in several runs tonight (they did earlier);
  lab commands added: `menu 0|1`, `menunav 0..5` (up, down, left, right, next tab, A), one per command read.
- RigB had "Could not create openxr instance: -2" on 3 of the last 8 launches right after `release` closed SteamVR: wait ~10 s
  after a stop before launching.
- Build 17 dinput8 sha256 12fd2dbbfa9d2c43cb84faad317422480f9fa7369e7366365d31bf31c0656db9, 72.0 pairs a second, on RigA.

## 2026-11-29 late night: cutscenes, groundwork for the two settings buttons (RigB)
- Cutscenes on a flat panel: already the case. The title attract movie is the GUI "DemoMovie" (plus DemoSubtitles), turned into a
  world plane like every screen GUI: stereo check of a movie frame: 17 patches all dx -80 px, max |dy| 2 px (one flat panel at
  one distance, `mv_sheet.jpg`). In-engine story scenes stay 3D. No code change; the item is done unless Steve wants movies placed
  differently from the HUD.
- Graphics options in app.OptionManager.ValueDataList (TypeId = app.Option.ValueType), RigB values with the in-game menu showing
  AO Off, SSR Off, Motion Blur Off, VSync Off, SSS On, AA Off, DOF Off: AOSetting 740=1, SSR 741=1, MotionBlur 750=1, Vsync 770=1,
  SSSSS 762=0, AntiAliasing 763=0, DepthOfField 764=1, Bloom 760=0, Quality 730=5, Light 734=2, Texture 735=4 (Highest),
  Mesh 736=3 (High), Shadow 737=2 (High), Shader 738=0, Effect 739=2, Sampler 761=2, NPCNum 785=2, BHDispNum 790=2,
  FGBackGroundObjNum 721=1, DisplayVibration 490=1 (Off, set by build 16). Reading: for the On/Off rows 0 = On, 1 = Off; for the
  quality rows higher = better. Not yet tested: how a written value is applied (OptionManager.UpdateOptionProperty /
  SaveValueData are the candidates) and whether the game's menu and config.ini follow. Probe: scall <singleton> <method> [args].

## 2026-11-30: build 18 (settings buttons), RigB
- Applying graphics options: writing app.OptionManager's ValueDataList Value and calling UpdateOptionProperty did NOT change
  via.render.RenderConfig (ShadowQuality stayed 2). Writing RenderConfig directly applies live (set_ShadowQuality 0 -> reads 0),
  and the game then saves it to config.ini on exit (ShadowQuality=STANDARD after a run with 0).
- Cost of quality settings, RigB Training, fakehz 120 (uncapped), 5 s PERF windows: default 110.1-110.5 pairs/s; Shadow 0:
  112.3-112.5; + Mesh 0: 112.2-112.4; + ContactShadow 0: 112.2-112.8; + ImageQualityRate 0.8: 108.5-112.9. So RigB is CPU bound
  at about 110 pairs/s and the graphics settings buy about 2 %.
- Build 18: GRAPHICS buttons (press A twice): "Load VR baseline" = AO, SSR, bloom, chromatic aberration, film grain, DOF,
  motion blur, VSync off + Screen shake / Screen filter / Letterbox rows Off (TAA stays forced on); "Load best VR performance" =
  the same + Shadow 0 + ContactShadow 0. Log line "EFFECTS off (Load ...)" lists every write. RigB: best performance ran, all
  writes logged, 72.0 pairs/s. dinput8 sha256 f6efb6f9e1df428f2024cc78c050dcd8363965bfca1fa9503e3be222097314bd, on RigA. RigB config.ini ShadowQuality set back to HIGH afterwards.
- Lab: `tools/sf6_gui_probe.lua` scall <singleton> <method> [args].

## 2026-11-30: leaf flicker, second round (RigB)
- Test 1: via.render.Mesh set_ForceAlphaTest(true) on every mesh, set every tick from before the stage loads (lab `alphatest 1`,
  2 = *tree* meshes only): Genbu Temple Training, tree eye mismatch 24.2/24.3 with it vs 24.6/25.1 without (ground 5-6): no effect.
- SceneInfo of the main scene layer, 0x800 bytes after each eye's update (lab `scenediff N`, read only): the only per-eye
  differences are the eye-offset (mirrored) matrix entries; no frame index, jitter or noise seed in that block.
- Working theory, not proven: the foliage dither and TAA jitter come from the engine's per-pass frame counter (RenderFrame,
  which must not be written: crashes). Each tick renders the left eye on an even and the right eye on an odd pass, so each eye
  always gets the same dither phase: its TAA can never average it out, and the two eyes see different static patterns, which
  reads as shimmer. A fix would need the eye order to alternate from tick to tick (so each eye sees both phases) and the
  OpenXR submit and eye sync to follow; a deep change to praydog's pass order, not tried.

## 2026-11-30: clean-install test (RigB), v1.0 candidate 2
- Method: mod, lab files, REFramework logs and config.ini moved to C:\VRLab\backup\SF6VR_cleaninstall_20261130_1031 (only
  Steam's own files left; Steam's verify was suspended when another session started a game, and was not needed since no game
  file had been touched), flat launch once (fresh config.ini), test zip extracted to a scratch folder, files marked as
  downloaded, installed with the bat, VR launched twice.
- Found 2 first-install bugs (fixed): (1) a fresh config.ini has no NormalWindowResolution when the mod first writes it, and
  the line was added after the first "WindowMode=" match, which landed under [Graphics]; the game then wrote its own
  [RenderConfig] NormalWindowResolution=(0,0) and kept 1920x1080, so every start asked to restart. Now the key is written
  inside [RenderConfig] (section added if missing, stray copies removed). (2) reframework\data did not exist, so the eye-size
  cache was never written; now created first.
- After the fix: launch 1: "[RenderConfig] section added", restart notice (expected once); launch 2: "EYESIZE from the last VR
  start 4200x3652: NormalWindowResolution (0,0) -> (4200,3652)", full size, no notice, 144 pairs a second (null driver 144).
- Uninstall afterwards left the folder exactly as Steam installed it (REFramework's reframework_*.txt now removed too).
- SteamVR on RigB gave "Could not create openxr instance: -2" twice in a row while vrserver was running; steamvr_off and a
  fresh SteamVR start fixed it.
- v1.0 candidate 2 = build 20, dinput8 sha256 10608283d56f7c6852e923ef48704e619ef292548254ba5d1578db09eab5feed, on RigA. RigB lab setup restored from the backup.

## 2026-11-30: first launch without a restart (build 21)

Build: Steam 25071972, exe 1.0.0.34 sha256 26095ad8... (unchanged). RigB, SteamVR, Pimax profile 4200x3652 recommended, Resolution 0.817.

- Live resize after VR starts: none works. RenderConfig set_WindowMode / set_NormalWindowResolution (3431x2983), then
  app.OptionManager Event_WindowModeChangeEvent, DisplayChangedEvent, InitDisplaySettings, plus WM_SIZE: back buffer stays
  1920x1080. The game only takes NormalWindowResolution from config.ini at start.
- Fix: sf6vr_eyesize.exe (mod/helper, static CRT, loads openxr_loader.dll next to it) asks the runtime with a throwaway
  instance and writes "w h". DllMain (sf6vr::refresh_eye_size, src/SF6Startup.hpp) runs it before the game can read
  config.ini, waits up to 20 s (no saved size) or 6 s (saved size), asking again every second; on no answer the saved
  size is used as before. Own process so a hung runtime cannot hang the game (build 2 did it in-process and hung RigA).
- Timings: SteamVR running 0.15 s; SteamVR off (cold) 0.5 to 2.4 s; inside game start 0.5 to 2.4 s.
- SteamVR refuses new instances (XR create fails, code 6 in the helper) for about 25 s after a VR app closes; the first
  refusal took 20 s, later ones 0.15 s. A second OpenXR client while the game had a session hung 114 s then failed.
- Tests: first launch, no saved size, config 1920x1080 -> full size, no restart. Wrong saved size (2000x2000) ->
  corrected the same launch. No config.ini at all -> mod writes [RenderConfig] WindowMode=Normal; the game accepts it,
  fills in the rest and shows its own first-run "shader warming" question at full eye size.
- dinput8.dll sha256 343fa3d5eb4f8172f1b20dc6f87eb1326a99366a5b62d2e0e8bced021c44f55c,
  sf6vr_eyesize.exe f8d2f819c5df2721ba0833887c5f72177173858ee2e7a8b2f5fb04e0fd3288bb.

## 2026-11-30 evening: v1.0.1 (build 22), after Steve's Quest 3 / Virtual Desktop test of v1.0

Same game build (Steam 25071972, exe 1.0.0.34).
- Quest 3 first run: room in the floor, menu Recenter did not fix it. Cause: m_standing_origin (head start point, height
  included) is taken once at the first valid pose (and on XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING); the menu
  Recenter only reset yaw (recenter_view). Fix: menu Recenter (and the automatic one 3 s after focus) also sets the standing
  origin to the current head position. Log: "RECENTER head start point (...) -> (...)". RigB's null driver headset sits at 0,0,0
  so only the log is checked here; Quest check is Steve's.
- Quest 3 menu "tilts with the headset": Picture Auto picks Steady on Virtual Desktop, and Steady was a 2D SpriteBatch
  sprite (position, size and roll right, no perspective), so it looked like it turned with the head. Fix: DirectXTK12
  BasicEffect (texture) + PrimitiveBatch quad with the four stage-space corners through each eye's view-projection
  (glm column-vector matrix memory = DirectXMath row-vector layout). Flat sprite kept as fallback. Log "(Steady, 3D)".
  RigB: same size and place as the old sprite facing forward (1071x686 vs 1072x687 px); menu anchor turned -20 degrees
  (lab headyaw now also turns the menu anchor) gives a true trapezoid, near edge 842 px, far edge 764 px, in both eyes
  (evidence 2026-11-30 steady3d_yaw.jpg).
- Bug since build 17: settings load after the VR start pick, so a saved Picture of Steady or Panel was ignored until changed.
  apply_picture() now runs after the settings load.
- Build 22 dinput8 sha256 72a5d2f67c03871e2a6a6054a0dbbe5ab70bede01f19b2c55f02f0da276579e0, menu VERSION v1.0.1.

## 2026-12-01: World Tour runs below the headset rate (player report from Discord), RigB, v1.0.1 (build 22)

Game: Steam build 25071972, exe 1.0.0.34 (sha256 26095ad8...). Deployed dinput8 72a5d2f6... (v1.0.1). RigB: i9-13900K, RTX 4090,
fake headset 144 Hz with lab `fakehz 72`, eye 3431x2983 (Resolution 0.82). No PresentMon data (it wrote no file this session);
numbers are the mod's PERF / SF6LAB lines (5 s windows) and the probe's present counter. Scene: World Tour, Buckler gym (first
playable spot after avatar creation, a new avatar "abxxvrlab" made flat with the mod off, offline). Metro City and a World Tour
street fight were NOT reached (the gym tutorial needs more steps). Evidence: `evidence\SF6VR\2026-12-01\` (`c_wt4.jpg`, `g_wt.jpg`
gym spot, `d_tr2.jpg` Training, `e_flat7.jpg` flat gym).

| Case | Pairs (frames) a second | Game ticks/s | Notes |
|---|---|---|---|
| WT gym, VR 72 Hz, defaults | **61.8** (62.0 in a second launch) | 51.5 | cap wait 0, render sync wait 162 ms/s, GPU 65 % |
| same, render sync off (`syncrender 0`) | 69.2 | 57.5 | +12 % |
| same, no extra pairs (`pace 0`, MaxFps 72 or 200) | 68.5 | 68.5 | ceiling: 137 eye renders/s = 7.3 ms each |
| same, no extra pairs + render sync off | 68.6 | 68.6 | same ceiling |
| same, eye sync off (`eyefix 0`) | 61.9 | | no change; 2344 meshes, 0.57 ms a tick |
| same, Shadow 0 + ContactShadow 0, Mesh 0, ImageQualityRate 0.5 | 61.2 to 62.3 | | no change (writes read back as applied) |
| WT gym, mod loaded, VR off (flat, eye-size window) | 120 capped, **212 uncapped** | same | 4.7 ms a frame, GPU 41 % capped |
| WT gym, vanilla flat 1600x900 | 120 capped | | GPU 34-40 % |
| Training, VR 72 Hz | **72.0** | 72 (smooth) | render sync wait 0, GPU 51 % |
| Training, fakehz 144 (ceiling) | 125 | 63 | 250 eye renders/s = 4.0 ms each |

- World Tour game time is real time (probe dt_sum 1.00 per real second at 51 ticks), so the world does not slow down; the
  headset gets 62 frames instead of 72, so the runtime reprojects (SteamVR motion smoothing halves to 36): choppy, "slow".
- Not GPU bound: GPU 65-72 %, and halving the internal resolution or dropping shadows/mesh quality changed nothing.
- CPU bound on the render side: in World Tour one eye render costs about 7.3 ms of serial render work (137 a second at best)
  against 4.0 ms in Training (250 a second) and 4.7 ms for a whole flat frame of the same gym (212 fps). 72 Hz needs 144 eye
  renders a second = 6.9 ms each, so the gym sits just over budget; Metro City (more NPCs and buildings) will be worse, and slower
  CPUs than a 13900K fall further.
- Mod-side costs found: (1) render sync (wait before each tick until every eye is presented; build 1 precaution, mismatch never
  reproduced) costs 160 ms of main-thread time a second in World Tour (0 in Training) and about 7 frames a second; (2) outside
  fights the mod keeps build 1 pacing (60 ticks + 12 repeated pairs a second). World Tour is not tick locked, so the 12 repeated
  pairs only re-show a tick: the third-person camera and NPCs move 60 times a second inside a 72 Hz stream (judder). Without extra
  pairs the game ticks at the frame rate (68.5 ticks for 68.5 frames).
- Options seen in app.OptionManager (enum app.Option.ValueType): NPCNum = 785 (Value 2 here), WTBattleFrameFix = 742 ("Limit
  World Tour Battles to 30 FPS", Value 1 here; 1 = On not confirmed: for DisplayVibration 1 meant Off), FGBackGroundObjNum = 721,
  BHDispNum = 790. Writing NPCNum 0 + UpdateOptionProperty did not change the gym live (may need an area load; gym has few NPCs).
- Not measured: Metro City, a World Tour street fight (and whether WTBattleFrameFix holds WT fights at 30 in VR), RigA.
- Flat runs (avatar creation) used two temporary renames, restored and checked: dinput8.dll (sha 72a5d2f6... after) and
  openxr_loader.dll (sha c0c3af37... after). config.ini back to the eye size; all other lines as before.
- The vanilla flat run's CAPCOM ID dialog had "View Privacy Policy" picked by a stray key press: it opened Capcom's privacy policy
  page in the Steam overlay, closed with Shift+Tab, then "Don't use CAPCOM ID and play offline". No login, no online mode.
- Lab notes: in VR the World Tour name box takes no keyboard (keys do not reach the game in VR); type it flat. Flat with the mod,
  the window is eye-size and off screen: `tools\deskshot.py` after moving the window. `tools\perfwin.sh` prints the perf lines
  of a time window.

## 2026-12-01 afternoon: v1.0.2 (World Tour fix), RigB

Same game build (Steam 25071972, exe 1.0.0.34). Steve said "go ahead with v1.02" (thread, 13:46 UTC).
- Outside fights (no app.BattleFlow.Update in the last 300 ms) the game ticks at the headset rate: no repeated pairs, no render sync
  (SF6Lab follow_headset, "world" branch; MaxFps = headset rate, at most 120). Fights keep smooth motion or build 1 pacing as before.
  Setting `world_pacing` (menu GENERAL "Outside fights": Headset rate / 60 a second), lab `worldpace 0|1`. Log `PACING outside fights`,
  `FIGHT started / over`. PERF line now ends with `repeated pairs N/s, pacing <mode>` (judder counter).
- "Limit World Tour Battles to 30 FPS" = app.OptionManager TypeId 742: **Value 1 = Off, 0 = On** (seen in the game's own Options >
  Graphics > Basic Graphic Settings: value 0 showed On, value 1 showed Off; `evidence\SF6VR\keep\h_opt3d.jpg`, `h_opt4d.jpg`).
  RigB's account had 1 (Off). Setting `wt_battle_limit` (menu GRAPHICS "World Tour fights 30 FPS": Off / Game setting), default Off =
  the mod holds 742 at 1, checked once a second (log `WT30`), lab `wt30 0|1`. The first lab build wrongly held 0 (On); fixed before hand-off.

| Case (RigB, fakehz 72) | Frames/s | Repeated frames/s | Render sync wait | Fight frames/s |
|---|---|---|---|---|
| WT gym, v1.0.2 (Headset rate) | 68.3-69.1 | 0 | 0 | - |
| WT gym, same build, `worldpace 0` (= v1.0.1) | 61.6-61.8 | 10.2-10.4 | 161 ms/s | - |
| Training, smooth motion Predict | 72.0 | 0 | 0 | 60.0 |
| Training, smooth motion Off (build 1 fight pacing) | 72.0 | 12.0 | 22-32 ms/s | 60 ticks |
| Arcade Story fight (Guile, carrier stage) | 71.9-72.0 | 0 | 0 | 59.9-60.0 (probe 60.00) |

- GPU 72 % in the gym; the remaining gap to 72 there is the render-side CPU cost per eye (morning notes).
- NOT verified: Metro City and a World Tour street fight. The gym tutorial step "Operate the Camera" did not complete by script (flat or
  VR), so the lab avatar is still in the gym. FIGHT detection relies on app.BattleFlow.Update also running in WT street fights.
- dinput8 sha256 bcc65bc9708cafc3cfdb52456485dfff8bb8d50a11d9ab9df19fb4f0eb815e7a.

## 2026-12-01 evening: why one VR eye costs more than a whole flat frame (World Tour gym, RigB, v1.0.2, read-only)

Same game build (Steam 25071972, exe 1.0.0.34). Lab-only Lua probe `tools\sf6_timing.lua` (main-thread step times with os.clock, 1 ms
steps averaged over 5 s; removed from autorun after the run) plus the mod's `trace` (B = BeginRendering, U = tick, P = eye present,
microseconds; `evidence\SF6VR\2026-12-01\trace_gym.txt`). Player report behind it: v1.0, WT under 50 fps walking and in fights,
Versus over 100, flat WT 120.

| Main thread, per tick (ms) | Flat WT gym (VR off, mod loaded, uncapped) | VR WT gym (v1.0.2, 72 Hz) | VR Training uncapped |
|---|---|---|---|
| Tick (frame or stereo pair) | **4.71** (212/s) | **14.56** (68.6/s) | 7.92 (126/s) |
| Game update (UpdateBehavior .. WaitRendering) | 2.80 | 4.82 | (smooth/fight) |
| BeginRendering per eye | 0.20 | **1.50 left, 1.57 right** | 1.48 |
| WaitRendering (waits for the render thread) per eye | 0.48 | 2.7 | 0.8 |
| Eye start to its present (trace B to P) | n/a | **6.64** (median, 239 eyes) | ~4 |
| Right eye starts after the left eye's present | n/a | 0.22 ms later | |
| GPU busy (nvidia-smi) | 80 % | 72 % | |

- **The two eyes are drawn one after the other with no overlap.** praydog's native stereo renders the right eye inside the left eye's
  EndRendering: `sdk::renderer::wait_rendering()` first waits until the render thread has finished the left eye, then runs the render
  chain again (BeginRendering, RenderGUI, RenderLandscape, UploadEffect, UpdatePrimitive.., EndRendering). Flat, the engine overlaps
  the main thread's next frame with the render thread's current one, so a flat frame costs max(main, render) = 4.7 ms. In VR each eye
  costs its full latency (main-thread BeginRendering + render thread = 6.6 ms), twice in a row; only the next tick's game update
  overlaps the right eye. Pair = 2 x 6.6 + gaps = 14.6 ms.
- **Fixed VR cost in BeginRendering: about +1.3 ms per eye** (1.5 ms vs 0.2 flat), the same for left and right, the same in Training
  (1.4) and the gym: not scene work. On the critical path twice per pair. The VR code there (`VR::on_pre_begin_rendering`): gamepad
  read through reflection property lookups by name, detect_controllers, update_hmd_state (left eye), update_camera / origin,
  update_render_matrix; plus the engine's own BeginRendering with the VR projection. Which part costs the 1.3 ms is not yet split.
- **Game update +2.0 ms a tick in VR** (4.8 vs 2.8 flat; the timed engine steps are about equal, the extra sits in hooks between them:
  eye sync mesh list 0.57 ms of it, `eyefix 0` gave +1 fps; smooth off no change). It overlaps the right eye, so it costs little today.
- **Render thread per eye about 5 ms** (6.6 minus BeginRendering) against at most about 4.2 ms for a whole flat frame; the game's own
  graphics settings and internal resolution 0.5 did not change the gym (morning). GPU 72 % busy in VR: about 5 ms GPU per eye.
- Everything the renderer does is done twice per pair: culling and draw lists (UpdatePrimitive on the render side), shadow maps, GI
  and lights, post effects, GUI. No game logic runs twice (the right-eye chain skips all Update* steps; UpdateEffect skipped too).
  No third view (the desktop window shows nothing; flat back buffer = eye size, 3431x2983).
- Pragmata VR (same engine) uses the same praydog right-eye path (`wait_rendering` then the chain), so no ready answer there. UEVR's
  shared-view tricks (instanced stereo) have no RE Engine equivalent exposed.
- NOT measured: Metro City and a WT street fight (gym tutorial "Operate the Camera" still blocks scripted play; SF6 saves live in Steam
  userdata per account, so a save from RigA cannot be fetched by the watcher nor loaded by RigB's account).

### What the mod could win back (ranked, not built)

| # | Change | Expected gain (gym, RigB) | Risk |
|---|---|---|---|
| 1 | Cut the VR work in BeginRendering (profile its parts first; do gamepad/HMD/controller work once per pair, cache reflection lookups) | up to 2.6 ms a pair: 14.6 -> ~12 ms, 69 -> ~83 fps; Training and Versus gain too | low to medium |
| 2 | Trim per-tick VR hooks (eye sync mesh list every tick 0.57 ms: build it less often or only fighters' meshes outside fights) | small now (+1 fps), more once #1 lands | low |
| 3 | NPC density option for World Tour (game's NPCs = Crowded; Metro City has far more than the gym) | unknown until Metro City is measured | low (game option) |
| 4 | Start the right eye's BeginRendering while the render thread still draws the left eye (pipeline the eyes) | up to ~30 %: pair -> max(main, render) x 2, about 10 ms | high: praydog's wait exists for buffer safety; the build 7-8 eye mismatch work lives here |
| 5 | Alternate eye (each eye every other tick) for World Tour only, not fights | about 2x in WT | goal conflict: Steve skipped alternate eye in Phase 3 |
| 6 | Share culling or shadow passes between eyes | large | very high: no engine support exposed, deep reverse engineering of a protected exe |

## 2026-12-01 night: v1.0.3 attempt, where the 1.3 ms per eye goes (RigB, lab build, Steve's "Yes, build v1.0.3")

Same game build (Steam 25071972, exe 1.0.0.34). Lab build on mod branch `lab-timing-v103` (not build6, not handed off): timers in
VR::on_pre_begin_rendering (BRTIME), D3D12Component::on_frame (PRESENTTIME), D3D12Hook::present (HOOKTIME) and REFramework's
application-entry dispatch for BeginRendering (BRHOOK), plus lab `eyesame 1` (both eyes use the left eye's offset and projection).
Training, fakehz 144 (126 pairs a second):

| Per eye (ms) | Left | Right |
|---|---|---|
| Mod's VR work before BeginRendering (gamepad 0.002, controllers 0, head pose 0.13 left only, camera 0.01, render matrix 0) | 0.15 | 0.005 |
| Eye sync after BeginRendering | 0.001 | 0.001 |
| REFramework ImGui frame (runs at every BeginRendering) | 0.08 | 0.08 |
| All mods' pre callbacks | 0.08 | 0.08 |
| **The game's own BeginRendering** | **1.44 to 1.46** | same |
| Render thread present work (eye copy 0.05, GPU timestamp 0.02, xrWaitFrame/xrEndFrame right only 0.45) | 0.07 | 0.52 |
| Real DXGI Present (sync 0, allow tearing) | 0.09 | 0.09 |

- The extra ~1.3 ms per eye (VR 1.5 vs flat 0.2) is inside Capcom's own BeginRendering, not in the mod or REFramework. The mod's own
  per-eye VR work is 0.15 ms and already runs once per pair (left eye only). So "run it once per pair" has nothing to win.
- `eyesame 1` (identical eye cameras): BeginRendering 1.44 ms, no change, so it is not a per-view cache (culling, shadows) thrown away
  by the camera change between eyes. Internal resolution 0.5: 1.43 ms, so not a GPU fence wait on pixel work.
- What it is inside the game function is not known; finding out means reading the protected exe's BeginRendering (Denuvo / anti-tamper
  rules: call sites and vtables only), a bigger reversing job.
- Eye-fix mesh list (#2, 0.57 ms a tick in the gym): `eyefix 0` gave +1 fps; not changed (it guards against freed meshes, small gain).
- No v1.0.3: RigB back on v1.0.2 (build 23, dinput8 bcc65bc9..., sha OK), timing probe removed from autorun.

## 2026-12-03: keyboard does not reach the game in VR (World Tour name box), build 24

Same game build (Steam 25071972, exe 1.0.0.34). Steve could not type his World Tour character name in VR (real keyboard or
SteamVR keyboard). Write-up with file:line: `games\SF6VR
otes\keyboard_vr.md`. Two causes, both fixed, verified on RigB.

**Cause 1: REFramework's own menu open and invisible.** RigA's log (17:31:50) `Patching SetCursorPos` with no removal; RigA's
`re2_fw_config.txt` `RememberMenuState=false`, so `REFrameworkConfig::on_config_load` never applies `MenuOpen=false` and
`REFramework::m_draw_ui{true}` stays. While open, `REFramework::on_message` drops keyboard, text and raw input messages whenever
ImGui wants the mouse or keyboard.
- Fix: `SF6Startup.hpp` `close_reframework_menu` sets `RememberMenuState=true`, `MenuOpen=false` at every VR start. RigB run
  (config set like RigA's first): startup line `FWMENU REFramework's own menu set closed at start (was RememberMenuState=false,
  MenuOpen=true)`, then `FWMENU ... closed` 1.6 s after start. Plus `REFramework.cpp` `on_message`: while VR runs, REFramework's menu
  never drops keyboard, text, IME or raw input messages, and `draw_ui` skips `DInputHook::ignore_input` in VR.
- With fix 1 alone the keys reached the window (`KEYS to the game 51 (text 4), dropped 0`) but SF6 still ignored them
  (title screen stayed; the pad worked).

**Cause 2: SF6's `via.Application` Active stays false in VR.** Lab Lua probe (`tools\sf6_kbd_probe.lua`, lab only):
- SF6 reads the keyboard through DirectInput `GetDeviceState` (about 240 reads a second, key-down data seen). Its raw input
  keyboard registration sits on DirectInput's hidden `DIEmWin` window (page 1 usage 6, flags 0x100); moving it to the game window
  (lab `rawkbd 100`) did not help and stopped the DirectInput reads, so raw input is not the path.
- `via.hid.Keyboard` `get_Device()/get_MergedDevice()` `get_AnyKeyDown` turns true on each key press in VR: SF6's own keyboard
  device sees the keys.
- `via.Application` `get_HasFocus` true, `get_Active` **false** in VR all the time. Flat (openxr_loader.dll renamed, mod loaded)
  Active went true at the first key press with the window in front and stayed true. In VR the foreground window is the game in
  300 of 300 samples, WM_ACTIVATE/WM_ACTIVATEAPP/WM_SETFOCUS arrive normally (ACTPROBE), `set_Active` is never called through the
  managed method, yet Active is back to false within a frame after setting it true from BeginRendering. Who clears it is not known
  (native; not chased: a write watchpoint would mean debug registers in a protected exe).
- `set_Active(true)` before UpdateHID / UpdateBehavior / UpdateGUI (main thread): Active stays true and F moved main menu ->
  Fighting Ground -> Versus.
- Fix: `VR::on_pre_application_entry` (`mods\VR.cpp`): before UpdateHID and UpdateBehavior, while the OpenXR runtime is ready and
  the game window is the foreground window, `set_Active(true)` when `get_Active()` is false. Log once
  `[SF6VR] ACTIVE via.Application Active was off in VR with the game window in front: kept on so the keyboard reaches the game`.
  Lab `keepactive 0|1` (default 1).

**Verified on RigB (build 24, dinput8 sha256 1c51c231c42548ec697918a93faef42f361a5919fa53b66bde7aa8bf0a770a9a), VR, null driver:**
- `to_game.py` with keys only (no pad): title, offline pick, main menu, Fighting Ground, into a Luke vs Jamie fight
  (`evidence\SF6VR6-12-03\b24j_training.jpg`).
- Control in the fight: `keepactive 0` then Esc: no pause menu; `keepactive 1` then Esc: Pause Menu opens
  (`b24k_control.jpg`). Pause -> Return to Mode Select -> main menu -> World Tour, all by keyboard, into the gym (`b24n*.jpg`).
- NOT verified: the World Tour name box itself (RigB's save already has its avatar, so the game does not ask for a name), and
  the SteamVR keyboard. The text messages (WM_CHAR) reach the game window (KEYS text count rises). Handed to RigA for Steve.
- Lab-only probes left in the build, all off or log-only for players: KEYS/KEYPROBE/ACTPROBE log lines (only when keys or
  activation messages happen), lab commands `fwkeys`, `fwmenu`, `rawkbd`, `rawfix`, `noinactive`, `keepactive`.
- `lab.json` `riga.logs` now also fetches `re2_fw_config.txt`. Lab tools: `tools\sf6_kbd_probe.lua`, `tools\win_state.py`,
  `tools\cursor_to.py`.

## 2026-12-04 evening: Steve's World Tour run on build 24 (RigA), and build 25 (bank build, not tested)

Same game build. Steve made his character (typing worked) and played the gym and Metro City. His log
`evidence\SF6VR\2026-12-04\riga_20261204_195546_re2_framework_log.txt` (19:43 to 19:52 his time), fpsVR
`evidence\SF6VR\2026-12-04\fpsvr\History_1796413420.json` (same run: Pimax Dream Air 72 Hz, RTX 5090, Ultra 9 285K,
render 4848x4216; CPU frame time avg 16.2 ms, GPU 10.5 ms, 10043 of 39574 frames reprojected).

| Scene (his run) | Pairs a second | Fight frames a second | Notes |
|---|---|---|---|
| Gym tutorial fights | 65-71 | 60.0 (10/s held) | smooth motion works, FIGHT fired |
| Metro City walking | 43-55 | - | late pairs 50-124 per 20 s, CPU bound |
| Metro City street fight | 36-43 | **32-43**, 0 held | FIGHT fired, smooth on, fight ran at 60-70 % speed |

- Why the street fight is slow: SF6 runs one fight frame per game tick (feasibility 2026-11-25). In Metro City the game only
  ticks 36-43 times a second in VR (render-side CPU bound, RE_NOTES 2026-12-01), so the fight gets 36-43 frames a second. The
  fight hook is not missing (FIGHT started fired, app.BattleFlow.Update is the WT fight's update too).
- Build 25 fix 1, "Slow fights" (GENERAL menu row, sf6vr.ini `fight_catchup`, default 1 Catch up, lab `catchup 0|1`):
  `SF6Smooth.hpp` keeps the 60-a-second real-time credit in every fight; when a fight frame has run and the credit still owes a
  frame, the post-hook calls app.BattleFlow.Update once more on the same tick (at most 2 fight frames a tick: full speed down
  to 30 ticks a second). The per-call credit cap rises from 1.25 to 2.5 and the total cap from 2 to 3 with catch-up on, so
  36 ticks a second can earn 1.67 frames a tick. Log `[SF6VR] CATCHUP on: extra fight updates N/s (fight frames N/s in all)`
  every 5 s next to the SMOOTH line. NOT verified: whether calling BattleFlow.Update twice in one tick is safe (re-entry
  through HookManager, fight state, animation), and how it looks.
- Gym "flicker and light issues": Steve's snapshots `evidence\SF6VR\keep\snap_1796431534_pair.jpg` (gym, looking at
  the windows: a big white glare around the window light, larger and placed differently in each eye) and
  `snap_1796431638_pair.jpg` (gym fight: lighting looks the same in both eyes; the extra ceiling lamp in the right eye is only
  its wider view to the right). REFramework already turns volumetrics (TransparentBufferQuality NONE, logged) and lens flares
  off. Likely cause, not verified: the game's light shafts (via.render.LightShaft, screen-space sun rays from the windows),
  which depend on where the sun sits on each eye's screen. Bloom and auto exposure are the other candidates.
- Build 25 fix 2 (no menu row: GRAPHICS is full; sf6vr.ini `light_shafts`, default 0 hide, lab `lightshaft 0|1`): every 2 s
  in VR, every via.render.LightShaft in the scene gets Enabled false (only the ones the mod turned off are turned back on).
  Log `[SF6VR] LIGHTSHAFT N light shafts in the scene, N hidden now (VR)`. NOT verified (count could be 0 if the glare is
  bloom).
- Build 25 dinput8 sha256 4891156c3b5a25fef726ab7dfd2eb968683504144f00ff758af97e9af3119984, kept as
  `games\SF6VR\build\dinput8_build25_bank.dll` (not deployed: Steve asked for build only, Wo Long has RigB). Test plan for the
  next RigB slot: Metro City street fight with `catchup 0` vs `1` (fight frames per second, the fight clock against a wall
  clock, crashes), gym window view with `lightshaft 0` vs `1` (eye snapshots, LIGHTSHAFT count).

## 2026-12-05 00:00 local: build 25 tested on RigB, handed to RigA

Same game build (Steam 25071972, exe 1.0.0.34). Build 25 dinput8 sha256 4891156c3b5a25fef726ab7dfd2eb968683504144f00ff758af97e9af3119984
(`games\SF6VR\build\dinput8.dll`). Evidence: `evidence\SF6VR\2026-12-04\b25_*.jpg`, `ls_*.jpg`.

- World Tour street fight could not be started by script: "Press R while nearby someone you'd like to fight" did nothing
  with keyboard R (200-600 ms holds, next to several NPCs) or pad RB. Not solved; keys W/A/S/D/F work there.
- Used Avatar Arcade > Spar with a Master instead (World Tour fight, offline vs CPU, alley stage). Careful: on the Avatar Room
  screen R swaps to Random Avatar Match, which is online. Never press R there.
- To copy RigA's Metro City case (game ticking below 60 while MaxFps stays at the headset rate) a lab-only Lua,
  `games\SF6VR\tools\sf6_stall.lua`, busy-waits N ms in UpdateBehavior (command file `reframework\data\stall_cmd.txt`). It was
  removed from autorun after the test.

| Case (Avatar spar, 72 Hz headset) | Game ticks/s | Fight frames/s (mod count) | Game's stage_timer per s | Extra updates/s |
|---|---|---|---|---|
| No stall, catch-up on | 71.9 | 59.9 (12/s held) | - | 0.0 |
| Stall 14 ms, catch-up off | 41.7-42.0 | 41.7-42.0 | **42.0** (1391 to 1729 in 8.05 s) | 0 |
| Stall 14 ms, catch-up on | 41.1-41.8 | 59.9-60.1 | **59.9** (534 to 1014 in 8.02 s) | 18.2-18.8 |
| Stall 24 ms, catch-up on | 29.3-30.2 | 58.6-59.8 | - | 29.3-29.6 |

- Verified: catch-up brings the World Tour fight back to real time from 42 ticks a second down to about 30, measured by the
  game's own stage timer (gBattle.Game stage_timer, read by `sf6_probe.lua` dump). No crash in about 3 minutes of fights with
  catch-up switched on and off live, round end, continue screen and rematch fine. How it looks in a headset: not verified.
- Smooth motion in World Tour fights: SMOOTH lines show `poses 0.0/s, 0 fighters` in the Avatar spar, so the pose fill finds no
  fighters there (Versus: 2 fighters). At 72 the held frames (12/s) are not filled in World Tour fights. Not fixed; next item.
- Versus forced to MaxFps 40 (lab `maxfps 40`): the game itself ran 2 fight frames per tick, 80 fight frames a second, round
  timer 1.33x fast, with catch-up off and on alike (catch-up added 0). Same in the Avatar spar at MaxFps 40. So SF6 sizes its
  fight step from MaxFps, not real time: below the target it runs 1 frame a tick (slow), with a low MaxFps it rounds up (fast).
  The mod never sets MaxFps under 60 for players, so this only matters to lab tests: use the stall script, not `maxfps`.
- Versus at 72 (no stall): CATCHUP on, extra 0.0/s, 60.0 fight frames/s: zero difference from build 24.
- Light shafts: Metro City Downtown (Versus) has 4 via.render.LightShaft, all hidden and shown again on command, no crash
  (log `LIGHTSHAFT 4 light shafts in the scene, 4 shown again`). Result screen A/B (`ls_hide.jpg`, `ls_show.jpg`, diff
  `ls_diff.jpg`): no visible change, only UI pulse and breathing. Whether it removes the gym window glare: not verified (the
  gym is the World Tour prologue, not reachable on RigB's save).
- Metro City walking on RigB: 56.8-57.3 pairs a second at 72 Hz.
- Stereo by script (`stereo_check.py`, Avatar spar, snap_1796446842): 49 patches, vertical shift 0 px, horizontal -4 to -72 px
  (near objects shift more), both eyes from one tick (pairs with eyes from different ticks 0 in every SF6LAB line).
- Handed to RigA as build 25 (receipt deployed 2026-12-05 00:01). A second hand-off of the same files followed by mistake with
  the note "x" (same sha256, deployed 00:01:30); nothing changed on RigA from it.

## 2026-12-06: evidence clean-up

Cited images now live in `evidence\SF6VR\keep` (paths above repointed). Every other capture cited in this file before
2026-12-06 (wildcards, snapshot folders, b25_*.jpg except keep\b25_cu.jpg and keep\ls_diff.jpg) was deleted under RULES.md
"Cleaning up evidence"; the numbers and findings written here are the record. Log: `evidence\CLEANUP_LOG.md`.

## 2026-12-06: Steve's build 25 run on RigA (World Tour, Metro City)

RigA, Pimax Dream Air, 72 Hz, SteamVR 2.19.6, RTX 5090, Core Ultra 9 285K. Log
`evidence\SF6VR\2026-12-06\riga_20261206_160347_re2_framework_log.txt` (session 11:14:20 to 11:19:40 RigA time), fpsVR
`evidence\SF6VR\2026-12-06\fpsvr\History_1796555680.json` (11:14:40 to 11:19:45, AppKey 1364780). Steve: the fight felt like
normal speed but about 40 fps; World Tour still performs poorly.

| Part of the run | Pairs a second | Fight frames a second | Catch-up extra updates a second |
|---|---|---|---|
| Menus at start | 64-72 | - | - |
| Metro City walking (11:15:40 to 11:17:35) | 40.4-46.5, mostly 45 | - | - |
| Street fight (11:17:40 to 11:19:15, 19 windows) | 44.5-45.9 | **59.9-60.1** | 14.0-15.3 |
| Build 24 run, for comparison (2026-12-04) | walking 43-55, fight 36-43 | fight 32-43 | - |

- Catch-up worked for a whole street fight on RigA: 60 fight frames a second at 45 ticks. Still 0 held, and `0 fighters, poses
  0.0/s` in every SMOOTH line: smooth motion does not see World Tour fighters (same as RigB).
- fpsVR over the session: 21487 frames, 9200 reprojected (43 %), dropped 0; average app CPU 21.5 ms, GPU 14.5 ms (budget 13.9).
  Build 24 run: CPU 16.2 ms, GPU 10.5 ms, 25 % reprojected, but that run also held the 65-71 gym; this one is almost all Metro City.
- Late pairs about 110 per 5 s in Metro City; GPU interval per pair = pair interval (22 ms): render-side CPU bound as on
  2026-12-01, not GPU bound.
- Mod's own main-thread cost in Metro City: EYESYNC lists 7330-7390 meshes, 1.77-1.84 ms a tick (sync 0.04 ms a pass). In
  the menus it was 0.01 ms. Unknown whether the main thread or the render thread is the limit, so the gain from trimming it is
  0 to about 8 %.
- Not logged: the game's NPCs option (NPCNum 785) and the other graphics options. No crash, no errors except three "Failed to
  get primary camera" at start (normal during loading). REFramework's own menu opened for 2 s at start and closed (FWMENU).
