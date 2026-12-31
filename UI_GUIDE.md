# 🎨 UI Guide — Project OW AIM ASSIST · Metal / Graffiti Edition (v3.2)

> This guide documents the **design system** and the files that changed for the UI redesign (JINX / AKALI).
> Full code in `src/gui.cpp` and `src/gui.hpp`. No change to the aim/read logic.
> Backup of the older UI: `backup_ui_v3/gui.cpp` and `backup_ui_v3/gui.hpp` (not shipped here).

---

## 0) v3.2 — "Metal / Graffiti" (matching the reference designs)

The UI is now **chamfered metal plates** with a double frame + noise + inner shadow + glowing corner
brackets and small corner handles, with procedurally drawn decorations per theme:

| Element | JINX | AKALI |
|---|---|---|
| Base | `bg #070A16→#0C0F22` · plate `#141A2E→#0C1020` · frame `#2B3352` | `bg #030908→#061411` · plate `#0F231D→#091512` · frame `#1F463B` |
| Accents | cyan `#00E5FF` · violet `#B04DFF` · pink `#FF007F` | emerald `#00FF88` · teal `#00E5FF` · crimson `#B8141F` |
| Text / dim / muted | `#F0F4FF` / `#B6BFE0` / `#808CB8` | `#EEFBF5` / `#B2D4C7` / `#7FA595` |
| AIM ON | horizontal gradient `#00E5FF→#B04DFF→#FF007F` + splatters & sparks | vertical gradient `#4DFFB0→#00CC66` + border & top highlight |
| EXIT | `#4E1826→#2B0C14` frame `#C23A5E` text `#FF8AA6` + X scribble | `#4A0D12→#22070A` frame `#B0141F` text `#FF6B6B` |
| Tracks | gradient `#00E5FF→#B04DFF→#FF007F` | gradient `#00FF88→#00E5FF` |
| Thumbs | FOV: pink skull · others: bullet (gradient body + pink tip) | kunai (ring + silver blade) |
| Active choice (Priority) | gradient `#2F9BFF→#7B4DFF→#E0409C` + white text | `[ ... ]` emerald + glow + border |
| Decorations | bolt · cloud · X · shark-teeth face · bomb · splatters · paint drips · "POW-POW" · "BOOM!" · hazard stripes · sparks | kanji 忍影 + crimson slash · dragons/serpents · oni mask · hazard stripes · dashed frame · kunai slashes · dragon horns on the AKALI chip |
| Footer | cyan `#00E5FF` 67% | teal `#00E5FF` 67% |

> References opened while doing this update: Aertheria Protocol (Aller Studio) — wire frames + tick rules + hazard stripes; Cyberpunk HUD Interface (Damon D.) — square corner handles + X/+ marks on black.

---

## 1) Technology

| Item | Value |
|---|---|
| Language / framework | C++17 · Win32 (x64) |
| Rendering | GDI+ fully custom-drawn (no native controls) |
| Window | `WS_POPUP` without a system frame + integrated title bar (drag/minimize/close) |
| Rounded window corners | `DWMWA_WINDOW_CORNER_PREFERENCE = DWMWCP_ROUND` (Windows 11) |
| Flicker control | Double-buffer (DIB section + BitBlt) |
| DPI | GUI thread only Per-Monitor-Aware v2 + vector scaling (`scale = dpi/96`) |
| Added link libraries | `gdiplus` · `dwmapi` (in `CMakeLists.txt` only) |
| Minimum OS | Windows 10 1703+ (needs `SetThreadDpiAwarenessContext`) — tested: Windows 11 10.0.26300 |

---

## 2) Design system (Design Tokens)

### 2.1 Sizes (spacing / radius / type)

