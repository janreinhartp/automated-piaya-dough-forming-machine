# Task 01: Press relief after forward stroke

- **Project:** `automated-piaya-dough-forming-machine` (repo at `C:\Thesis 2026\automated-piaya-dough-forming-machine`)
- **Plan:** `docs/superpowers/plans/2026-12-11-press-relief-after-forward.md` (owner approved on 2026-12-11; decisions below)
- **Implementer:** `automated-piaya-dough-forming-machine-grok`
- **Status:** done (reviewed 2026-12-11)

## Goal
After the press forward stops (dough-ready or timeout), run a timed Press REV pulse (`press_relief_duration_ms`) before the existing press hold. The relief pulse counters dough overrun. With the setting at 0 the sequence must be identical to the current firmware.

## Decisions already made by the owner (do not change)
1. Relief runs every forming cycle, not after boot or Start Auto press returns.
2. Settings migration: **migrate** the existing v4 blob to the new layout, keeping all current values and setting `press_relief_duration_ms = 0`. Do not reset settings.
3. Default 0 ms. Min 0 ms. Max 2000 ms.

## Context to read first
- `CLAUDE.md`, `AI/Rules/delegation.md` (implementer section) from `C:\JRES`
- `docs/superpowers/plans/2026-12-11-press-relief-after-forward.md` (full plan)
- `docs/MACHINE_SEQUENCE.md` (Stage B, state enumeration, pause)
- `docs/SETTINGS_SPECIFICATION.md` (fields, NVS layout, validation)
- `docs/HARDWARE_ARCHITECTURE.md` (press valve 4V230C-08, closed centre; speed controllers on each cylinder port)

## Files
- Modify: `main/machine/machine_types.h` (new state `MACHINE_PRESS_RELIEF`; new field `press_relief_duration_ms` in `machine_settings_t`)
- Modify: `main/machine/machine_sm.c` (step name, apply outputs, tick transitions)
- Modify: `main/machine/settings.c`, `main/machine/settings.h` (default, validation, schema version 5, migration from v4)
- Modify: `main/hmi/screens/scr_settings.c` (show and edit the new field, same style as the other timing fields)
- Modify: `main/hmi/graphics/process_map.c`, `main/hmi/graphics/machine_drawing.c` (handle the new state wherever `MACHINE_PRESS_HOLDING` is handled; find with grep)
- Modify docs in the same change: `docs/MACHINE_SEQUENCE.md`, `docs/SETTINGS_SPECIFICATION.md`, `docs/OPEN_DECISIONS.md` (decision log line)

## Do not touch
- `sensors.c`, the dough laser logic and IN1 polarity
- The `0x00FD` link, the boot press return, the Start Auto press return
- `components/n4d8b08/` and `main/machine/relays.c` (the relay HAL already closes the opposite press channel first)
- Pin assignments, wiring, electrical ratings
- The mixer, door, cutter, conveyor and flattener sequencing, except where the new state must turn them off the same way PRESS_HOLDING does
- Anything in `.vscode/`

## Hardware facts (from the repo docs only)
| Signal | Pin / address | Level / range | Source |
|---|---|---|---|
| Press Forward | Logical R3 → N4D8B08 channel 3 (register `0x0003`) | ON = FC06 open `0x0100` | `docs/IO_MAPPING.md` |
| Press Reverse | Logical R4 → N4D8B08 channel 4 (register `0x0004`) | ON = FC06 open `0x0100` | `docs/IO_MAPPING.md` |

Anything not in this table is unknown: ask, do not guess. Relay coil polarity is unverified (OPEN_DECISIONS D3); do not change the polarity logic.

## Required behaviour
1. Add `MACHINE_PRESS_RELIEF` to `machine_state_t`, placed between `MACHINE_PRESS_ADVANCING` and `MACHINE_PRESS_HOLDING`.
2. In `machine_sm_tick()`, both exits from `MACHINE_PRESS_ADVANCING` (dough-ready and timeout) must go to:
   - `MACHINE_PRESS_RELIEF` with duration `press_relief_duration_ms`, if that value is greater than 0;
   - otherwise `MACHINE_PRESS_HOLDING` with `press_hold_duration_ms`, exactly as now.
