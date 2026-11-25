# SF6VR fork notes

What this fork took from where. Base: praydog's REFramework (github.com/praydog/REFramework, MIT), master at
22c713cef9372b918c08d3c0550fcec0ea6714e4 (2026-11-23, nightly 01451). Remotes: `praydog`, `steve_fork`
(github.com/scubasteve2365/REFramework, branch `pragmatavr`, Steve's Pragmata VR), `origin` (this repo).

## main
- praydog master 22c713ce, unchanged.

## feasibility (lab only, not for players)
- `src/mods/vr/SF6Lab.hpp` (new, own code): tick pacing (extra stereo pairs from the same game tick to fill the headset rate),
  the mod's own deadline cap, per-eye game tick check, both-eye PNG snapshot, lab command file.
- `src/mods/VR.cpp`: count game ticks at UpdateBehavior and force MaxFps; remember each render's tick at BeginRendering;
  the extra pair after praydog's right-eye render in `on_end_rendering` (reuses praydog's render pass);
  the "Backbuffer size inconsistency" log lines rate-limited (they fired thousands of times a second on SF6).
- `src/mods/vr/D3D12Component.cpp`: per-eye tick check and snapshot (snapshot idea and structure after Pragmata VR's
  D3D12Component snapshot, Steve's own code).
- Nothing from PureDark. Nothing from attempt 1.