| Token | Value (logical 96-DPI unit) | Usage |
|---|---|---|
| `space-1..6` | 4 · 8 · 12 · 16 · 20 · 24 px | inner and outer spacing |
| `radius-xs` | 6 px | small chips |
| `radius-sm` | 8–9 px | search field · list rows · small keys |
| `radius-md` | 11–12 px | small buttons · fields · theme switch |
| `radius-btn` | 14 px | AIM button · EXIT button · dropdown |
| `radius-card` | 16 px | cards (status · tuning) |
| `radius-pill` | 999 (half height) | toggle switches · theme chip |
| `stroke` | 1 px (focus/selected: 1.2–1.5 px) | all borders |
| `type-title` | 14.5 px Bold | app title |
| `type-h2` | 12.5–13.5 px Bold | connection state · AIM button |
| `type-body` | 11.5–12.5 px Regular/Bold | labels and values |
| `type-small` | 10–10.5 px | hints · second/third status line |
| `type-caption` | 9.5 px Bold (UPPERCASE) | section headings (TUNING / TARGET PROFILE …) |
| Font | Segoe UI (system) — kanji: MS Gothic with fallbacks | — |

> Optical rounding rule (Material 3): card 16px with 12px padding => inner elements 8–12px, not 16px.

### 2.2 JINX palette — "electric blue / violet / touch of magenta"

| Token | Hex | Usage | Verified contrast |
|---|---|---|---|
| `bg0` / `bg1` | `#070A18` → `#0C1230` | window background (vertical gradient) | — |
| `card` | `#0F1630` | card surface | — |
| `cardHi` | `#141D3D` | hover / elevated surface | — |
| `track` | `#1B2650` | slider track | — |
| `stroke` / `strokeSoft` | `#212C56` / `#1A2447` | borders | — |
| `text` | `#EAF2FF` | primary text | 15.83:1 on card · 17.49:1 on bg0 |
| `textDim` | `#A9B6DC` | secondary text | 8.84:1 on card |
| `muted` | `#7E8DBA` | faint labels | 5.44:1 on card |
| `accent` | `#33C6FF` | electric blue (fills/indicators) | 9.05:1 on card |
| `accent2` | `#8A63FF` | electric violet (gradient end) | 4.51:1 on card |
| `accent3` | `#FF3D9E` | Shimmer magenta (JINX chip · decoration) | 5.45:1 on card |
| `danger` | `#FF5C7A` | EXIT / error | 6.00:1 on card |
| `ok` | `#3BE0A0` | connection indicator | 10.49:1 on card |
| `onAccent` | `#041020` | text over the gradient | 9.69:1 on accent · 4.83:1 on accent2 |

### 2.3 AKALI palette — "shadow green / shimmer / soft crimson"

| Token | Hex | Usage | Verified contrast |
|---|---|---|---|
| `bg0` / `bg1` | `#050A09` → `#08120F` | window background | — |
| `card` | `#0B1613` | card surface | — |
| `cardHi` | `#10201B` | hover | — |
| `track` | `#14261F` | slider track | — |
| `stroke` / `strokeSoft` | `#1C332C` / `#152722` | borders | — |
| `text` | `#E8F5EF` | primary text | 16.46:1 on card · 17.78:1 on bg0 |
| `textDim` | `#A9C4B9` | secondary text | 9.91:1 on card |
| `muted` | `#7E9E90` | faint labels | 6.31:1 on card |
| `accent` | `#3EE6A3` | neon emerald (selection · indicators) | 11.47:1 on card |
| `accent2` | `#19A97F` | darker emerald (gradient end) | 6.17:1 on card |
| `accent3` | `#E5484D` | soft crimson (slash/ring in the title) | 4.71:1 on card |
| `danger` | `#F26468` | EXIT / error | 5.97:1 on card |
| `ok` | `#3EE6A3` | connection indicator | 11.47:1 |
| `aim-BG` (ON) | `#17564A` → `#0E3A31` | AIM button when ON (calm dark surface instead of neon) | text `#E8F5EF`: 7.60:1 / 11.23:1 · `accent` on `#0E3A31`: 7.82:1 |

### 2.4 Component states

