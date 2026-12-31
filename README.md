# Project OW AIM ASSIST

> **External · Read-only · C++17 (x64 Windows)** — an aim assist tool for Overwatch 2.
> Reads game memory via `ReadProcessMemory` only: **no DLL injection, no kernel driver, no writes** to the game.

![UI — AKALI](docs/screenshots/ui_akali_wallcheck.png)

---

## ⚠️ Notice
- This project is made **for learning and research** in memory engineering and UI.
- Using assist tools in Overwatch 2 may violate the **Terms of Service (ToS)** and may lead to account bans — you are responsible for your own use.
- The offsets in `src/offsets.hpp` are valid **for build 2.26.0.1.156318 only**; any new patch breaks them (run the `ow2_offsets` tool after every patch).

---

## ✨ Features

| Feature | Detail |
|---|---|
| **External read-only** | `PROCESS_VM_READ` + `ReadProcessMemory` — no `WriteProcessMemory`, no `CreateRemoteThread` |
| **Real offsets** | statics + component IDs + crypto constants for build 2.26.0.1.156318 |
| **AUTO UPDATE** | `ow2_offsets --find-offsets` scans 6 signatures and keeps the statics up to date |
| **Verifier** | `ow2_offsets --verify` — 17 checks (OK / SUSPECT / FAIL) + `offsets_report.txt` |
| **Custom GUI** | fully custom GDI+ interface (no UI libraries): **JINX** and **AKALI** themes, DPI support, chamfered corners/decorations |
| **Per-hero profiles** | 66+ heroes in `heroes.cpp` — separate tuning per hero in `profiles.ini` + automatic hero tracking in game |
| **Wall check** | visibility check (GetPixel) to ignore targets behind walls — toggle in the GUI + `visibility` in config |
| **Angle mode** | angle-based aiming: `atan2(Δpx, focal) × angle_scale` instead of pixels × factor |
| **Humanized smoothing** | smoothFactor + gaussian jitter + angle noise + random delays + `max_step_pixels` cap |
| **FOV circle overlay** | transparent click-through window (GDI) — optional (F6) |
| **Deadlock watchdog** | watchdog dumps thread stacks for any stalled thread + rotated log |

---

## 🖥️ UI
- `docs/screenshots/` — screenshots of both themes (JINX / AKALI).
- Full design system details: [`UI_GUIDE_AR.md`](UI_GUIDE_AR.md)
- Wall check / Angle mode notes: [`WALL_CHECK_NOTES_AR.md`](WALL_CHECK_NOTES_AR.md)

---

## 📁 Files

```
ow2-aimassist/
├── CMakeLists.txt
├── config.example.ini        # sample config (copy it to config.ini)
├── README.md
├── LICENSE
├── UI_GUIDE_AR.md            # UI design system guide
├── UPDATE_GUIDE_AR.md        # what to do after a game update
├── SELF_UPDATE_GUIDE_AR.md   # how to update the offsets yourself
├── WALL_CHECK_NOTES_AR.md    # wall check & angle mode notes
├── release/                  # ready-to-run files (exe + signatures + update.bat)
├── docs/screenshots/
└── src/
    ├── main.cpp              # entry point + command routing
    ├── aim_loop.cpp/.hpp     # aim loop (target pick · wall check · angle/pixel · smoothing)
    ├── frame.cpp/.hpp        # frame read (view matrix · entities · local · heroId)
    ├── offsets.hpp           # all offsets + decryption constants (2.26.0.1.156318)
    ├── offset_tool.cpp/.hpp  # pattern scanner
    ├── verifier.cpp/.hpp     # 17-check table
    ├── verifier_gui.cpp/.hpp # ow2_offsets GUI
    ├── offsets_cli_main.cpp  # offsets tool CLI + GUI
    ├── gui.cpp/.hpp          # control window (GDI+ · JINX/AKALI)
    ├── overlay.cpp/.hpp      # FOV circle
    ├── input.cpp/.hpp        # SendInput (+ optional Arduino HID)
    ├── aim_math.cpp/.hpp · humanizer.cpp/.hpp
    ├── config.cpp/.hpp · profiles.cpp/.hpp · runtime.hpp
    ├── heroes.cpp/.hpp       # hero_id → name table
    ├── process.cpp/.hpp · pattern_scan.cpp/.hpp
    ├── logger.cpp/.hpp · watchdog.cpp/.hpp
    └── peek.cpp              # helper tool (dump memory around an address)
```