3. When `MACHINE_PRESS_RELIEF` ends (deadline), enter `MACHINE_PRESS_HOLDING` with `press_hold_duration_ms`.
4. `machine_sm_apply_outputs()` for `MACHINE_PRESS_RELIEF`: Press REV ON (`actuators_press_reverse(true)`), Press FWD OFF, and the same OFF calls as `MACHINE_PRESS_HOLDING` for mixer, door, cutter, conveyor and flattener. Never energise R3 and R4 together (the HAL already enforces this; do not bypass it).
5. `machine_sm_step_name()` returns `"Press Relief"` for the new state.
6. Pause during RELIEF: the existing PAUSED path must turn R4 off. Resume continues the remaining relief time (the existing pause-remaining logic must cover the new state).
7. Stop and fault: unchanged (all outputs safe).
8. Settings:
   - `press_relief_duration_ms` (u32), default 0, min 0, max 2000 ms, in `settings_get_defaults()` and `settings_validate()`.
   - Schema version 5. On load, a v4 blob must be migrated: copy every existing field, set `press_relief_duration_ms = 0`, and save as v5. Only fall back to defaults if the blob is unreadable. Document the migration in `SETTINGS_SPECIFICATION.md`.
9. Settings screen: the new field is visible, editable and validated, like the other timing fields. Save writes NVS.

## Constraints
- ESP-IDF 5.4.3 (`sdkconfig`). No new dependencies. C only, same style as the surrounding code.
- Keep the state machine timer-based (elapsed time, no `delay()`), as in the rest of `machine_sm.c`.
- No change to hardware, pins or wiring.

## Acceptance checks
- [ ] Build: `idf.py build` succeeds (run from the repo root with the ESP-IDF 5.4.3 environment; if the environment is missing, report that and do not install anything).
- [ ] With `press_relief_duration_ms = 0`: the state sequence and outputs are the same as before the change (check by reading the diff and a state trace).
- [ ] With relief > 0, dough-ready exit: R4 ON for exactly the relief time, R3 OFF throughout, then the hold.
- [ ] With relief > 0, timeout exit: same as above.
- [ ] Pause during relief: R4 off while paused; resume continues the remaining time.
- [ ] Never R3 and R4 both ON in any state.
- [ ] Settings: new field validates at 0, 2000 and out-of-range values; a v4 blob keeps all its values after migration.
- [ ] Docs updated: `MACHINE_SEQUENCE.md`, `SETTINGS_SPECIFICATION.md`, `OPEN_DECISIONS.md`.

## Out of scope
- Tuning the relief value on the machine (owner does this on the bench).
- Host tests: none exist in this repo. Do not add a test framework without approval.
- Committing or pushing (the lead reviews first).

<!-- The implementer appends "## Implementer report" below. The lead appends "## Review" below that. -->

## Implementer report

- **Result:** done

### Files changed
- `main/machine/machine_types.h` — `MACHINE_PRESS_RELIEF` between `MACHINE_PRESS_ADVANCING` and `MACHINE_PRESS_HOLDING`; `press_relief_duration_ms` after `press_advancement_duration_ms`.
- `main/machine/machine_sm.c` — step name `"Press Relief"`, relief outputs, both advance exits, relief deadline → hold.
- `main/machine/settings.h` — `SETTINGS_PRESS_RELIEF_MAX_MS` 2000.
- `main/machine/settings.c` — default 0, validation, schema version 5, v4 field copy and save.
- `main/hmi/screens/scr_settings.c` — "Press relief (s)" between Press advance and Press hold. Bind array is 15.
- `main/hmi/graphics/process_map.c` — relief ranks with the press station.
- `docs/MACHINE_SEQUENCE.md`, `docs/SETTINGS_SPECIFICATION.md`, `docs/OPEN_DECISIONS.md`.

### What was done
After press forward stops, `enter_after_press_advance()` enters `MACHINE_PRESS_RELIEF` for `press_relief_duration_ms` when that value is greater than 0. Both the dough-ready exit and the timeout exit use that helper. When the value is 0 the helper calls `enter(PRESS_HOLDING, press_hold_duration_ms)`, the same transition as before, and `MACHINE_PRESS_RELIEF` is not entered. When the relief deadline is reached, the tick enters `MACHINE_PRESS_HOLDING` with `press_hold_duration_ms`.