| Element | Normal | Hover | Active (Pressed) | Disabled / empty |
|---|---|---|---|---|
| Primary button (AIM) OFF | `card` + `strokeSoft` border + `textDim` text | `cardHi` + `accent` border + `text` text | `track` (or 16% black layer) | — |
| Primary button (AIM) ON — JINX | gradient `accent→accent2` + `onAccent` text | + 9% white layer | + 16% black layer | — |
| Primary button (AIM) ON — AKALI | gradient `#17564A→#0E3A31` + `accent` border 150 | + 10% `accent` layer + border 225 | + 16% black layer | — |
| Danger button (EXIT) | `danger` fill 12% + border 120 | fill 23% + border 205 | fill 31% | — |
| Secondary button (Save/Reload) | `card` + `strokeSoft` border + `textDim` text | `cardHi` + `accent` border 140 + `text` text | `track` | — |
| Reset profile button | like secondary but Hover uses `danger` | — | — | — |
| Toggle switch ON | gradient `accent→accent2` + `onAccent` knob right | — | — | OFF: `bg0` fill + `stroke` border + `muted` knob left |
| Slider — track | `track` 6px (radius 3) | — | — | — |
| Slider — filled part | gradient `accent→accent2` | — | — | — |
| Slider — thumb | 8px white circle `#F3F7FF` + `accent` ring 2px | 9px diameter + `accent` glow 17% | like Hover | — |
| Slider — value | `textDim` | `accent` | `accent` | — |
| Theme chip | `muted` text + dot 60% | `cardHi` + `textDim` text | — | Selected: theme color gradient 30–38% + border 190 |
| Profile list row | `textDim` text + `muted` ID | `track` + `text` text | — | Currently selected: `accent` 13% + `accent` Bold text |
| Search field | `bg0` 85% + `strokeSoft` border + `muted` placeholder | — | — | Focus: `accent` caret blinking every 200ms |
| "No hero matches" | `muted` text (empty/disabled state) | — | — | — |

---

## 3) Element map (layout 600×800 logical)

| Area | Element | Function / behavior |
|---|---|---|
| 0–52 | Title bar | drag (HTCAPTION) · logo + title · character motif · theme switch · minimize · close |
| 60–126 | Status card | status dot + `WAITING FOR GAME` / `ATTACHED` / `OFFSETS NOT CONFIGURED` + stats line + message + hero badge |
| 134–188 | TARGET PROFILE | field showing the current profile + arrow; click opens a searchable dropdown |
| 200–250 | AIM ASSIST (F8) + EXIT (F7) | same buttons as before |
| 260–302 | FOV circle (F6) · Angle mode · Wall check | three toggle switches (Switch) |
| 312–652 | TUNING | 6 sliders: FOV · Smoothing · Max step · Jitter · Mouse scale · Poll rate |
| 664–718 | TARGET PRIORITY | 3-way segmented control (replaces the combo box) |
| 730–768 | Save now · Reload (F9) · Reset profile | same commands |
| 776–792 | Hint line | `X2 = aim · INSERT = GUI · F6 circle · F8 toggle · F9 reload · F7 exit · auto-save ON` |

### Interaction
- **Mouse**: hover on every element · pressing AIM/EXIT/Save/Reload/Reset triggers on release inside the button · switches and the segmented control trigger immediately on press.
- **Sliders**: click/drag on the track · mouse wheel over a slider = one step.
- **Profile list**: type to search (by name or `0xID`) · Up/Down/Home/End/Enter · Esc or a click outside closes · mouse wheel scrolls.
- **Global hotkeys**: `INSERT` show/hide the window (unchanged) · the other keys are handled by the aim loop unchanged.

---

## 4) Affected files

| File | Change |
|---|---|
| `src/gui.hpp` | `Gui` is now PIMPL (`run` + `hideConsole`) — no GDI+ headers in the header |
| `src/gui.cpp` | full rewrite: custom drawing system + both themes + all events |
| `CMakeLists.txt` | links `gdiplus` and `dwmapi` for `ow2_aimassist` only |

Untouched: `aim_loop.cpp` · `frame.cpp` · `offsets.hpp` · `overlay.cpp` · `verifier*` · `config.*` · `profiles.*`.

---

## 5) How do I change the theme?

Everything is in `kThemes[2]` at the top of `src/gui.cpp` (HEX colors + `aimFilled` + kanji color).
- To lighten/darken an element: change its value in the table only.
- To add a third theme: add an entry to `kThemes` + extend the theme switch in `drawTitleBar`, `hitTest` and `style_` (currently 0/1 with `gui_style` in `config.ini`).
