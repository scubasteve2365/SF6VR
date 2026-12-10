# SF6VR hand-off (RigB)

## Now (2026-12-10, about 03:00 UTC): v1.0.3 released

- Steve 2026-12-10 02:34 UTC: "ship up the changes weve made thus far". NPCs were already Few on RigA; no alternate eye ever;
  deeper reversing of the render path not committed to yet (estimated 20-40 % in Metro City).
- https://github.com/scubasteve2365/SF6VR/releases/tag/v1.0.3 (Latest). Zip SF6VR_v1.0.3.zip sha256
  1f4362f53364fe97f0f98c01275b2feb06bc709a95952c96a96a1e12bfa9ccdc, dinput8 ce9f9dcc042cdcd191e6676b849db78af5c2f81c8a6a24a838a736feaa431927
  (build 25 code + version v1.0.3 + ACTPROBE/KEYPROBE log lines only with sf6vr_lab_enable.txt). Tag v1.0.3 on build6 d9834512;
  main moved up to it. Actions workflows still disabled_manually, no new runs. Public download sha256 checked with no login.
  Release notes: release\RELEASE_NOTES_v1.0.3.md.
- Checked on RigB: install from the zip (extracted to a path with an apostrophe, brackets and an ampersand) and uninstall put
  the lab files back exactly; one launch with the lab file moved away: `VERSION SF6 VR v1.0.3`, `LAB commands off`, no
  KEYPROBE lines, Versus fight 60 fight frames a second by the game's clock (RigB's SteamVR was at 144 Hz then: 91 pairs,
  45.6 game ticks, catch-up 14 extra steps a second), eyes from one tick. Lab file restored.
- Not done: the menu pictures in docs (General tab) still show the v1.0 rows.
- Evidence: 0.1 GB.

## Now (2026-12-05, about 08:05 UTC)

- **Build 25 is on RigA** (receipt deployed), sha256 4891156c3b5a25fef726ab7dfd2eb968683504144f00ff758af97e9af3119984,
  `games\SF6VR\build\dinput8.dll` (also `dinput8_build25_bank.dll`). Mod commits local only (branch build6).
- Proven on RigB (RE_NOTES 2026-12-05): World Tour fight (Avatar spar) slowed to 42 ticks a second runs 42 fight frames a second
  with "Slow fights" Off and 60 with Catch up, by the game's own stage timer; holds to about 30 ticks. 72 Hz Versus unchanged.
  Stereo script clean. Light shafts hide and show with no crash; effect on the gym glare not verified.
- Not done: starting a Metro City street fight by script (R did nothing). Smooth motion finds 0 fighters in World Tour fights,
  so held frames at 72 are not filled there: next candidate fix.
- RigB released, SteamVR closed.
- **Evidence (2026-12-06, purge-when-used rule):** `evidence\SF6VR` is 0.1 GB (was 11.5 GB): logs, crash dumps, fpsVR json and
  `evidence\SF6VR\keep` (15 cited images, 2.3 MB). The 25 GB of lab snapshots in the game folder on E: were deleted. Lab tools
  now move snapshots into `evidence\SF6VR\<date>\snapshots`; the mod itself still saves player snapshots in the game folder
  (`reframework\data\snapshots`), which is right for players. Captures cited before 2026-12-06 by wildcard or folder (for
  example `2026-11-25\snapshots\snap_1795626020_*`, `2026-11-27\riga_*_snap_*`) are deleted; their findings are in RE_NOTES.md.

## Earlier (2026-12-05, about 01:30 UTC)

- **Build 24 worked for Steve:** he typed his name, finished the gym and walked Metro City. His report: Metro City walking is
  slow-ish (43-55 pairs a second at 72 Hz), the Metro City street fight runs in slow motion (36-43 fight frames a second, game
  CPU bound below 60 ticks), and the gym window light glares and flickers. Numbers: RE_NOTES 2026-12-04 evening.
- **Build 25 is a bank build, built, not tested, not deployed, not handed off** (Steve: build only, Wo Long has RigB).
  `games\SF6VR\build\dinput8_build25_bank.dll`, sha256 4891156c...9984; `games\SF6VR\build\dinput8.dll` is still build 24.
  Two changes, each with a setting and lab command: "Slow fights" Catch up (two fight frames on a tick when the fight falls
  behind real time; `catchup 0|1`), and light shafts hidden in VR (`light_shafts`, `lightshaft 0|1`).