Relief outputs: mixer, door, cutter, conveyor and flattener OFF, and `actuators_press_reverse(true)`. That HAL call closes R3 before it opens R4. No state commands R3 and R4 on together. Pause, resume, stop and fault were not rewritten. `MACHINE_PAUSED` already coasts the press, so R4 is off while paused. Resume restores `state_before_pause` and the stored remaining time, which covers relief. Boot and Start Auto still use `MACHINE_PRESS_RETURNING` only.

Settings schema is 5. A v4 blob whose length matches `settings_blob_v4_t` is copied field by field, `press_relief_duration_ms` is set to 0, validated, and saved as v5. The v4 layout is static-asserted at 64 bytes with `modbus_baud` at offset 60; the ESP-IDF 5.4.3 build compiled that assert. Any other version, a short or long blob, or a blob that fails validation still loads defaults and is not written back. `settings_validate()` accepts 0 and 2000 and rejects any value above 2000. The Settings screen edits the field in seconds like the other durations. Save writes NVS.

### State trace (read from the code; no host test in this repo)
1. `press_relief_duration_ms == 0`: dough-ready and timeout both call `enter(MACHINE_PRESS_HOLDING, press_hold_duration_ms)`. Outputs are the existing hold case (`actuators_press_coast()`). Relief is never entered.
2. Relief greater than 0, dough-ready: `enter(MACHINE_PRESS_RELIEF, press_relief_duration_ms)` then, on that deadline, `enter(MACHINE_PRESS_HOLDING, press_hold_duration_ms)`. During relief, R4 is commanded ON and R3 is commanded OFF.
3. Relief greater than 0, timeout: same helper and the same two states as 2. Only the log line differs.
4. Pause in relief: state becomes `MACHINE_PAUSED`, `pause_remaining_ms` is the time left, and `MACHINE_PAUSED` outputs call `actuators_press_coast()` so R4 is off. Resume sets the state back to `MACHINE_PRESS_RELIEF` and arms the deadline with the remaining time, which turns R4 on again.
5. Stop and fault still take the existing safe path (`actuators_all_safe()`).
6. R3 and R4 are never both commanded ON. Advance uses forward only, relief uses reverse only, hold and pause use coast.

The relief pulse ends on the first tick at or after its deadline, the same elapsed-time rule as the other steps. It can be late by one `machine_task` period.

### Build and test
`idf.py build` succeeded with ESP-IDF 5.4.3 (`IDF_PATH=C:\esp\v5.4.3\esp-idf`). The default user tools path had no 5.4 Python env, so the existing install at `IDF_TOOLS_PATH=C:\Espressif` was used. Nothing was installed. Result: `Project build complete`, `16_LVGL_UI.bin` 0x182e50 bytes. No compiler errors. The v4 size assert compiled, so this toolchain's v4 blob is 64 bytes.

No host tests were added. Checks for sequence, pause and mutual exclusion are the trace above. Settings limits are the `settings_validate()` checks. Migration was not run against a device NVS blob. Firmware was not flashed.

### Deviations
- `main/hmi/graphics/machine_drawing.c` was not edited. It has no `MACHINE_PRESS_HOLDING` case. The station rail comes from `hmi_process_map_from_status()`, and `process_map.c` now ranks `MACHINE_PRESS_RELIEF` with the press station, so the drawing follows.
- `docs/CHANGELOG.md` does not exist and was not created. `README.md` and `docs/IMPLEMENTATION_STATUS.md` still describe schema v4. They are outside this brief's file list.
- If the v4→v5 save fails, the migrated values stay in RAM and the save is tried again on the next boot. A successful load saves version 5.

### Open questions
None. Changes are uncommitted. Not flashed.

## Review
- **Reviewer:** lead (Claude), 2026-12-11
- **Checked:** `git diff` of `machine_sm.c`, `machine_types.h`, `settings.c`. Relief is skipped at 0, both advance exits go through one helper, relief uses R4 only, pause and resume covered. The v4 layout is static-asserted and the migration validates before saving.
- **Build:** `idf.py build` re-run by the lead with ESP-IDF 5.4.3, exit 0, `Project build complete`.
- **Result:** accepted. Not flashed. Not bench-tested. Not committed.
- **Follow-ups:** the README and IMPLEMENTATION_STATUS schema notes were updated by the lead. Board must be checked before flashing: a v2 or v3 blob gets defaults, not migrated values.