---

## 🔨 Build

Requirements: **Visual Studio 2022/2026 (MSVC x64)** + **CMake ≥ 3.20** + Windows SDK.

```bat
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release
```
Output: `build\Release\ow2_aimassist.exe` · `ow2_offsets.exe` · `ow2_peek.exe`

> ⚠️ To rebuild `ow2_aimassist` after changing the UI, use `--clean-first` when `gui.hpp` changed (or delete `build\ow2_aimassist.dir\Release\*.obj`). Note that `--clean-first` on the second target wipes the first — build both targets together: `cmake --build build --config Release`.

---

## ▶️ Run

**Run as Administrator** — otherwise hotkeys and `SendInput` are blocked while the game is in the foreground.

```
ow2_aimassist.exe                 :: control window + aim loop
ow2_aimassist.exe --nogui         :: no window
ow2_aimassist.exe --debug         :: print the values being read
ow2_aimassist.exe --config my.ini
ow2_aimassist.exe --verify        :: 17 offset checks (exit != 0 on any FAIL)
ow2_aimassist.exe --find-offsets  :: AUTO UPDATE for the statics
ow2_aimassist.exe --dump-heroes   :: print the hero table
ow2_aimassist.exe --snapshot before / --diff before
ow2_offsets.exe                   :: offsets tool window
```

### Default hotkeys
| Key | Action |
|---|---|
| `X2` (side mouse button) | Hold = aim (`aim_key = 6`) |
| `F6` | show/hide the FOV circle |
| `F7` | immediate exit |
| `F8` | enable/disable aim |
| `F9` | reload settings |
| `INSERT` | show/hide the GUI window |

### Important `config.ini` keys
| Key | Meaning | Default |
|---|---|---|
| `fov_degrees` | FOV half-angle around the screen center (degrees) | 2.0 |
| `smooth_factor` | correction fraction per frame (lower = smoother) | 0.07 |
| `max_step_pixels` | max movement in pixels per frame | 4.0 |
| `jitter_sigma` | gaussian jitter (pixels) | 0.7 |
| `pixel_to_mouse_scale` | screen px → mouse counts (Pixel mode) | 0.35 |
| `angle_mode` | 0 = pixel · 1 = angle | 0 |
| `angle_scale` | mouse counts per degree (Angle mode) | 5.0 |
| `visibility` | wall check (GetPixel) — 1 on · 0 off | 1 |
| `poll_hz` | loop rate | 200 |
| `overlay` | FOV circle | 1 |
| `gui_style` | theme: 0 = JINX · 1 = AKALI | 0 |

---

## 🗂️ After every game patch
1. Run `ow2_offsets.exe` (or `ow2_aimassist.exe --verify`) while in a match.
2. If a FAIL appears → `ow2_offsets --find-offsets` (AUTO UPDATE rewrites the statics in `offsets.hpp` with a `.bak` copy).
3. The rest (component IDs / crypto constants) needs fresh values from the game tracking thread — see [`SELF_UPDATE_GUIDE_AR.md`](SELF_UPDATE_GUIDE_AR.md).
4. Short guide: [`UPDATE_GUIDE_AR.md`](UPDATE_GUIDE_AR.md).

---

## 🛡️ Detection mitigation (actually implemented)
- External only · read-only handle · no injection and no driver
- Relative `SendInput` in small steps + jitter + variable timing
- Small FOV by default · no snap (gradual correction)
- `F7` panic key

**What remains technically detectable:** any process that opens `Overwatch.exe` for reading, extra windows over the game (overlay), and statistical accuracy/response patterns.

---

## 🤝 Contributing
- PRs are welcome (fixes, new-patch offsets, UI improvements).
- To add a new hero: one line in `src/heroes.cpp`.
- Do not commit your personal `config.ini` / `profiles.ini` or `build/` (covered by `.gitignore`).

---

## 📄 License
[MIT](LICENSE)
