# Street Fighter 6 VR: brief for the new project

Written 2026-11-25 from a read-only look at the installed game on RigB (nothing launched) and public sources. **Phase 1 only.** Later phases are in `SF6_LATER.md`: do not open it until Steve says the performance gate has passed.

**This is a fresh start.** An earlier attempt was parked as "SF6 VR Attempt 1" (archived in `C:\VRLab\archive\SF6VR_attempt1\` and the GitHub repo `scubasteve2365/SF6VR-Attempt1`). Steve wants nothing carried over: **do not read, copy or borrow from the archive, that repo, or any notes or memory about attempt 1.** Work only from this brief, the master reference and Pragmata VR.

**Reversing pass: no**, because REFramework already exposes the RE Engine's camera, render path and type system (`STANDARDS.md` "Before Phase 1: the reversing pass" names SF6 as the example).

## 1. The game and the paths

| Item | Value |
|---|---|
| Game | **Street Fighter 6** (Capcom, 2023, new characters each season), Steam app **1364780** |
| Exe | `StreetFighter6.exe`, FileVersion **1.0.0.34**, 632,956,832 bytes, sha256 `26095ad815bca8c58205814348315f132e74a74650c63fe1b2801c752643627c`. Steam build **25071972**, updated 2026-11-09 (RigB, 2026-11-25) |
| RigB | `E:\SteamLibrary\steamapps\common\Street Fighter 6` (fully installed, 107 GB). Should be vanilla after attempt 1 is parked: check for `dinput8.dll` or a `reframework\` folder and tell Steve if any is there |
| RigA | `E:\SteamLibrary\steamapps\common\Street Fighter 6` (Steve, 2026-11-09). Steve plays on his own account there |
| Folder | `re_chunk_000.pak` (84 GB), `dlc\`, `D3D12\D3D12Core.dll` (Agility SDK 1.602.4), `amd_ags_x64.dll`, `steam_api64.dll`, `PartyWin*.dll` (Microsoft PlayFab Party: voice chat and online), `CrashReport.exe`, and the game's own `config.ini` (settings) |
| Saves | Steam cloud, under Steam's `userdata\<account>\1364780`. RigB uses the VR Lab account, so its saves are separate from Steve's |
| Engine | **Capcom RE Engine**, same family as Pragmata, RE2 to RE9, Monster Hunter Wilds, Dragon's Dogma 2 |
| Graphics API | **D3D12** (loaded at run time with the Agility SDK; `d3d11` and `dxgi` are in the import table) |
| Upscalers | **None.** No DLSS, FSR or XeSS DLL in the folder on 1.0.0.34. Write down whether the graphics menu offers any |
| Protection | Capcom's packed and protected exe (tiny `.text`, an encrypted `.xcode` section, entropy 8.0) plus **Denuvo** (widely reported since launch; no strings found on disk, as expected for a packed exe). REFramework loads anyway because it hooks through the engine's type system. Never patch protected code |
| Frame rate | **Fights run at 60 game ticks a second** whatever the frame rate setting (frame data is counted in frames). World Tour and Battle Hub could go higher in 2023. Check both on the current build |
| Online | Ranked, Battle Hub, Fighting Pass, news, crossplay, Capcom ID, PlayFab Party. Capcom treats mods as cheats online. Offline modes: Arcade, Versus, Training, Combo Trials, Story; World Tour: check whether it needs a connection |

## 2. What VR and modding work exists

- **praydog's REFramework** (github.com/praydog/REFramework, MIT) supports SF6, with nightly builds per game (`SF6.zip` at github.com/praydog/REFramework-nightly). praydog showed SF6 VR within days of launch in 2023: gamepad only, a front-row view, and the game camera still zooms and cuts for super moves. It also has a time scale feature for SF6.
- **PureDark's AFW** (his REFramework fork) has public builds for RE9 and Pragmata only. AFW is a Phase 3 question; see `SF6_LATER.md`.
- **Steve's Pragmata VR** (github.com/scubasteve2365/REFramework, branch `pragmatavr`, and `C:\VRLab\games\PragmataVR` on RigB) solved on this engine: synchronized two-frame native stereo, its own OpenXR quad menu (REFramework's menu is invisible in the headset under OpenXR), the HUD capture, Lua callbacks moved to C++ (Lua cost 5 to 9 ms a frame), never touching GUI objects from render threads, forced REFramework options on fresh installs. It also carries AFW hooks and a per-element HUD pipeline that Phase 1 does not need.

## 3. The approach (recommended, Steve confirms)

1. **Base: a lean fork of current praydog REFramework**, in the private repo `scubasteve2365/SF6VR` (empty at the start; seed `main` from praydog's master with remotes `praydog` and `steve_fork` for Pragmata). Port from Pragmata only what Phase 1 needs (the OpenXR quad menu, one HUD panel, the performance log lines, the forced options) as separate commits named in `FORK_NOTES.md`. Do not bring in AFW hooks, the per-element HUD pipeline or other later features: lean Phase 1 is the point of this fresh start. If mainline fails on SF6 where Pragmata's branch works (Pragmata's lesson: mainline gave a black world there), stop and put the choice to Steve with evidence.
2. **Native stereo**: REFramework's synchronized mode renders the two eyes on two engine frames from one game tick. Prove on SF6 that both eyes come from the same tick, by script.
3. **Fights at normal speed at 72 Hz** (Steve, 2026-11-09): the headset gets 72 new frames a second, the fight logic stays at 60 ticks a second. Two ways, tested in this order in the feasibility evening:
   1. **Time scale**: unlock the cap, render at 72, set the game's time scale to 60/72 (0.833). Works only if the fight logic advances by elapsed time. If it counts whole frames (likely), fights still run 20% fast.
   2. **Tick pacing**: 5 logic ticks per 6 headset frames; the 6th frame redraws the last state with a fresh head pose.

   Test by timing the round clock and a known move's frames at 60 and at 72 against a stopwatch or the game's own frame meter in Training mode. Note that synchronized stereo already needs two engine frames per headset frame (144 engine frames a second at 72 Hz): find out early how that interacts with the 60 tick fight lock.
4. **Block online in the mod** (Steve, 2026-11-09), in build 1, because RigA runs Steve's own account and Capcom treats mods online as cheats. Find the network layer (Steam networking, HTTP to Capcom servers, Capcom ID login, PlayFab Party) and make the game see itself as offline. Log every blocked call. A firewall rule on RigB is the backup (`SETUP_GUIDE.md`).
5. **No DLSS**: the game has no upscaler, so the Phase 1 upscaler item does not apply.

## 4. Things a fighting game changes (Phase 1 view)

- **The 60 tick fight lock** is the core design problem (section 3, step 3).
- **Input latency matters** to fighting game players: log it, never add a frame of latency silently.
- **The camera is the game's**: fights are seen from the side, with cinematic cuts for Critical Arts, Drive Impacts, intros and win poses. In Phase 1 the head pose sits on the game camera, as praydog's does. World scale and how the camera behaves in fights are Phase 2 choices for Steve.
- **Arcade sticks and hitboxes** are common and have no thumbsticks: "hold both sticks" can't open the menu on them (section 5).
- **Few HUD elements** (health, Drive and Super Art gauges per side, the timer): one HUD panel is fine for Phase 1.

## 5. Phase 1 table for this game: first pass

The new project keeps this table in `HANDOFF.md` and finishes it on RigB. "Needs Steve" items go to him with a recommendation before build 1.

| Phase 1 item | Status | Why |
|---|---|---|
| Native stereo solved | Applies | REFramework synchronized stereo; prove both eyes from the same tick on SF6 |
| DLSS in both eyes (only if the gate needs it) | Does not apply | No upscaler in the game |
| VSync off and frame limits off, mod's own cap at the headset rate | Applies | Together with the 60 tick fight lock (section 3) |
| Six VR-unfriendly effects off | Applies | The menu has Ambient Occlusion, Screen Space Reflections, Motion Blur, Depth of Field, Bloom; write down which of the six exist on day one and turn the rest off another way |
| RigB starting settings | Applies | |
| Game speed holds at 72 Hz | Applies, **the main feasibility item** | Fights at 60 ticks with the headset at 72 (section 3, step 3). World Tour checked too |
| Panel layer by runtime (Auto only) | Applies | |
| Logging (performance lines with maxima, VR start, GAMESET), render size check, non-blocking submit, CPU hygiene | Applies | No Lua in the per-frame path (Pragmata lesson) |
| Menu: open/close (both sticks 0.5 s, keyboard key) | Applies, **needs Steve** for arcade sticks | Recommend for build 1: the standard hold plus the Insert key (check SF6's bindings). A stick-friendly way (for example hold Start and Back 1 s) goes to Steve as a Phase 2 item |
| Menu: recenter (and once at start), explanation area, resolution, HUD Fixed / Follows head, HUD placement, menu placement | Applies | Own OpenXR quad (REFramework's menu is invisible in the headset). Styled like SF6's bold menus, no Capcom art copied. HUD is one panel |
| Xbox pad plus keyboard key | Applies | |
| Offline only, online blocked by the mod | Applies (in build 1) | Steve's decision; account safety on RigA (section 3, step 4) |

## 6. Risks

1. **60 tick fights in a 72 Hz headset**, multiplied by synchronized stereo's two engine frames per headset frame. If neither time scale nor tick pacing works, stop and put the numbers to Steve.
2. **Online pressure and account safety**: the block must work before build 1 reaches RigA.
3. **Protected exe and Denuvo**: REFramework's type system or call sites and vtables only.
4. **REFramework drift**: praydog mainline, PureDark's fork and Steve's `pragmatavr` differ. `FORK_NOTES.md` records what came from where.
5. **Seasonal patches**: record the build and exe sha256 with every finding.
6. Later-phase notes (AFW, alternate eye, fight camera, world scale, per-element HUD) are in `SF6_LATER.md`.

## 7. First steps for the new project

1. Steve checks attempt 1 is parked and the game folder on RigB is vanilla (`SETUP_GUIDE.md`).
2. On RigB when free (`lab.py SF6VR rigb`): create `C:\VRLab\games\SF6VR` from the kit's `lab.json`, seed the repo (section 3, step 1), check the exe still matches section 1, write down the full graphics menu, the frame rate options and the offline modes.
3. Feasibility evening in Training mode on a fixed stage: praydog's nightly SF6 build as the control, then our own build: both eyes from one tick, game speed at 72 Hz (time scale, then tick pacing), and where the game goes online. Report with both-eye snapshots and numbers.
4. Phase 1 build, with the online block.
5. RigB performance at 72 Hz in Steve's matched setup (`TESTING.md` "Making RigB measure like Steve's headset").
6. Build 1 to RigA through `lab.py SF6VR handoff`.
7. The performance gate.

## Sources

RigB read-only check 2026-11-25 (Steam manifest, exe version, hash, sections, imports, folder contents). The hub's 2026-11-09 research: praydog/REFramework and REFramework-nightly on GitHub, PC Gamer and Wccftech on SF6 VR (June 2023), Shacknews "PC graphics settings - Street Fighter 6", PureDark/REFramework releases.
