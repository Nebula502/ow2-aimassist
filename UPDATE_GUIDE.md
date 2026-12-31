# Offsets Update Guide — ow2-aimassist (after any game patch)

> Idea: every line in the `--verify` report is one check. If all show `[OK]` and `RESULT: ... 0 FAIL` -> the offsets are good.
> If there is a `[FAIL]` -> find the **first FAIL** and use the table below.

---

## 0) Preconditions before any check
1. The game is **running and you are inside a match** (not the menu — in the menu `entities 0` and `hero_id 0x0000` are normal).
2. Run the tool **as administrator** (Run as administrator).
3. All files are in: `ow2-aimassist\build\Release\`

---

## 1) The fast way (always try this first)
- Double-click: `build\Release\update.bat`
- It runs by itself: checks the signatures -> edits `offsets.hpp` if needed -> rebuilds -> runs `--verify` -> shows the result.
- Look at the last line:
  - `RESULT: 17 OK, 0 SUSPECT, 0 FAIL` -> **done, everything is fine**.
  - `RESULT: ... FAIL` -> continue with step 2.

> Same thing from the GUI: open `ow2_offsets.exe` -> **AUTO UPDATE** button.

---

## 2) If it fails — where do I see the reason?
Open `build\Release\offsets_report.txt` (or `update_log.txt`) and find the first line with `[FAIL]`.

| Check line | Meaning | If FAIL — cause and fix |
|---|---|---|
| `attach` | the tool could not open the game | run as administrator and make sure the game is running |
| `comp_keys` | component decryption keys | usually `GKEY_PTR`/`BYTE_KEY`/`COMP_KEY_OFF` changed -> `update.bat`. If still FAIL -> the decryption constants themselves changed -> **send me the report** |
| `entity_list` | the entity list pointer is readable | `ENTITY_LIST` changed -> `update.bat` gives you `cand: ENTITY_LIST = 0x...` -> edit manually (step 4) |
| `capacity` | capacity is a power of two between 512 and 16384 | `ENTITY_CAPACITY` changed -> run `ow2_offsets.exe --scan-capacity` -> take the `candidate rva=0x...` whose value is a power of two -> edit manually |
| `entities` | entity count 5..capacity | first: make sure you are **inside a match**. If inside a match and it is 0 -> components/list problem -> send me the report |
| `local_player` | your player exists and exactly once | if inside a match and it says "not found" or "matches=2+" -> `OFF_POS` or the movement component changed -> send me the report |
| `hp` | your health 1..2000 | `OFF_HEALTH`/`OFF_HEALTH_MAX`/the pools changed -> run `ow2_offsets.exe --calibrate` -> see which offset gives your value -> edit it |
| `team` | your team 1 or 2 | `OFF_TEAM_FLAGS` changed -> `--calibrate` -> take the offset where `(v>>23)&3` gives 1 or 2 -> edit it (note: between rounds weird values like team=75 are temporary and normal) |
| `unique_id` | the uid != 0 and stable | `ENT_UID` changed -> `--calibrate` -> line `[uid ent+0x120..0x160]` -> take the stable offset != 0 |
| `hero_id` | your hero id exists in `heroes.cpp` | if a new hero was released -> add a line for it in `heroes.cpp` (the number shows on the same line). If the number is weird/0 inside a match -> the hero component changed -> send me the report |
| `position` | all positions | <20000 | `OFF_POS` changed -> send me the report |
| `comp_decrypt` | component pointers are sane | the decryption constants (`COMP_C1/C2/C3`, rotations) changed -> **send me the report** (this needs new numbers from UC) |
| `sig:NAME` | the signature matches `offsets.hpp` | - `DIFFERS from offsets.hpp 0xOLD` + line `cand: NAME = 0xNEW ...` -> **copy 0xNEW** into `offsets.hpp` under the same name (step 4) <br> - `pattern no longer matches` -> the signature itself is outdated -> after fixing the offsets run `ow2_offsets.exe --gen-signatures` (regenerates `signatures.ini`) |

---

## 3) Quick CLI commands (from inside `build\Release` — as administrator)
```
ow2_offsets.exe --verify          full check -> offsets_report.txt
ow2_offsets.exe --autoupdate      edits the statics in offsets.hpp automatically (no build)
ow2_offsets.exe --find-offsets    prints every signatures.ini match + rva
ow2_offsets.exe --scan-capacity   suggests ENTITY_CAPACITY
ow2_offsets.exe --calibrate       suggests hp/team/uid offsets
ow2_offsets.exe --dump-heroes     hero table + live ids
ow2_offsets.exe --gen-signatures  regenerates signatures.ini
```

---

## 4) Manual edit of offsets.hpp (step by step)
1. Open `ow2-aimassist\src\offsets.hpp` in Notepad.
2. Find the name (for example `ENTITY_LIST`) — the line looks like:
   `inline constexpr uint64_t ENTITY_LIST            = 0x3B85A38;`
3. Replace the number after `=` with the new one (e.g. `0x3D12345`) — **without** touching anything else.
4. Save (Ctrl+S).
5. Go back and run `update.bat` (rebuilds + verifies). It must show `0 FAIL`.
6. (Only after the check passes) if many addresses changed: run `ow2_offsets.exe --gen-signatures` to refresh the signatures.

> Automatic backup: `src\offsets.hpp.bak` (created on every auto-edit). To roll back: copy it over `offsets.hpp`.

---

## 5) When should I send it to you?
Send `update_log.txt` or `offsets_report.txt` if:
- `comp_decrypt` failed, or
- `sig:NAME : pattern no longer matches` (all or most signatures), or
- `entities 0` while you are inside a match, or
- `entity_list` failed and there is no `cand:` line, or
- anything unclear: a screenshot / the full report.

---

## 6) Important files (all in `build\Release`)
| File | Purpose |
|---|---|
| `update.bat` | quick update (auto + build + verify) |
| `offsets_report.txt` | last full check report |
| `update_log.txt` | log of the last update.bat run |
| `signatures.ini` | the signatures (generated by `--gen-signatures`) |
| `snapshot_before.txt` | state snapshot for comparison (`--snapshot before` / `--diff before`) |
| `..\..\src\offsets.hpp` | the offsets themselves (source) |
| `..\..\src\offsets.hpp.bak` | automatic backup |
