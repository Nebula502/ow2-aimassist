# OW2 Aim Assist — v4 (UI revamp, experimental copy)

This folder is an **isolated copy** of the project used to build and test the new v4 GUI without touching the
original working tree (`..\ow2-aimassist`). Copy files back when you are happy with the result.

Everything is still 100% external / read-only: no DLL injection, no kernel driver, no writes to the game.

---

## What changed in v4 (relative to the original `src/`)

### New GUI structure
- **Left rail with 5 pages:** `AIM` · `TUNING` · `PROFILES` · `HEALTH` · `ABOUT` (click icons on the rail).
- The content column starts right of the rail; all old controls were re-laid out to fit.

### Page `AIM`
- Status card (state, loop Hz, entities, target HP, hero badge).
- Profile field (searchable dropdown — same behaviour as before).
- `AIM ASSIST · ON/OFF (F8)` + `EXIT (F7)`.
- Three switches: `FOV circle (F6)` · `Angle mode` · `Wall check`.
- **LIVE TARGET RADAR** (new): a big panel that draws the FOV circle and every enemy as a dot
  (green = visible, red = occluded by wall check, bright = current target) plus a stats strip
  (`entities · target m/HP · Hz · FOV radius`). It reads a *copy* of the frame from
  `Runtime::snapshotFrame()` — the aim loop is untouched.

### Page `TUNING`
- 4 **presets**: `Sniper`, `Tracker`, `Tank`, `Support` — apply a tuning set to the edited profile.
- The 6 sliders (FOV / Smoothing / Max step / Jitter / Mouse scale / Poll rate).
- `TARGET PRIORITY` 3-way control.
- `Save now` · `Reload (F9)` · `Reset profile`.

### Page `PROFILES`
- The profile selector (same search / list), plus **Export profiles** (writes `profiles.ini`) and
  **Import profiles** (reloads `config.ini` + `profiles.ini` from disk).

### Page `HEALTH`
- **RUN VERIFY (17 checks)** — runs the in-process verifier (`runOffsetsCli --verify`) and shows:
  big state (`OFFSETS OK` / `OFFSETS BROKEN` / `NOT CHECKED YET`), counts (OK / SUSPECT / FAIL),
  first failing check, time since the last run.
- Warning when connected with `0 entities` (menu, or offsets may have changed).
- Results are published by `verifier.cpp` via `setLastVerifyInfo()` → `Runtime::verifyInfo`.

### Page `ABOUT`
- Version, build, keys summary.
- **ACCENT COLOR** — 6 swatches (Cyan, Violet, Magenta, Emerald, Amber, Crimson) that override the
  theme accent colour live (in-memory only; resets on restart).
- Title bar now says `v4.0`.

### Other UI touches
- Toast notifications (bottom centre) for: `Preset applied`, `Accent changed`, `VERIFY: …`,
  `Export: …`, `Import: …`.
- Built-in normal click hit-testing for the new controls (the old `onLButtonDown` was extended).

---

## Files changed vs the original `src/` (v4 copy only)

| File | Change |
|---|---|
| `src/runtime.hpp` | `RadarDot`, `FrameSnapshot`, `VerifyInfo` + `setFrameSnapshot/snapshotFrame`, `setVerifyInfo/snapshotVerify` |
| `src/aim_loop.cpp` | publishes the frame snapshot every 100 ms (read-only copy; no aim-logic change) |
| `src/verifier.cpp` / `src/verifier.hpp` | `Report.firstFail`, `setLastVerifyInfo/getLastVerifyInfo` (published after `--verify`) |
| `src/gui.cpp` | sidebar, pages, radar, presets, export/import, verify button, accent swatches, toast, v4.0 title |
| `*.bak` in `src/` | backups made before editing this copy (ignore) |

The original folder `..\ow2-aimassist` and the published repo were **not** modified.

---

## Build / run (this copy)

```bat
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release --target ow2_aimassist
```
Output: `build\Release\ow2_aimassist.exe`

Quick test results (screenshots in `..\scans\ui_redesign\`):
`76_aim_final2.png` (JINX AIM page + radar) · `79_akali_v4.png` (AKALI) · `71_tuning.png` ·
`71_health.png` · `71_about.png` · `72_profiles.png` · `74_verify.png` ·
`72_accent.png` (accent changed to Emerald) · `73_preset.png` (Sniper preset applied).

---

## How to merge into the original when ready

Copy these four files from this copy over the original:
```
src/runtime.hpp
src/aim_loop.cpp
src/verifier.cpp
src/verifier.hpp
src/gui.cpp
```
(keep the `.bak` files out of the original).

Then rebuild the original:
```bat
cd ..\ow2-aimassist
cmake --build build --config Release --target ow2_aimassist
```

---

## Notes / limitations
- The radar only shows data while Overwatch 2 is running and the loop is reading a frame; otherwise it
  shows `no data - start Overwatch 2 in a match`.
- The accent override is not persisted (would need a `config.ini` field).
- `RUN VERIFY` needs the game running to attach (otherwise it reports `attach` FAIL, which is expected).
- The `Wall check` currently marks occluded dots red on the radar — same flag the aim loop uses.