- **Next RigB slot (when Steve frees it):** deploy build 25, Metro City street fight with catchup 0 and 1, gym window view with
  lightshaft 0 and 1, then hand off as build 25 only if proven.

## Now (2026-12-04, about 02:20 UTC)

- **Build 24 on RigA (deployed 2026-12-04 02:16 UTC, test build, not public):** keyboard now reaches the game in VR, for the World
  Tour character name box Steve could not fill. dinput8 sha256 1c51c231c42548ec697918a93faef42f361a5919fa53b66bde7aa8bf0a770a9a.
  Code: branch build6, local commits only (not pushed). Build 23 kept as `games\SF6VR\build\dinput8_build23.dll`.
  Two fixes (RE_NOTES 2026-12-03, `games\SF6VR
otes\keyboard_vr.md`): REFramework's own invisible menu forced closed at start
  and never taking keys in VR; SF6's `via.Application` Active kept on in VR while the game window is in front (it stayed false in
  VR, and SF6 drops keyboard input when it is false).
- Verified on RigB: keys alone drive title -> fight, the pause menu and World Tour entry in VR; control with the fix off shows Esc
  ignored. NOT verified: the name box itself (RigB's save already has an avatar) and the SteamVR keyboard.
- **Waiting on Steve:** type his World Tour name in build 24 (click or Alt+Tab to the game window first). Then `riga_logs`: look for
  `FWMENU ... set closed at start`, `[SF6VR] ACTIVE ... kept on`, and KEYS lines while he types.
- v1.0.2 = build 23 stays public and Latest. Older waits (World Tour fpsVR run, World Tour route pick, Quest 3 retest) still open.

## Before build 24 (2026-12-03, about 00:30 UTC)

- **v1.0.2 = build 23 is public and Latest** (2026-12-02, Steve: "publish v1.0.2"), and is on RigA. dinput8 sha256 bcc65bc9...,
  zip f1dc3d42...29cd. Code: branch build6, tag v1.0.2. RigB runs v1.0.2. No build work since.
- v1.0.3 attempt (lab only, branch lab-timing-v103): nothing left to win in the mod's per-eye code; the extra cost is in the game's own
  BeginRendering. Not released, not handed off.
- **Waiting on Steve:** (1) his World Tour play on RigA with fpsVR (Metro City NPCs Crowded vs Few, a WT street fight, "Outside fights" 60
  a second vs Headset rate), then read `riga_logs` and `riga_fpsvr`; (2) his pick of the World Tour route (NPC density first,
  deeper BeginRendering reversing, or alternate eye in World Tour only); (3) a Quest 3 / Virtual Desktop retest of the v1.0.1 fixes.
- Steve is moving to a new Claude account: full state in `MIGRATION_SNAPSHOT.md` (mod repo root, branch build6, and this folder).

## Earlier: where things stood (2026-11-29, about 21:00 UTC)

- **Performance gate passed** (Steve, 2026-11-29, after build 10). Later phases (SF6_LATER.md) are open, one feature per build.
- **Build 13 on RigA** (2026-11-29 night, dinput8 sha256 97512854..., branch build6): styled mod menu (SF6 palette, slanted tab
  and row plates, Barlow Semi Condensed OFL from PragmataVR, log MENUFONT), tabs General / Graphics / HUD / Mod Menu / Developer,
  Snapshot moved to Developer, Textures row and its code removed (Steve: no visible change). RigB Training: stereo dy 0, 72.0 pairs/s.
- Build 12: build 11 + "Fighter size" slider (30-400 %). Steve: works. Build 11 Screen filter: Steve: fixed.

- **Phase 3 closed for SF6** (Steve, 2026-11-30): alternate eye, AFW, frame generation and rebuilt stereo skipped (they fight the
  60-tick fight pacing); fixed foveated rendering skipped (SF6 is CPU limited: graphics settings gained about 2 % on RigB).
  Next: release prep (RELEASE.md). Leaf flicker parked (RE_NOTES 2026-11-30).

### Release v1.0.2 (2026-12-02 00:35 UTC, Steve: "publish v1.0.2")

- https://github.com/scubasteve2365/SF6VR/releases/tag/v1.0.2 (Latest, full release). Zip SF6VR_v1.0.2.zip sha256 f1dc3d42...29cd,
  dinput8 bcc65bc9... (= build 23). Tag v1.0.2 on build6 ee1a5176; main moved up to build6. Actions workflows still disabled
  (no new runs). Release notes: release\RELEASE_NOTES_v1.0.2.md.

### v1.0.3 attempt (2026-12-01 night): nothing to win in the mod's per-eye code

- Lab timing (branch lab-timing-v103): the extra 1.3 ms per eye is inside the game's own BeginRendering; the mod's per-eye VR work is
  0.15 ms and already once per pair. Not a camera-change cache miss (eyesame test) nor GPU pixel load. No v1.0.3 built for RigA; RigB
  back on v1.0.2. RE_NOTES 2026-12-01 night. Waiting on Steve: which of the remaining options (NPC density test in Metro City, deeper
  reversing of BeginRendering, alternate eye for World Tour only).

### World Tour VR cost, deeper look (2026-12-01 evening, read-only, no build)

- One VR eye in the WT gym costs 6.6 ms from start to present, and the two eyes run back to back (praydog's right eye waits for the
  left eye's render to finish), so a pair is 14.6 ms against 4.7 ms for a pipelined flat frame. BeginRendering carries about +1.3 ms
  of VR work per eye, the same in Training. Ranked wins (BeginRendering VR work first, up to ~83 fps in the gym) in RE_NOTES
  2026-12-01 evening. Metro City and a WT fight still unmeasured (gym tutorial step blocks scripted play). Waiting on Steve's call.

### v1.0.2 = build 23 (2026-12-01, World Tour fix), handed to RigA

- dinput8 sha256 bcc65bc9..., mod branch build6. Outside fights the game runs at the headset rate (no repeated frames, no render sync);
  fights unchanged. Game's "Limit World Tour Battles to 30 FPS" held Off (TypeId 742, 1 = Off). Two new menu rows: GENERAL "Outside
  fights", GRAPHICS "World Tour fights 30 FPS". RigB: WT gym 62 -> 69 fps, repeated frames 10/s -> 0; Training and Arcade 72.0 with 60
  fight frames. Not verified: Metro City, WT street fight. Release files in release\SF6VR still v1.0.1 (no zip until Steve says).
- Steve to test: World Tour walking in Metro City (smoothness, fps in fpsVR), a WT street fight (normal speed, smooth), Training/Arcade
  still fine, the two new rows.

### World Tour performance (2026-12-01, player report)

- World Tour gym on RigB in VR at 72 Hz: 62 frames a second (Training holds 72.0). CPU bound on the render side, not GPU
  (graphics settings and internal resolution change nothing). Mod costs found: render sync (+12 % when off, 69 fps) and build 1
  pacing outside fights (repeated pairs, camera at 60 inside 72). Proposed v1.0.2: outside Fighting Ground fights, render sync off
  and the game ticks at the headset rate (no extra pairs); force "Limit World Tour Battles to 30 FPS" off; then measure Metro City and
  a WT street fight. Details and table: RE_NOTES 2026-12-01.

### Release prep (2026-11-30)

- **Build 22 = v1.0.1 on RigA** (dinput8 sha256 72a5d2f6..., not released): Steady menu drawn in 3D (fixed in the room),
  Recenter resets head height and position, saved Picture applied at start. From Steve's Quest 3 test of v1.0. Release files
  in release\SF6VR updated (dinput8, README v1.0.1); zip and GitHub release only when Steve says.

- **Release v1.0** (2026-11-30, first published as pre-release v1.0-rc3, then made v1.0 at Steve's word): https://github.com/scubasteve2365/SF6VR/releases/tag/v1.0. Earlier: (Steve: "yes publish the private release"): https://github.com/scubasteve2365/SF6VR/releases/tag/v1.0-rc3, zip sha256 f090ecb3...9be299. Repo stays private; public only on Steve's word.

- **Build 21 = v1.0 candidate 3** (dinput8 sha256 343fa3d5..., sf6vr_eyesize.exe f8d2f819...): no restart on the first VR launch.
  The mod starts sf6vr_eyesize.exe from DllMain to ask the headset for the eye size before the game reads config.ini (own
  process, 20 s limit with no saved size, 6 s with one). Also fixes a headset switch (Pimax to Quest) the same launch. A
  missing config.ini is now made with WindowMode=Normal. The installer copies the helper too. RigB tests: RE_NOTES 2026-11-30
  "first launch without a restart". The "restart once" menu notice stays as the fallback when the headset does not answer.

- **v1.0 candidate on RigA as build 19** (dinput8 sha256 8751dd4816d1312016013f1d50c4b4491ff6c1610194e9671e49527989482205): build 18 + lab commands off unless
  reframework\data\sf6vr_lab_enable.txt exists (RigB has it) + VERSION v1.0 in the menu and log.
- Release folder: C:\VRLab\games\SF6VR\release\SF6VR (bat + PowerShell worker, README.txt, THIRD-PARTY-NOTICES.txt, files\,
  licences\); scripts and texts also in the mod repo under release\. Menu pictures: release\menu_pictures\menu_*.png.
- Tested on RigB: install finds the game through Steam, backs up non-mod files, checks SHA-256, removes the downloaded mark
  (zip extracted to a path with an apostrophe, brackets and an ampersand, files marked as downloaded); uninstall restores the
  backed-up files and offers the old config.ini; a broken runtime start (instance -2) leaves the game flat with the notice.
- Still to do before public: clean-install test (wipe and verify in Steam), Steve plays v1.0 on Pimax and Quest 3 (VD),
  private release, Steve installs from the download, then "make it public". No zip published yet.

### Phase 2 table (Steve's calls, 2026-11-29)

| # | Item | Status |
|---|---|---|
| 13 | Styled menu, tabs, debug rows out | build 13 (in build 14 on RigA), waiting on Steve |
| 14 | Steady fight camera option (ignore small pans) | build 14 on RigA (RigB: 0 px vs 6-22 px on small steps) |
| 15b | Letterbox bars in the walk-in intro (Steve) | build 15 on RigA (Letterbox row, default Off) |
| 15 | Foliage flicker between eyes (Genbu Temple cherry leaves, Steve snapshot snap_1795978990) | not fixed: per-eye dither noise on leaf edges (RE_NOTES 2026-11-29 late); several switches ruled out |
| 16 | Navigation click sounds, volume to Off | build 15 on RigA (Click volume, default Low) |
| 17 | Screen shake off by default | build 16 on RigA (Screen shake row, sets the game's own option) |
| 18 | Game speed at 90 and 120 Hz | RigB: 72: 60.0; 90: 59.0-59.7; 120: 58.4-59.3 (GPU-bound on RigB) |
| 19 | VR DID NOT START message | build 16 on RigA (seen working on RigB) |
| 20 | Picture row | build 17 on RigA (Auto / Steady / Panel) |
| 21 | Cutscenes on a flat panel | already so: movies are GUI "DemoMovie" turned into one flat world panel (RigB stereo: all dx -80, dy <= 2) |
| 22 | Load VR baseline / best performance buttons | build 18 on RigA (press A twice; best performance gains about 2 % on RigB, CPU bound) |
| - | HUD split | Steve: not needed, keep the HUD as is |
| - | Arcade stick menu chord | Steve: not needed |
| - | DualSense | Steve: skip |
| - | Texture sharpness | parked: streaming off changed nothing; props are authored low-res; no HD pack on Nexus |

- fpsVR orange CPU (Steve, build 12, 16:52-17:06): fpsVR CPU avg 16.2 ms, GPU 10.1 ms, 0 dropped of 63,321, 3.4 % reprojected;
  the mod log the same session: 72 pairs/s, late pairs 0 in most 5 s windows. RE Engine overlaps the game thread with the render
  thread, so SteamVR's begin-to-submit time spans more than one frame while frames still arrive on time. Not a missed-frame problem.
- Build 11 (dinput8 sha256 fb88ad07..., branch build6): build 10 + menu rows "Screen filter" (default Off: the main
  camera's CustomFilterBeforeTransparent held off, which was the gray win-screen filter) and "Textures" (default Full: texture
  streaming off, mip cut bias 0). RE_NOTES 2026-11-29 afternoon.
- Next: Steve's check of build 11 (win screen colours, textures up close); then build 12 = world scale slider (Steve asked).

## Before that (build 10)

- **Build 10 on RigA** (2026-11-29, dinput8 sha256 c34bb742..., branch build6 f03a30ac): build 9 + HUD depth flattened (gauges level,
  bottom gauges visible) + TAA forced on in SF6 (crosshatch gone). RE_NOTES 2026-11-29. Lab switches kept: hudz, hudoff, headyaw, guimat.
- Open from Steve's list: 3/5 menu highlight cut (cause not found), 2a/5 low-res textures, 1 hex pattern (maybe fixed by TAA).

## Before that (2026-11-28, about 02:30 UTC)

- **Build 9 on RigA** (2026-11-28 evening, sha e05c87e5..., branch build6 ea7026b7): eye sync fix + main menu fix (projection on the main camera only). Waiting on Steve. Earlier builds below.
  `build6` commit 5be1dc2e (build 5 + fade overlay fix + smooth motion + 120/144 Hz cap). Waiting on Steve's headset report.
- Smooth motion (Steve's option 2, `src\modsr\SF6Smooth.hpp`, menu row "Smooth motion", On by default): in fights the game ticks at the
  headset rate (61 to 120 Hz), `app.BattleFlow.Update` skipped by a real-time 60/s credit (1 tick in 6 at 72, 1 in 3 at 90), held ticks pose
  the fighters (`esf###v##` objects: joints + root) half a frame on after UpdateMotion. RigB with lab `fakehz 72`: 72.0 ticks, 60.0 fight
  updates, 12.0 held, 24 poses/s, 0.011 ms each, fight timer real time. Smoothness itself only judgeable in the headset.
- Not covered by smooth motion yet: projectiles (`Shot_*` objects), fighters' prop objects (`esf###v##_00` etc.), effects; above 120 Hz the
  build 1 pacing is used with the game capped at 90 (fights start; RigB GPU gives 36 ticks at 144 with full eye size, so slow there).
- RigB lab recipe (RE_NOTES 2026-11-28): null driver 144 (default); for a 72 Hz test use lab `fakehz 72` (or `pace 72` + `maxfps 72` for
  build 1 pacing). Null driver 72 on the 144 Hz virtual display gives 48 frames a second. Lab probe `tools\sf6_probe.lua`: hookcount,
  hcreport, hold, mtrace, interp.
- Next: read Steve's report (`riga_logs`, `riga_fpsvr`, SMOOTH lines); if fighters look smooth, consider projectiles/props; HUD on its own
  room-fixed panel (HUD tilt) still open.

## Build 9 headset issues (Steve, RigA, 2026-11-29)

Steve: build 9 "works pretty well". 5 snapshots, RigA log 2026-11-29 from 10:18 local (log header commit 22c713ce).
Pictures (left eye) in `C:\VRLab\evidence\SF6VR\2026-11-29\` (RigB), `riga_..._snap_<id>_left.jpg`; right eyes still on RigA.
Steve's flat-monitor reference for issue 2: `steve_flat_reference_hud.png` there (HUD gauges level and full width).
Build 10 tries 1, 2b, 2c and 4. See RE_NOTES 2026-11-29.

| # | Snapshot | Issue (Steve's words, shortened) | Status |
|---|---|---|---|
| 1 | snap_1795965810 (result screen) | Pink-purple hexagonal mesh filter over the screen after a fight. Fine flat, but in VR it is glued to the headset. Wants it disabled. | build 11: fixed on RigB (Screen filter Off holds the game camera's CustomFilterBeforeTransparent off) |
| 2a | snap_1795965896 | Sign behind the hairy-chested fighter is very low texture, obvious in VR. | build 11: Textures Full (streaming off, cut bias 0); sharpness for Steve to judge |
| 2b | snap_1795965896 | Thin pink sliver near the fighter's foot and the "0": should be a gauge (bottom gauges). | fixed (Steve, build 10) |
| 2c | snap_1795965896 | Top gauges canted/tilted, should be level (see flat reference). May be what breaks the bottom gauges (2b). Same as the open "HUD tilt" item above. | fixed (Steve, build 10) |
| 3 | snap_1795965934 (in-game graphics menu) | Highlighted row (Ambient Occlusion) cut off on the left; where it cuts depends on head position. | fixed (Steve, build 10) |
| 4 | snap_1795966020 (fight) | Grid / crosshatch shadow pattern on skin and the shirtless fighter's pants. Common in REFramework VR mods, solved in some Resident Evil mods (Steve does not remember how). Not a deal breaker. | fixed (Steve, build 10) |
| 5 | snap_1795966281 | Menu clipped like 3. Low-res texture on the blue car in the background (same family as 2a: wants low texture issues gone). | menu fixed (Steve, build 10); car texture: see 2a |

## Earlier (2026-11-26, about 03:00 UTC)

- **Build 1 handed to RigA**: `dinput8.dll` sha256 `88fbec8204c7bba9008ff299d9654cdcbc9f0bf168f6b6ddbd9b0a4ad704d992`, mod repo
  github.com/scubasteve2365/SF6VR branch `build1` commit b0c3a2a0, plus praydog's `openxr_loader.dll` (nightly 01451 VR.zip,
  sha256 c0c3af37...). Steve decided on 2026-11-25 (thread): Insert = mod menu (REFramework's own menu moved to F2), the mod always takes
  the offline path, 60-tick pacing everywhere, praydog's base with our own eye-size fix. Some of his headsets run at 90 Hz.
- What build 1 does (each verified on RigB 2026-11-26, notes in RE_NOTES.md): eye size = headset's (game set to windowed and
  NormalWindowResolution at startup); tick pacing (72 and 90 Hz: pairs = headset rate, 60.0 game ticks, 60.00 fight frames); render sync;
  online block (no CAPCOM ID dialog, 0 TCP); mod menu on a quad (Panel) or in the eyes on Virtual Desktop (Steady, tested by lab switch only);
  HUD Fixed / Follows head with placement (moves praydog's game HUD plane); effects off at VR start; SPEED, PERF, GAMESET, PICTURE,
  ONLINE, EYESIZE, MENU, RECENTER log lines; automatic recenter 3 s after focus.
- Not in build 1 yet / not verified: GPU time per frame in the PERF line (only CPU-side pair timing), the Steady menu on a real Virtual
  Desktop, the menu's look in a real headset (RigB can't show quads), DualSense, keyboard keys reaching the game in VR (lab tool only),
  the Multi Menu "Log in?" path with the block, World Tour.
- RigB lab state: game config at about Medium (backup `evidence\SF6VR6-11-25\config.ini.before_medium`), REFramework resolution
  0.817 (Steve's Pimax eye 3432x2984 on the fake headset), probe `reframeworkutorun\sf6_probe.lua` present (lab only, never handed off).

## Lessons learned check (LESSONS_LEARNED.md v1.5, before build 1 hand-off)
| Entry | SF6VR build 1 |
|---|---|
| HDR on: black menus | praydog's code turns HDR off every frame in VR; eye copy is 8-bit (format 28 seen). Not tested with HDR on |
| 32-bit -51 / -32 add-on | Not applicable (64-bit). The -32 retry without add-ons is not in build 1 (Phase 2) |
| VR fails silently | Not in build 1 (Phase 2 item); the log shows the OpenXR error |
| Head moved from recenter point | Nothing in the mod uses the head offset except the menu anchor (placed on open) |
| Panels shear on Virtual Desktop | Auto picks Steady (eye images) on VDXR, quad elsewhere |
| DualSense menu combo | Not in build 1 (Phase 2) |
| Game speed changes with refresh rate | Pacing: 60 ticks at 72 and 90 Hz verified; SPEED line logs it |
| Headset slower than reported | Cap follows the highest steady rate; not tested with throttling |
| Game turns VSync/cap back on | VSync stays off (praydog every frame); MaxFps set to the headset rate every tick |

## Phase 1 table (brief section 5, finished on RigB)

| Phase 1 item | Status | Evidence or reason |
|---|---|---|
| Native stereo solved | Applies, proven on praydog's base | Both eyes from one game tick in every pair (0 mismatched pairs, script check: vertical 0 px, parallax right sign). Eye size is wrong (next row) |
| Render exactly the eye size | Applies, **broken in mainline on SF6** | Eyes come out 1920x1080 (window size) instead of 3432x2984; resize retry floods the log. Build 1 must fix it |
| DLSS in both eyes | Does not apply | No upscaler in the game (menu and folder) |
| VSync off, frame limits off, mod's own cap at the headset rate | Applies, changed for SF6 | VSync is off in the game. The game's frame limit can't be fully lifted: MaxFps 600 freezes the fight clock in VR. The mod sets MaxFps to the headset rate and paces itself |
| Game speed holds at 72 Hz | Applies, **feasible** | Tick pacing + MaxFps 72: 72 stereo pairs, 60.0 ticks, 60.00 fight frames a second. Time scale ruled out |
| Six VR-unfriendly effects off | Applies | AO, SSR, motion blur, bloom have options (bloom in quality levels, `BloomEnable` in config.ini). No chromatic aberration or film grain option seen. REFramework already forces motion blur, lens distortion, lens flares, volumetrics, TAA off |
| RigB starting settings | Applies | About Medium; no DLSS |
| Panel layer by runtime (Auto only) | Applies | From Pragmata |
| Logging, render size check, non-blocking submit, CPU hygiene | Applies | No Lua per frame (the probe is lab only) |
| Menu open/close | Applies, **needs Steve** | Hold both sticks 0.5 s plus a key; key choice below |
| Recenter, explanation area, resolution, HUD Fixed/Follows head and placement, menu placement | Applies | Own OpenXR quad menu from Pragmata. SF6's HUD is drawn into the 3D view today: capture to one panel |
| Xbox pad plus keyboard key | Applies | Note: keys don't reach the game while REFramework's VR runs in the lab; pad does |
| Offline only, online blocked by the mod | Applies, **needs Steve** (how strict) | Every launch offers "Don't use CAPCOM ID and play offline"; offline mode had no TCP connections |

## Decisions for Steve (asked 2026-11-25)

1. Menu key. Recommendation: Insert opens the mod menu; REFramework's own menu moves off Insert (it is invisible in the headset and
   took every key when it opened in the lab). SF6's keyboard bindings still to be checked for Insert before build 1.
2. Online block. Recommendation: the mod always picks "Don't use CAPCOM ID and play offline" at start, hides "Agree and play online",
   blocks the online tiles and the network calls behind them, and logs each block. Firewall rule as backup is Steve's hands.
3. Tick pacing everywhere. Recommendation: the game logic runs at 60 ticks a second in VR everywhere (fights, menus, World Tour), the
   headset gets 72 pairs (5 ticks fill 6 headset frames). Menus would run at 60 instead of the game's 120 menu setting.
4. Base. Recommendation: stay on praydog's mainline (it works on SF6, unlike Pragmata's black world), port only the Phase 1 pieces from
   Pragmata, and fix the eye size in our fork.

## Lessons learned check (LESSONS_LEARNED.md v1.5)
Not done yet; due before the first hand-off.

## What Steve should test next
Build 25 (2026-12-05): a Metro City street fight (should now run at normal speed even when Metro City is slow; mod menu GENERAL
"Slow fights" Off brings the old slow motion back for comparison), and the gym window light (glare or flicker still there?).
Also: does a World Tour fight look smooth or slightly stuttery at 72 (smooth motion does not fill World Tour fights yet).
Build 24 (2026-12-03): World Tour character creation, type the name with the keyboard and with the SteamVR keyboard; also check
W/A/S/D and F move the game menus in VR. Earlier list:
(Updated 2026-12-03.) v1.0.2 on RigA: World Tour Metro City walk with NPCs Crowded, then Few; one World Tour street fight (normal
speed, smooth); "Outside fights" at "60 a second" for a minute to compare; Training/Arcade still 72 with the two new rows. fpsVR running.
Then v1.0.2 on Quest 3 through Virtual Desktop (Steady menu fixed in the room, Recenter height, Picture saved).

- Steve 2026-11-28: 144 Hz does not need testing for SF6. Test rates: 72 and 90 Hz.
