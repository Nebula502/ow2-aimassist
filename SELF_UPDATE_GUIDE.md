# "Do it yourself" Guide — updating the offsets without me (ow2-aimassist)

> Every step is run from: `C:\Users\PCD\AppData\Roaming\Sam666\workspace\ow2-aimassist\build\Release`

---

## Step 0 — before any patch (backup)
Copy the whole `build\Release` folder together with `src\offsets.hpp` into a folder named `backup_good\`
(this is your "working" copy to roll back to).

---

## Step 1 — run the auto update
1. Open the game and enter a **match** (not the menu).
2. Double-click `update.bat` (run it as administrator: right click -> Run as administrator).
3. Look at the last line in the window:
   - `RESULT: 17 OK, 0 SUSPECT, 0 FAIL` -> **done. Do nothing else.**
   - if there is a `FAIL` -> continue with step 2.

---

## Step 2 — where did it fail?
Open `offsets_report.txt` and find the **first** line with `[FAIL]`.
Write down the name of the check that failed and match it in the table below:

### 2.1 Offset checks (fixable with the same tools)
| Check | Fix without me |
|---|---|
| `attach` | run the tool as administrator and make sure the game is running |
| `entity_list` | the next line gives you `cand: ENTITY_LIST = 0xNEW ...` -> edit the number in `offsets.hpp` (step 3) -> `update.bat` |
| `capacity` | run `ow2_offsets.exe --scan-capacity` -> take the line `candidate rva=0x... value=...` whose value is a power of two -> edit `ENTITY_CAPACITY` in `offsets.hpp` -> `update.bat` |
| `hp` | run `ow2_offsets.exe --calibrate` -> in the `[hp]` section take the offsets whose value equals your health (e.g. 250) -> edit `OFF_HEALTH` (current value) and `OFF_HEALTH_MAX` |
| `team` | `--calibrate` -> `[team]` section -> take the offset where `(v>>23)&3` = 1 or 2 (preferably the same team bits) -> edit `OFF_TEAM_FLAGS` (current value 0x58) |
| `unique_id` | `--calibrate` -> `ent+0x138` line (`[uid ent+0x120..0x160]` section) -> take the stable offset != 0 -> edit `ENT_UID` |
| `hero_id` | if the hero id is new: open `src\heroes.cpp` and add a line `{ 0xXXXX, "Name" },` before the last brace -> `update.bat` |
| `sig:NAME` (DIFFERS) | take `cand: NAME = 0xNEW` -> edit the same name in `offsets.hpp` -> `update.bat` |
| `sig:NAME` (no match) | the signature itself is outdated: after finishing all offsets (the check shows 0 FAIL) run `ow2_offsets.exe --gen-signatures` then `update.bat` |
| `entities` is 0 | first: make sure you are inside a match and not the menu. If inside a match -> see case 2.2 |

### 2.2 "Deep" checks (need new numbers from the UC thread for the new build)
| Check | Fix |
|---|---|
| `comp_decrypt` | the decryption constants changed -> `component.ops` numbers from the thread (see step 4) |
| `comp_keys` (after `update.bat`) | `COMP_KEY_OFF` or the `GKEY_PTR` key changed -> numbers from the thread |
| `entities 0` while inside a match | the component numbers (`ids.*`) or `component.*` changed -> step 4 |
| `local_player` failed | `OFF_POS` or the `movement` component -> step 4 |
| `position` failed | `OFF_POS` -> step 4 |

---

## Step 3 — how to edit offsets.hpp (manually)
1. Open `..\..\src\offsets.hpp` with Notepad (right click -> Open with -> Notepad).
2. Find (Ctrl+F) the name, for example `ENTITY_LIST`. The line looks like:
   ```
   inline constexpr uint64_t ENTITY_LIST            = 0x3B85A38;
   ```
3. Change only the number after `=` (e.g. `0x3D12345`) — do not touch anything else.
4. Save (Ctrl+S).
5. Run `update.bat` -> must show `0 FAIL`.

> To roll back: copy `src\offsets.hpp.bak` over `offsets.hpp` (created automatically on every auto edit).

---

## Step 4 — numbers from the UC thread (for cases in 2.2)
1. Open your browser on the UnknownCheats thread:
   `"Overwatch 2 Reversal, Structs and Offsets"` -> open the **last page**.
2. Find the last JSON block posted by the **live-dumper** (it contains `"ids"`, `"hero"`, `"health"`, `"component"`, `"entity"`).
3. Take the numbers from it and put them in `offsets.hpp` with this mapping:

| JSON key | offsets.hpp constant |
|---|---|
| `ids.health` | `COMP_HEALTH` |
| `ids.team` | `COMP_TEAM` |
| `ids.link` | `COMP_LINK` |
| `ids.hero` | `COMP_HERO` |
| `ids.hero_fallback` | `COMP_HERO_FALLBACK` |
| `ids.movement` | `COMP_MOVEMENT` (try the value; `comp_decrypt` must pass) |
| `ids.controller` | `COMP_CONTROLLER` |
| `entity.admin_rva` | `ENTITY_LIST` |
| `entity.uid_entity_off` | `ENT_UID` |
| `component.bitmap_off` | `ENT_BITMAP` |
| `component.index_off` | `ENT_INDEX` |
| `component.table_off` | `ENT_COMP_BASE` |
| `component.ops` (xor/add/ror) | `COMP_C1`, `COMP_C2`, `COMP_C3`, `COMP_R1`, `COMP_R2`, `COMP_R3` |
| `health.pool_base_off` | `OFF_HEALTH_POOL_BASE` |
| `health.pool_stride` | `HEALTH_POOL_STRIDE` |
| `health.pool_cur_off` / `pool_max_off` | `HEALTH_POOL_CUR_OFF` / `HEALTH_POOL_MAX_OFF` |
| `hero.off` | `OFF_HERO_ID` |
| `team.off` | `OFF_TEAM_FLAGS` |
| `movement.position_off` | `OFF_POS` |
| `entity.local_uid.rva` | `CLIENT_GAME` |
| `entity.local_uid.deref_off` | `GA_OFF1` |
| `entity.local_uid.uid_off` | `GA_LOCAL_UID_OFF` |
| the `view` section of the same block | `CAMERA_ENC`, `VM_XOR`, `VM_ADD`, `VM_OFF1`, `VM_OFF2`, `VM_MATRIX_OFF`, `VM_PROJ_OFF` |
| `entity.local_uid.ops` | `GA_C1`, `GA_C2`, `GA_C3` (optional - we rely on camera proximity) |

4. After editing -> `update.bat` -> must show `0 FAIL`.
5. If it passes -> `ow2_offsets.exe --gen-signatures` (to generate new signatures for the new build) then `update.bat` again to confirm.

---

## Step 5 — commands (copy/paste in PowerShell from the Release folder)
```
cd "C:\Users\PCD\AppData\Roaming\Sam666\workspace\ow2-aimassist\build\Release"
ow2_offsets.exe --verify
ow2_offsets.exe --autoupdate
ow2_offsets.exe --find-offsets
ow2_offsets.exe --scan-capacity
ow2_offsets.exe --calibrate
ow2_offsets.exe --dump-heroes
ow2_offsets.exe --gen-signatures
ow2_offsets.exe --snapshot before
ow2_offsets.exe --diff before
```

---

## Step 6 — final checklist
- [ ] `--verify` -> `RESULT: ... 0 FAIL`
- [ ] `--find-offsets` -> `RESULT: OK`
- [ ] ran `--gen-signatures` after the change (if addresses changed)
- [ ] tested `ow2_aimassist.exe` in the game (it works)

---

## If everything fails
- Restore the old copy: copy everything from `backup_good\` over the files.
- Or send me `update_log.txt` + `offsets_report.txt` (it is faster).
