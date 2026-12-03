# Street Fighter 6 VR: later phases

**Do not read until Steve says the performance gate has passed.** Until then, build nothing from this file.

## Phase 2 first pass (`STANDARDS.md` "Phase 2: the rest of the baseline")

| Item | Status | Note |
|---|---|---|
| DLSS in both eyes | Does not apply | No upscaler in the game (1.0.0.34) |
| Picture row (Auto / Steady / Panel) | Applies | |
| Other eye-mismatch effects | Applies | Subsurface scattering on skin, effects on Drive and Critical Arts: prove each with the both-eye check |
| Game speed at 90, 120, 144 Hz and with the game's own defaults | Applies | Fights stay at 60 ticks at every rate |
| HUD per element | **Needs Steve** | Few elements (health, Drive and Super Art per side, timer, combo text). Recommend one panel per player side plus a timer panel |
| World scale | **Needs Steve** | Fights: a tabletop arena (toy-size fighters on a stage in front of you) or a life-size ringside seat. World Tour: normal third person scale |
| Decoupled pitch, level world | **Needs Steve** | The fight camera pans and cuts. Options: stage fixed in the room and the camera's pan ignored; the game camera followed with smoothing; cinematics on a flat panel, in 3D, or kept on the stage view |
| Camera shake off | Applies | |
| Menu open on arcade sticks and hitboxes | **Needs Steve** | No thumbsticks: for example hold Start and Back 1 s |
| Load VR baseline settings, Load best VR performance buttons | Applies | Hook the game's settings, never edit `config.ini` behind its back |
| Navigation sound down to Off | Applies | |
| OpenXR start failure handling (beyond logging) | Applies | |
| DualSense mapped, Controller row default Xbox | Applies | SF6 supports DualSense on PC |
| Video cutscenes on a panel | Applies | |

## Phase 3 (`STANDARDS.md` "Phase 3: performance extras")

- **Alternate eye**, depth based (Rift Apart style): fills 60 to 72+ Hz in fights if tick pacing is not enough.
- **PureDark's AFW**: no SF6 build found (2026-11-09; his Patreon not checked). Whether Pragmata's `PDAFWPlugin.dll` loads on an SF6 build of his fork is a test, not a plan. Default render mode per game is Steve's call (Pragmata defaults to AFW).
