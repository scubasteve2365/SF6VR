# SF6VR migration snapshot

Written 2026-12-03 (about 00:30 UTC) on RigB, read-only apart from the notes, for Steve's move to a new Claude account.
A new project on the new account can carry on from here with nothing lost. Nothing new was built for this snapshot.

Where this file lives:

```
RigB: C:\VRLab\games\SF6VR\mod\MIGRATION_SNAPSHOT.md   (mod repo scubasteve2365/SF6VR, branch build6)
RigB: C:\VRLab\games\SF6VR\MIGRATION_SNAPSHOT.md       (lab repo scubasteve2365/VRLab, branch claude/project-thread-ej8qwn)
```

Note: the mod repo scubasteve2365/SF6VR is **public** (since v1.0, 2026-11-30), so this snapshot on branch build6 can be read by anyone
who opens that branch. The lab repo scubasteve2365/VRLab is private and holds the same file.

## 1. Project instructions (word for word)

The project's instructions field, as it was on 2026-12-03:

~~~~text
This project is Street Fighter 6 VR: Steve's VR mod for Street Fighter 6 (Steam, app 1364780), Capcom's RE Engine, D3D12, built on praydog's REFramework, with Steve's finished Pragmata VR (same engine) as the engine reference. Steve's GitHub handle is scubasteve2365. The repo is github.com/scubasteve2365/SF6VR (private, empty at the start). Lab name: `SF6VR`.

**Fresh start.** An earlier attempt ("Attempt 1") was parked and archived (`C:\VRLab\archive\SF6VR_attempt1\` on RigB and the repo `scubasteve2365/SF6VR-Attempt1`). Steve wants nothing carried over: never read, search, copy or borrow from the archive, that repo, or any notes or memory about attempt 1. If you come across attempt 1 material, leave it and tell Steve. Pragmata VR is not attempt 1: read it freely.

**Read first, in this order, before any work:**
1. `SF6_BRIEF.md`: paths, exe, engine, protection, what exists, the approach, the fight timing problem, the Phase 1 table, risks, first steps.
2. The VR modding reference. The master copy is `C:\VRLab\reference\standards\` on RigB; read it there. If RigB's `README.md` is older than version 2.9, read the folder `reference/standards/` on GitHub `scubasteve2365/VRLab`, branch `claude/reference-v1.4`, instead. Read `README.md`, `RULES.md`, `LESSONS_LEARNED.md`, and only these parts of `STANDARDS.md` "Phased baseline": "Phase 1: build 1", "The performance gate", and the Phase 1 parts of "Item details, all phases" (plus the parts of "Mod menu standard" and "HUD standard" Phase 1 uses). Then `TECHNIQUES.md` "Stereo and rendering" and "Performance plumbing", and `TESTING.md` "Performance and measurement". The rest when you reach that subsystem. Where the reference and this project's notes disagree about SF6, this project's notes win.
3. Pragmata VR, the engine reference: `C:\VRLab\games\PragmataVR` on RigB (its notes and `mod\`, the `pragmatavr` branch) and github.com/scubasteve2365/REFramework, branch `pragmatavr`. Pragmata is finished and its menu is frozen: read it, never change it. Take only what Phase 1 needs from it.
4. `HANDOFF.md` in the repo, once it exists.

Do not read `SF6_LATER.md` until Steve says the performance gate has passed.

**Goals (non-negotiable unless Steve changes them):** native stereo solved first and always available; gamepad, seated, no motion controls; OpenXR, works on Pimax (SteamVR) and Quest 3 (Virtual Desktop) out of the box; the headset gets frames at its own rate (72 Hz is Steve's default) while the game's 60 Hz fight logic is never sped up or slowed down; online access blocked by the mod itself; an in-headset mod menu as the only tuning interface; HUD fixed in the room; offline single player only; one zip and one bat installer. Later phases, not build 1 work: alternate eye, PureDark's AFW, world scale and the fight camera choices, per-element HUD, DualSense, the Picture row, the settings buttons.

**Phases:** Build in phases (`STANDARDS.md` "Phased baseline"). Build 1 is native stereo plus the basic mod menu (open/close, recenter, explanation area, resolution, HUD mode and placement, menu placement), the Phase 1 settings, fights at normal speed at 72 Hz, and the mod's online block. Nothing else goes in until native stereo holds Steve's rate (72 Hz) in his headset and he says it is dialed in. Then the rest goes in one feature per build, each measured on and off against the budget. Do not read `SF6_LATER.md` or build anything from it before the gate passes. The brief's section 5 has the first pass of the Phase 1 table: keep it in `HANDOFF.md` and put every "needs Steve" item to him with a recommendation.

**Reversing pass:** none. REFramework exposes the RE Engine's camera, render and type system, so no Fable hook map is needed. Any hook of our own outside REFramework's type system uses a signature scan and is recorded in `RE_NOTES.md`.

**How we work:**
- Claude builds and tests on RigB (the lab PC, `C:\VRLab`, Claude Code with a shell, reached through Remote Control). The lab rules are in `C:\VRLab\CLAUDE.md` on RigB. Every game action goes through `C:\VRLab\tools\lab.py SF6VR <command>`. Steve tests in a real headset on RigA, and builds reach RigA only through `lab.py SF6VR handoff`.
- **RigB is shared** with other games' sessions, one game at a time. Launch only through `lab.py`; if `launch` refuses because another game is running or holds the claim (`C:\VRLab\rigb_claim.json`), do work that needs no game and check again every 5 minutes with a scheduled reminder. `lab.py SF6VR rigb` shows who has it, `lab.py SF6VR release` frees it when you are done for a while. Never stop or close another session's game. RigB borrows SF6 through Steve's Steam Family: never launch it on RigB while Steve plays it on RigA. Full rule: `RULES.md` "Sharing RigB".
- Game paths: RigB `E:\SteamLibrary\steamapps\common\Street Fighter 6`. RigA `E:\SteamLibrary\steamapps\common\Street Fighter 6`. Exe `StreetFighter6.exe`, version 1.0.0.34, Steam build 25071972. Capcom patches every season: record the build and exe sha256 with every finding in `RE_NOTES.md`.
- Changes to the global standards or other shared RigB files go to Steve's `scubasteve2365/VRLab` repo first, then onto RigB. Steve has approved those pushes in advance.
- Feasibility first: a dead end should cost an evening, not two weeks. Evidence or "not verified". Probe read-only, then a zero-difference control, then the change. Check stereo by script. About three launches with no progress: stop and look at references.
- Test in Training mode on a fixed stage first. Keep `FORK_NOTES.md` of what came from praydog, PureDark and Pragmata. Keep `HANDOFF.md` current at the end of every work block, and commit and push after every working step (RigB is not a backup).
- The exe is protected (Capcom anti-tamper and Denuvo): hook through REFramework or call sites and vtables only, never protected bodies, never touch the DRM. If the game wants to go online or shows anti-cheat, stop and ask Steve. Never test online modes. Capcom treats mods online as cheating, and RigA runs Steve's own account.

**Writing for Steve:** he reads on his phone. Outcome first, short, plain words, no em dashes, tables for numbers. Windows paths in a code block with which PC they are on. Commands he must run: numbered, each in its own PowerShell code block, with what he should see. Full files with real paths, never placeholders. Warn before anything that may trigger Windows Defender. Publish only as scubasteve2365, MIT, crediting praydog (REFramework) and PureDark if his work is used. No release zip until Steve says a build is tested and will be shared. Claude does not draw or edit the game's characters or key art.

**Approvals:** anything outside `C:\VRLab`, the Steam library or SteamVR settings is Steve's call (installs, drivers, firewall, accounts, repo visibility). Releases only when he says ship.

**Other games** have their own projects. The "VR Mods Management" project is the hub for scouting new titles and the unified reference. If you learn a lesson that applies to every mod, tell Steve so it can be added to the master reference on RigB.
~~~~

Facts in the instructions that have since changed (for the new project to update): the repo is now **public** (Steve, 2026-11-30);
the performance gate **has passed** (Steve, 2026-11-29, build 10), so `SF6_LATER.md` may be read; Phase 3 is closed (Steve, 2026-11-30).

## 2. Project memory (word for word)

### 2a. The project's memory (MEMORY.md of the claude.ai project, as of 2026-12-03)

~~~~text
# SF6VR project memory
- Steve: free RigB for other game agents when pausing; when RigB isn't free, check every 10 min.
- Steve (2026-11-27): no need to ask before running SF6 on RigB; rely on Steam's in-use check (Steam Family blocks it if he's playing on RigA).
- Steve's Pimax has no 60 Hz or 120 Hz mode. He doesn't want headset smoothing for now.
- Steve (2026-11-28): no need to test 144 Hz for SF6.
- Steve (2026-11-29): native stereo dialed in, PERFORMANCE GATE PASSED (build 10). SF6_LATER.md may now be read.
- Steve likes snapshots shown one per message, numbered, full size (no grids).
- Steve (2026-11-29): GitHub Actions workflows inherited from REFramework are disabled in SF6VR (they burned the monthly allowance). Never re-enable them or add push-triggered workflows; build locally on RigB. Any added workflow runs only by hand or for a release.
- Phase 2 calls (2026-11-29): no HUD split, no arcade stick support, no DualSense, textures parked, leaf flicker parked.
- Steve (2026-11-30): Phase 3 closed for SF6. Keep the sf6vr_eyesize.exe helper (deleting it falls back to one restart).
- 2026-11-30: v1.0 RELEASED PUBLIC by Steve (repo public, release v1.0 not pre-release). Quest 3/VD not yet tested (noted in README). Buy Me a Coffee: https://buymeacoffee.com/scubasteve2365 (goes in READMEs, release notes and announcement posts).
- RigB safety check needs Steve's own words in the working thread for release/publish changes.
~~~~

### 2b. RigB's Claude Code memory files that apply to SF6VR

Folder (RigB): `C:\Users\vrlab\.claude\projects\C--VRLab\memory\`. That folder belongs to RigB's Claude Code login and is shared by every
game; these are the SF6 file and the lab-wide feedback and reference files. Other games' state files (pragmata-vr.md and so on) are not
copied. The SF6 file `sf6-vr.md` stops at build 9 (2026-11-28); HANDOFF.md and section 4 below are newer.

#### sf6-vr.md

~~~~text
---
name: sf6-vr
description: "SF6VR (fresh attempt) state: repo, build, feasibility results 2026-11-25, decisions pending with Steve"
metadata:
  node_type: memory
  type: project
  originSessionId: 91941674-49d7-5006-b3b4-63bb546ca331
  modified: 2026-11-25T17:12:15.404Z
---

Street Fighter 6 VR, fresh start (never read attempt 1: archive\SF6VR_attempt1 or repo SF6VR-Attempt1).

- Repo github.com/scubasteve2365/SF6VR (private), local `C:\VRLab\games\SF6VR\mod`. `main` = praydog master 22c713ce;
  `feasibility` = lab-only code (SF6Lab.hpp). Lab files on VRLab branch `claude/project-thread-zlt1a0` (committed with a temp
  index so other sessions' dirty tree is untouched).
- Build: `games\SF6VR\tools\build_release.bat`; deploy copies `games\SF6VR\build\*`.
- Feasibility 2026-11-25 (exe 1.0.0.34, build 25071972): fight logic = 1 fight frame per engine tick, time scale useless;
  praydog's two-pass stereo gives both eyes from one tick; tick pacing (extra pairs from the same tick) + MaxFps 72 gives
  72 pairs, 60.0 ticks, 60.00 fight frames/s. MaxFps 600 freezes the fight clock in VR. Mainline eye images stay 1920x1080
  (window size), must fix in build 1.
- Lab driving: keys don't reach the game while REFramework VR runs; use the pad with 1.5 s lead-in and 250 ms holds
  (`to_game.py --vr --versus`). Every launch asks Capcom ID: pick the third row, offline.
- Steve 2026-11-25 "move forward": recommendations accepted (Insert = mod menu, REFramework menu off Insert; mod always picks offline + blocks online; 60-tick pacing everywhere; praydog base + own eye-size fix). He noted some headsets run 90 Hz: pacing ratio handles it (3 pairs per 2 ticks), test 90 once build 1 pacing is in.

**Why:** the next thread must not redo the feasibility or re-ask these. **How to apply:** read `games\SF6VR\HANDOFF.md` first;
related [[pragmata-vr]], [[keep-advancing]].

Build 1 progress (night of 2026-11-25 Eastern), mod branch `build1` at 91984176: eye size fixed (mod sets WindowMode=Normal and
NormalWindowResolution = eye size at startup, `src\SF6Startup.hpp`), pacing follows the headset (72 and 90 Hz verified in fights),
render sync added (eye mismatch seen once at 90 Hz, not reproduced in 32 pairs). Next: online block (auto offline choice), Pragmata menu
(Phase 1 rows), one HUD panel, effects off, perf lines, RigB run, hand-off. Lab: never press pad buttons during the splash (black screen).
Build 1 handed to RigA 2026-11-26 ~03:00 UTC (deployed): dinput8 sha 88fbec82..., mod commit b0c3a2a0 (branch build1). Online block =
skip app.LoginManager.StartContext + call <StartRebeAccountConfirm>b__178_1 (offline path). Menu = ImGui window copied to an OpenXR quad
(Steady paste into eyes on VDXR). Waiting on Steve's headset report; then read riga_logs + riga_fpsvr.
Paused by Steve 2026-11-25 ~11pm Eastern (his usage limit): no SF6 work and no schedule until after his reset at 10 AM 2026-11-26 and he says to resume.
Build 2 on RigA 2026-11-26 (sha 755dc89d): Steve's build 1 showed a small corner picture = eye size race + missing NormalWindowResolution line; fixed with eye-size cache + restart notice.
Lab note 2026-11-27: SF6's CrashReport.exe (game folder) stayed open on RigB after a lab stop on 2026-11-26 14:02 and made Steam show SF6 in use, blocking Steve on RigA. After every SF6 stop on RigB, check for and close SF6's CrashReport.exe. Don't launch SF6 on RigB until Steve says he's done testing build 2.
Build 3 on RigA 2026-11-27 (sha ad9e851c): build 2 hung at start on RigA (startup OpenXR query); build 3 has no startup query, eye size saved at VR init. Untested on RigB.
Steve 2026-11-27: no need to ask before using SF6 on RigB; rely on Steam's in-use check (it refuses to launch if he is playing). His Pimax has no 60 Hz or 120 Hz mode (72/90 only). No headset smoothing for now.
Fractional battle step test (2026-11-27): writing gBattle.Chronos.DeltaTime before the tick is overwritten (game recalculates in app.BattleChronos.UpdateDelta). Next: lab probe `bdt2` sets it right after UpdateDelta, not yet measured. Lab driving into fights is unreliable (menus remember the last choice): use the main menu's X = Training Mode shortcut and add a fight-clock reading that works in Training. One game crash 2026-11-27 14:06 while loading a fight (exe+0x6F4F100, dump in evidence\SF6VR\2026-11-27\crash_1406), cause unknown.
2026-11-27 later: fractional step not measured; fight sim is whole frames + fixed point (nBattle.cWork pos/speed via.Sfix3), so it likely won't work. Dependable lab path to Training: title A, main menu X (Training Mode shortcut), A presses, then A to close the popup. Waiting on Steve: finish the step test vs start in-between-frame (bone pose interpolation) feasibility; recommended interpolation.
Steve 2026-11-27: chose #2 (in-between frames / bone pose interpolation, feasibility first) but HOLD: do not start until he gives the go-ahead (maybe overnight; other mods have priority).
Interp feasibility probe built on mod branch 'interp' (SF6Interp.hpp: fighters / lift / snapextra lab commands), plan in RE_NOTES. Not run: waiting on Steve's go-ahead to use RigB.
Interp gate test 2026-11-27 not completed: raw joint array reads 0 on SF6 (use managed via.Transform API), a black UI panel blocked the fighters in Training/Versus in two runs, dashboard stole focus once. Probe on mod branch 'interp'.
2026-11-27 evening: black panel = SF6 GUI 'fade' (add to praydog's keep-as-overlay list in build 6). Training via X now stalls (battle never starts) even on build 5. Next: bone test at Character Select (Versus path).
Bone gate test 2026-11-27: lifting fighter transforms before the extra pass did NOT change the extra-pair picture (render data prepared in the tick). Interpolation needs the render prep re-run or blending inside the tick's motion step. Character Select path via Versus works; hide the SteamVR dashboard before every lab press.
Steve 2026-11-28: chose option 2 for smooth motion: 72 game ticks, fight advances on 60 (hold the battle update 1 in 6), in-between ticks pose fighters halfway (motion layer frames fractional, positions blended). Step 1: find the per-tick battle update method.
2026-11-28 (RigB evening 11-27): fight stalls were RigB's null driver at 144 Hz (MaxFps 144 freezes fights), not the mod. Lab 72 Hz: null 144 + lab `fakehz 72` (virtual display has no 72; null 72 on it gives 48 fps). Build 6 on RigA (sha b3db0915..., mod branch build6 5be1dc2e): smooth motion (hold app.BattleFlow.Update by real-time 60/s credit, half-frame joint+root poses on held ticks, menu row Smooth motion), MaxFps capped 90 above 120 Hz, fade overlay fix. Waiting on Steve's headset report.
Steve 2026-11-28: no need to test 144 Hz for SF6 (72 and 90 only).
Build 7 on RigA 2026-11-28 (sha 70008669, branch build6 f14d85bc): fighters posed at every tick's real time, menu Smooth motion Off/Predict/Blend. Steve's build 6 run held 72.0 (fpsVR 0 dropped). Waiting on Steve.
2026-11-28 00:00: Steve's eye swim = right eye draws fighters' skinned pose from another tick (lift test, RE_NOTES). Re-running RenderDynamics/LockScene/PrepareRendering/UpdateJointExpression before the right eye did not fix it.
2026-11-28 morning: right eye = previous tick for all moving objects (left current). Extra BeginRendering fixes it but hangs; render-frame counter edits crash; AFR freezes fights at MaxFps 144; delayrender 0 partial. Asked Steve which path.
2026-11-28 midday: Fable pass 1 and 2 done (FABLE_SCENE_BUFFER.md); every lead tested, right eye still one tick stale; per-mesh copy is in protected EntityRenderer jobs. Asked Steve: park vs other route.
Build 8 on RigA 2026-11-28 (sha 9bebb083, branch build6 7ec4b604): EYE SYNC FIX (mesh+0x2bc/+0x2c0 palette offsets copied from the tick's first BeginRendering to later ones). Ramp test 0 px vs 17-19 px. Waiting on Steve.
Build 9 on RigA 2026-11-28 evening (sha e05c87e5, branch build6 ea7026b7): build 8 + main menu fix (headset projection on primary camera only; menu panels via Cam_RenderTarget FOV 20). Waiting on Steve.

~~~~

#### keep-advancing.md

~~~~text
---
name: keep-advancing
description: "Steve wants sessions to keep working whenever RigB is free, not stop and ask whether to proceed"
metadata:
  node_type: memory
  type: feedback
  originSessionId: e6e1409e-9f36-5cc0-858e-a4326f7a64ee
  modified: 2026-11-10T03:18:56.653Z
---

Keep advancing the work whenever RigB is free. Do not end a block with "say go for the next step"; start the next planned step yourself. Stop only for decisions that are truly Steve's (goals, anything outside the lab, online or anti-cheat prompts, legal agreements).

**Why:** Steve, 2026-11-10: "The subagent keeps stopping and asking if they should proceed. If RigB is available then please keep advancing."

**How to apply:** after reporting a result, continue straight into the next step on the plan. Report progress on the checklist, and message only with results, blockers or real decisions.

~~~~

#### fix-without-asking.md

~~~~text
---
name: fix-without-asking
description: Steve does not want approval requests for fixes; ask only when there is a real option for him to pick or a risk
metadata:
  node_type: memory
  type: feedback
  originSessionId: a5a7787c-6468-581d-a5db-44fe259d8f71
  modified: 2026-11-12T03:12:55.857Z
---

Fix failures and do agreed work without asking Steve to approve each fix. Ask only when there is an option that needs his input, or when a step is risky (outside the lab, online, legal, hard to undo).

**Why:** Steve, 2026-11-10: "please don't ask me to approve to fix things unless there is an option that needs my input or if it's risky for some reason". This also overrides "don't change the mod until I say go" wording in earlier requests once he has said go.

Repeated 2026-11-12 (EnshroudedVR, RigA black screen): "You do not have to keep asking me for permission ... Address the fix, and then keep progressing on the todo list." Ending a report with "shall I go on?" counts as asking: don't.

**How to apply:** report what was found and what was fixed in the same message; put real choices in front of him with a recommendation. See [[keep-advancing]].

~~~~

#### status-line-in-updates.md

~~~~text
---
name: status-line-in-updates
description: End every update to Steve with "Still working: next is X" or "Stopped: waiting on you for Y"; don't say "RigB is released" unless really stopped
metadata:
  type: feedback
---

End every update to Steve with one plain line: either "Still working: next is X" or "Stopped: waiting on you for Y". Don't write "RigB is released" in an update unless the work has really stopped (it reads as stopping). In the checklist, ✱ (the pulsing icon) means the step is being worked on right now.

**Why:** Steve (2026-11-14, WoLongVR) couldn't tell from frequent updates whether the session was still working or waiting for him.
**How to apply:** every thread reply in every game project. Related: [[keep-advancing]].

~~~~

#### test-builds-not-public.md

~~~~text
---
name: test-builds-not-public
description: Never push test builds or test branches to a public mod repo; only releases Steve approves go public
metadata:
  node_type: memory
  type: feedback
  originSessionId: 7a868557-1c65-5406-813e-77f71480a35c
  modified: 2026-11-07T11:56:42.383Z
---

Test builds (1.01, 1.02 ...) and their branches must not be reachable on GitHub once a mod's repo is public. Keep them as local commits in the mod folder; push to the public repo only what Steve releases.

**Why:** Steve, 2026-11-07, after I pushed the foveated-rendering test branch to the public RiftApartVR repo: "I don't want our testing builds to be accessible on github."

**How to apply:** after a mod goes public, commit test work locally only (the lab repo scubasteve2365/VRLab is private, notes can go there, never mod source). Ask Steve before pushing anything to a public repo. Related: [[windows-paths-copyable]]

~~~~

#### fable-usage.md

~~~~text
---
name: fable-usage
description: Steve 2026-11-26 — use Fable (static reversing threads) much less; it burns his usage
metadata:
  node_type: memory
  type: feedback
  originSessionId: 2d0386f7-6788-5e5b-8c82-c544e0a40381
  modified: 2026-11-26T18:32:24.221Z
---

Use Fable reversing passes sparingly. Probe at run time on RigB first (toggles, skips, census, dumps), and only ask the coordinator for a Fable pass when genuinely stuck, with one tight question.

**Why:** Steve, 2026-11-26: "lets stop using fable as often as we are, it's burning through my usage too fast."
**How to apply:** for every game, not just [[deathstranding-vr]]; batch questions into one pass instead of many follow-ups.

~~~~

#### riga-feedback-means-closed.md

~~~~text
---
name: riga-feedback-means-closed
description: When Steve gives feedback on a game, he has stopped playing it on RigA; never ask whether it is closed
metadata:
  type: feedback
---

When Steve reports on a game, he is no longer playing it on RigA. Never ask him whether the game is closed there (Steve, 2026-11-23, Death Stranding VR).

**Why:** asking cost him time while the session waited for his answer.
**How to apply:** if a RigB launch of that game fails right after his report, assume another cause (Steam starting up, a slow family-licence check) and retry once or twice before stopping; never block on asking him. Related: [[deathstranding-vr]], [[keep-advancing]].

~~~~

#### crash-reporters-ok.md

~~~~text
---
name: crash-reporters-ok
description: "Steve allows closing a game's leftover crash reporter processes after lab crashes on RigB (they lock the mod DLL)"
metadata:
  node_type: memory
  type: feedback
  originSessionId: 7a868557-1c65-5406-813e-77f71480a35c
  modified: 2026-11-14T21:16:20.028Z
---

Leftover crash reporter processes from lab crashes on RigB (Rift Apart's `crs-handler.exe` in the game folder) may be closed. They keep the mod's `winhttp.dll` loaded, so deploy fails with WinError 32.

**Why:** Steve said "you can close crash reports" on 2026-11-14, after a lab pass-skip crash left two running.
**How to apply:** close only the crash reporter of the game this session works on, from its own game folder, after one of our lab crashes; never another game's processes. Keep the crash log in evidence first.

~~~~

#### steamvr-dashboard-testing.md

~~~~text
---
name: steamvr-dashboard-testing
description: "The SteamVR dashboard at startup is normal; the lab must dismiss it for its own tests, players dismiss it themselves"
metadata:
  node_type: memory
  type: feedback
  originSessionId: 6de6ea04-6279-5bf9-b50f-f68170d038fa
  modified: 2026-11-02T14:56:32.221Z
---

SteamVR opening its dashboard at startup is normal and can get in the way of the game. For lab testing on RigB, find a way to dismiss it. Real players dismiss it themselves, so the mod does not need to handle it.

**Why:** Steve said so on 2026-11-02, after I reported an unfocused OpenXR session under the dashboard as a possible problem.

**How to apply:** Do not report the dashboard as a mod risk or design around it for players. An unfocused session on RigB with the dashboard up is a test setup problem: dismiss the dashboard, then test.

**The way that works (2026-11-05):** `"C:\Program Files (x86)\Steam\steamapps\common\SteamVR\bin\win64\vrcmd.exe" --hidedashboard` while the game runs. The OpenXR session went from state 4 to 5 within seconds. Signs the dashboard is up: mod log `XR session state 4` and XRSTAT `state 4`, slow frames that look valid but are throttled. It happens on the first SteamVR start after a reboot or Steam restart even with `steamvr_lab_settings.py on`. Check for state 5 before trusting any RigB timing.

~~~~

#### windows-paths-copyable.md

~~~~text
---
name: windows-paths-copyable
description: Give Steve Windows folder paths as a clickable file link plus a copyable code block
metadata:
  type: feedback
---

When giving Steve a Windows directory, make it open in Explorer in one step: a `file:///` link (spaces as %20) where the client can follow it, and always the plain path on its own in a code block so he can copy it and paste it into Explorer. Say which PC the path is on (RigA or RigB).

**Why:** Steve asked for this on 2026-11-01 after being given game folder paths as plain text.

**How to apply:** Every directory he has to open himself. Links may not open in every client, because browsers often block file links, so the code block is the reliable part. Never give only one inline path in a sentence.

~~~~

#### discord-posts-markdown.md

~~~~text
---
name: discord-posts-markdown
description: Discord posts for Steve: raw Discord markdown in one copyable code block, with the release link
metadata:
  type: feedback
---

When Steve asks for a Discord post, give it as raw Discord markdown in one copyable code block (headings, bold, lists, `<link>` for no preview, `-#` small print), say the length (under 2,000 characters), and for release or update posts include the direct GitHub release link.

**Why:** Steve, 2026-11-26: he pastes it straight into Discord; a rendered draft loses the formatting. Also in reference 2.14 PREFERENCES.md "Talking to him".
**How to apply:** every Discord post, every game. Related: [[status-line-in-updates]].

~~~~

#### vr-standards-source.md

~~~~text
---
name: vr-standards-source
description: The global VR modding standards folder C:\VRLab\reference\standards\ on RigB is the source of truth; read README first each session, never edit it there
metadata:
  type: reference
---

`C:\VRLab\reference\standards\` (version 2.13 on 2026-11-25) is the source of truth for the global VR modding standards. It replaced `VR_Modding_Preferences_and_Lessons.md` (retired, split by purpose with nothing reworded). Start with README.md (which file to read when); read RULES.md and LESSONS_LEARNED.md every session, LESSONS_LEARNED.md again before each hand-off, STANDARDS.md "Build 1 baseline" at the start of a mod and before each hand-off. Older copies in project files are to be ignored. Steve's changes go through the VRLab repo (branch claude/reference-v1.4, folder reference/standards, git add -f) and are copied to RigB with a sha256 check, so never edit the files on RigB directly.

Old section numbers are gone; cite file and heading. Map: 2a = STANDARDS.md "Build 1 baseline"; 5 = STANDARDS.md "Mod menu standard"; 6 = STANDARDS.md "HUD standard"; 7 = TECHNIQUES.md "Stereo and rendering"; 8 = TECHNIQUES.md "OpenXR, runtimes and headsets"; 8a = TECHNIQUES.md "Flat panels: quad or projection layer"; 8b = TECHNIQUES.md "OpenXR start failures"; 9 = TESTING.md "Performance and measurement"; 10 = TECHNIQUES.md "Stability, reverse engineering and logging"; 11 loop = TESTING.md "The lab loop"; 11a = TESTING.md "Making RigB measure like Steve's headset"; 11c = TESTING.md "Machine traps"; 11d = RULES.md "Sharing RigB"; 12 = TESTING.md "Hand-offs to RigA and fpsVR"; 13 = RELEASE.md; 1 and 15 = MOD_HISTORY.md.

**Why:** Steve split the 85 KB file into smaller files on 2026-11-12.
**How to apply:** Read README.md at the start of each session, it may change. Build 1 baseline items that do not fit a game get listed and put to Steve, never dropped quietly.

~~~~


## 3. Project files

Every file uploaded to the claude.ai project. The ones marked "copied" are now in this repo under `docs/project-files/` (same names;
the lab.json keeps its library path). They are the uploads as they were, not updated.

| File | Size | In the repo |
|---|---|---|
| SF6_BRIEF.md | 11 KB | copied: `docs/project-files/SF6_BRIEF.md` |
| SF6_LATER.md | 2 KB | copied: `docs/project-files/SF6_LATER.md` (the gate has passed, so it may be read) |
| lab/games/SF6VR/lab.json | 1 KB | copied: `docs/project-files/lab/games/SF6VR/lab.json` (the first version; the live one is `C:\VRLab\games\SF6VR\lab.json`, in the lab repo) |
| SF6VR_build1_72hz_fight.jpg | 147 KB | copied |
| SF6VR_feasibility_both_eyes.jpg | 380 KB | copied |
| cs_lift_cmp2.jpg | 68 KB | copied |
| leaf_lr400.png | 860 KB | copied |
| letterbox_before_after.jpg | 19 KB | copied |
| menu1.png | 43 KB | copied |
| menu_b13b.png | 83 KB | copied |
| menu_fix.jpg | 12 KB | copied |
| menu_graphics.png | 90 KB | copied (the uploaded v1.0 Graphics tab; `docs/menu_graphics.png` is the README picture) |
| menu_notice.jpg | 51 KB | copied |
| pose90.jpg | 129 KB | copied |
| riga_20261129_103808_reframework_data_snapshots_snap_1795965810_left.jpg | 4.0 MB | not copied (large); also on RigB in `C:\VRLab\evidence\SF6VR\2026-11-29\` |
| riga_20261129_103814_reframework_data_snapshots_snap_1795965896_left.jpg | 4.4 MB | not copied (large); RigB, same folder |
| riga_20261129_103817_reframework_data_snapshots_snap_1795965934_left.jpg | 2.2 MB | not copied (large); RigB, same folder |
| riga_20261129_103820_reframework_data_snapshots_snap_1795966020_left.jpg | 4.0 MB | not copied (large); RigB, same folder |
| riga_20261129_103823_reframework_data_snapshots_snap_1795966281_left.jpg | 3.4 MB | not copied (large); RigB, same folder |

The five RigA snapshots are Steve's build 9 headset pictures (left eye) behind the "Build 9 headset issues" table in HANDOFF.md. All
five issues they show are fixed or parked.

## 4. Where it stands

**Released: v1.0.2 = build 23** (public, Latest, 2026-12-02 00:35 UTC at Steve's "publish v1.0.2").
https://github.com/scubasteve2365/SF6VR/releases/tag/v1.0.2 . v1.0 (2026-11-30) is still listed under it.

| Item | Value |
|---|---|
| Last build | 23 = v1.0.2, on RigA and in the release |
| Code | mod repo branch `build6` (tag v1.0.2 at ee1a5176; `main` = same release code) |
| dinput8.dll | sha256 bcc65bc9708cafc3cfdb52456485dfff8bb8d50a11d9ab9df19fb4f0eb815e7a |
| sf6vr_eyesize.exe | sha256 f8d2f819c5df2721ba0833887c5f72177173858ee2e7a8b2f5fb04e0fd3288bb (source `helper/`) |
| openxr_loader.dll | praydog's, nightly 01451 VR.zip, sha256 c0c3af376b30c52f1f5529771531fcac677faf94e121577bcc1f01f45f16eadf |
| Release zip | SF6VR_v1.0.2.zip, sha256 f1dc3d428c9e05743b4f9c78aad7e58e915ee831ece3639fcc584390043c29cd |
| Game | StreetFighter6.exe 1.0.0.34, Steam build 25071972, sha256 26095ad815bca8c58205814348315f132e74a74650c63fe1b2801c752643627c |
| GitHub Actions | disabled in SF6VR (Steve, 2026-11-29); never re-enable |

**Last change (v1.0.2, World Tour fix, from a Discord player report):** outside Fighting Ground fights the game runs at the headset
rate with no repeated pairs and no render sync wait; fights unchanged (60 fight frames a second, smooth motion). The mod holds the game's
"Limit World Tour Battles to 30 FPS" Off (OptionManager TypeId 742, 1 = Off). New menu rows: GENERAL "Outside fights" (Headset rate / 60 a
second), GRAPHICS "World Tour fights 30 FPS" (Off / Game setting). v1.0.2 also carries v1.0.1's fixes (Steady menu drawn in 3D and fixed
in the room, Recenter resets head height and position, saved Picture applied at start).

**After v1.0.2 (2026-12-01 night, lab only, not released):** Steve said "Yes, build v1.0.3". The timing build (branch
`lab-timing-v103`) showed the extra ~1.3 ms per eye is inside Capcom's own protected BeginRendering, not in the mod or REFramework (mod's
per-eye VR work 0.15 ms, already once per pair). No v1.0.3 was built for RigA; RigB is back on v1.0.2. RE_NOTES.md "2026-12-01 night".

**What Steve last tested and said:**
- Last headset test reported: v1.0 on Quest 3 through Virtual Desktop (2026-11-30 evening). It showed the Steady menu following the head,
  a view stuck in the floor on the first run and the saved Picture not applied; v1.0.1 fixed those. v1.0.1 and v1.0.2 have **not** been
  played in his headset yet (Pimax or Quest).
- Pimax: native stereo dialed in, gate passed on build 10 (2026-11-29); Phase 2 builds 11-18 confirmed item by item (HANDOFF tables).
- His last words in the work thread: "publish v1.0.2" (2026-12-02 00:34 UTC). He picked "Release now" over "After my test".

**Performance gate: PASSED** (Steve, 2026-11-29, build 10).

| Measurement | Number |
|---|---|
| Training / Arcade fight, RigB, 72 Hz | 72.0 stereo pairs a second, 60.0 fight frames a second, stereo dy 0 |
| Steve's Pimax run, build 12 (fpsVR, 16:52-17:06) | CPU avg 16.2 ms, GPU 10.1 ms, 0 dropped of 63,321, 3.4 % reprojected; mod log 72 pairs/s |
| Game speed at 90 / 120 Hz (RigB) | 59.0-59.7 / 58.4-59.3 fight frames a second (GPU bound on RigB) |
| World Tour gym, RigB, 72 Hz, v1.0 / v1.0.2 | 62 / 69 fps (repeated frames 10/s -> 0); flat 212 fps |
| World Tour gym, per pair | 14.6 ms (two eyes back to back, 6.6 ms each) vs 4.7 ms flat frame |
| Metro City, WT street fight | not measured (the gym tutorial step blocks scripted play on RigB) |

**Next 3 steps:**
1. Steve plays v1.0.2 on RigA with fpsVR: walk Metro City with NPCs Crowded then Few, one World Tour street fight (normal speed?),
   "Outside fights" set to "60 a second" for a minute to compare. Then run `lab.py SF6VR riga_logs` and `lab.py SF6VR riga_fpsvr` and
   fill in the Metro City and street fight numbers.
2. Steve retests on Quest 3 through Virtual Desktop with v1.0.2 (the v1.0.1 fixes were made for his Quest test and are unconfirmed there).
3. Pick the World Tour performance route from Steve's call (section 5, item 1), build it as one feature, measure on and off, hand off.

## 5. Open decisions for Steve

1. **World Tour performance route.** The mod's own per-eye cost is spent; what is left is in Capcom's protected code. Options:
   (a) NPC density: measure Metro City with NPCs Few vs Crowded and recommend Few in the README (low risk, needs his fpsVR run first);
   (b) deeper reversing of the game's BeginRendering, call sites and vtables only (big job, unknown gain);
   (c) alternate eye in World Tour only, never in fights (about 2x there, but he skipped alternate eye in Phase 3).
   Recommendation: (a) first, from his Metro City run; (c) only if he wants it after that.
2. **Quest 3 wording.** The v1.0.2 notes say "v1.0 was tried on Quest 3; the v1.0.1 fixes have not been retested there yet". Change once he
   retests.
3. **Snapshot on a public repo.** This file sits on the public mod repo (branch build6) as he asked; it can be removed from there and kept
   only in the private lab repo if he prefers.

## 6. Open threads (claude.ai project, as of 2026-12-03)

| Thread | State | What it waits on |
|---|---|---|
| Fix World Tour VR performance | open (waiting on Steve) | v1.0.2 released. Waits on his World Tour play on RigA, then the session reads his log and fpsVR files and he picks a route (section 5). Discord reply for the player was drafted there (below). |
| Write migration snapshot for new account | this one | done when he has read this |
| Review build 9 headset snapshots | done | |
| Start SF6 VR Phase 1 | done | |

Discord reply drafted for the player who reported World Tour (Steve pastes it; not known if posted):

> Thanks for the report! v1.0.2 is out and targets World Tour. Outside fights the game now runs at your headset's rate instead of 60 with repeated frames (on my test PC the gym went from 62 to 69 fps, and the judder frames are gone). The mod also keeps "Limit World Tour Battles to 30 FPS" off. World Tour is very heavy on the CPU in VR, because every eye is drawn in full, so it won't reach Versus numbers. Setting NPCs to Few in the game's Graphics options should help in Metro City. If you try it, I'd love to hear your fps walking around Metro City and in a street fight.

## 7. Repos, branches and what is not on GitHub

**Mod repo** github.com/scubasteve2365/SF6VR (public), RigB `C:\VRLab\games\SF6VR\mod`. Every local branch matches GitHub (checked
2026-12-03); local `main` is only behind origin.

| Branch | What |
|---|---|
| `main` | the released code (v1.0.2) |
| `build6` | working branch, release history, this snapshot, HANDOFF.md, RE_NOTES.md, FORK_NOTES.md |
| `lab-timing-v103` | lab-only per-eye timing build (v1.0.3 attempt), never released |
| `build1`, `interp`, `feasibility` | early build 1 to 6 history and lab probes |
| remotes `praydog` (praydog/REFramework), `steve_fork` (scubasteve2365/REFramework) | upstreams; base = praydog master 22c713ce |

**Lab repo** github.com/scubasteve2365/VRLab (private), RigB `C:\VRLab`. SF6VR's lab files (`lab.json`, `to_game.py`, `tools\`, notes,
Fable/Opus reversing notes) are on branch `claude/project-thread-ej8qwn` (this snapshot) and, before it, `claude/project-thread-4b541i`.

**Not pushed, on purpose (RigB only):**

| What (RigB) | Size | Why |
|---|---|---|
| `C:\VRLab\evidence\SF6VR\` | 11 GB (2026-11-28 alone 11 GB of captures) | evidence and captures; notes cite files by path |
| `C:\VRLab\games\SF6VR\build\` (dinput8.dll and two .bak builds, openxr_loader.dll, sf6vr_eyesize.exe) | 67 MB | build outputs; released ones are in the GitHub release zips |
| `C:\VRLab\games\SF6VR\release\` (SF6VR_v1.0.zip, SF6VR_v1.0.2.zip, release folder, menu pictures) | 50 MB | zips are on GitHub releases; scripts and texts are in the mod repo `release\` |
| `C:\VRLab\games\SF6VR\nightly\` (praydog's REFramework.zip and VR.zip, nightly 01451, extracted in `x\`) | 36 MB | third-party downloads |
| `C:\VRLab\games\SF6VR\mod\helper\sf6vr_eyesize.exe` | 172 KB | compiled helper (source and build.bat are committed) |

To rebuild on a new machine: `C:\VRLab\games\SF6VR\tools\build_release.bat` (MSVC, CMake Release), then copy
`mod\build\bin\REFramework\dinput8.dll` into `games\SF6VR\build\` and `lab.py SF6VR deploy`.

## 8. Resume message

Paste this as the first message of the new project:

~~~~text
Carry on Street Fighter 6 VR (SF6VR) from exactly where the old project stopped. First read MIGRATION_SNAPSHOT.md at the root of github.com/scubasteve2365/SF6VR branch build6 (the same file is on RigB at C:\VRLab\games\SF6VR\MIGRATION_SNAPSHOT.md), then HANDOFF.md and RE_NOTES.md in the same branch, and treat its sections 1 and 2 as this project's instructions and memory. State: v1.0.2 (build 23, dinput8 sha256 bcc65bc9...) is public and Latest since 2026-12-02 and is on RigA; the performance gate passed on build 10 (72.0 pairs, 60.0 fight frames at 72 Hz) and Phase 3 is closed. World Tour gym runs 69 fps at 72 Hz (was 62), and the v1.0.3 timing build showed the rest of the per-eye cost is inside Capcom's protected BeginRendering, so nothing new is being built. Next: when I say I've played World Tour on RigA, run lab.py SF6VR riga_logs and riga_fpsvr, fill in Metro City (NPCs Crowded vs Few) and street fight numbers, then recommend a route (NPC density first, deeper reversing, or alternate eye in World Tour only) and wait for my pick. Also still open: my Quest 3 / Virtual Desktop retest of the v1.0.1 fixes. Rules carry over: GitHub Actions stay disabled, releases only on my own words in the thread, never read SF6 attempt 1 material, RigB is shared (lab.py only).
~~~~
