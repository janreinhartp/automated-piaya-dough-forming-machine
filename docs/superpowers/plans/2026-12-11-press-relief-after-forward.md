# Press relief after forward stroke (back pressure)

**Date:** 2026-12-11
**Status:** Proposed. Needs owner approval before implementation.
**Assignee for code:** firmware-engineer (implemented by the Grok implementer, per `AI/Rules/delegation.md`)

## Problem

During Stage B the press advances (R3 Forward) until the dough laser (IN1) reads ready, or until `press_advancement_duration_ms` expires. Then both press solenoids go OFF (`MACHINE_PRESS_HOLDING`). The dough keeps coming out after the forward stops. The pressure in the chamber pushes dough past the stop point. The owner wants a short reverse move after forward stops to relieve that pressure.

## Proposed behaviour

Insert one state between `MACHINE_PRESS_ADVANCING` and `MACHINE_PRESS_HOLDING`:

1. **`MACHINE_PRESS_RELIEF`**: Press REV (R4) ON for `press_relief_duration_ms`. R3 OFF. Everything else as in PRESS_HOLDING.
2. Then the existing **`MACHINE_PRESS_HOLDING`** runs unchanged (both press solenoids OFF, `press_hold_duration_ms`).

If `press_relief_duration_ms` is 0, skip `MACHINE_PRESS_RELIEF` entirely. Behaviour must then match the current firmware exactly.

Both exits from PRESS_ADVANCING go through relief: the dough-ready exit and the timeout exit.

The relief runs every forming cycle, not only at batch start.

## Why this is a time-based move

The press valve is now a 4V230C-08 (5/3 closed-centre), which replaces the 4V220-08 (detented 5/2). The press has no position sensor, so the reverse move is a timed pulse, like the forward move. The relief pulse still needs to be tuned on the machine with the new valve. Its length is a starting estimate and must be tuned on the machine. The press return at Start Auto and boot already uses the same R4 pulse pattern.

## Proposed settings

| Field | Type | Default | Min | Max | Notes |
|---|---|---|---|---|---|
| `press_relief_duration_ms` | u32 | 0 | 0 | 2000 | Proposed. Default 0 keeps the current sequence. Max is a proposal to confirm. |

Add it to `machine_settings_t`, `settings_get_defaults()`, `settings_validate()`, and the Settings screen.

**Settings version.** Adding a field changes the blob size. Under the current rule, schema version 4 would reset to defaults and lose tuned values. Either:
- (a) Bump to version 5 with a migration that copies the v4 fields and sets the new one to 0. **Recommended.**
- (b) Bump to version 5 and accept a reset. The owner must re-enter all settings.

Owner to choose.

## Files the implementer may touch

- `main/machine/machine_types.h`: add `MACHINE_PRESS_RELIEF` to `machine_state_t`; add the field to `machine_settings_t`.
- `main/machine/machine_sm.c`:
  - `machine_sm_step_name()`: add `"Press Relief"`.
  - `machine_sm_apply_outputs()`: add `MACHINE_PRESS_RELIEF` → `actuators_press_reverse(true)`, others as in PRESS_HOLDING (mixer off, door off, cutter off, conveyor off, flattener off, press forward off).
  - `machine_sm_tick()`: in the two PRESS_ADVANCING exits, enter `MACHINE_PRESS_RELIEF` with `press_relief_duration_ms` when it is greater than 0; otherwise enter `MACHINE_PRESS_HOLDING` as now. In the RELIEF deadline case, enter `MACHINE_PRESS_HOLDING` with `press_hold_duration_ms`.
- `main/machine/settings.c`, `settings.h`: default, validation, version and migration.
- `main/hmi/screens/scr_settings.c`: show and edit the new field.
- `main/hmi/graphics/process_map.c` and `machine_drawing.c`: handle the new state wherever the other press states are handled. Check with grep for `MACHINE_PRESS_HOLDING`.
- `docs/MACHINE_SEQUENCE.md`, `docs/SETTINGS_SPECIFICATION.md`, `docs/OPEN_DECISIONS.md`: update in the same change.

## Do not touch

- The dough laser read (`sensors.c`), the `0x00FD` link, the boot press return, the press return at Start Auto.
- The relay HAL and the N4D8B08 driver. The press mutual exclusion already closes the opposite channel first.
- Pin assignments and wiring.
- The pause, stop and fault logic, except as needed so that a paused relief stops R4 and resumes its remaining time.

## Pause, stop, fault

- Pause during RELIEF: R4 OFF (the generic PAUSED path already does this). Resume continues the remaining relief time.
- Stop and fault: all outputs safe, as now.

## Acceptance checks

1. Build with ESP-IDF 5.4.3 (environment must be repaired first; see the owner note).
2. With `press_relief_duration_ms = 0`, the state sequence and outputs are identical to the current firmware. Check with a state trace.
3. With relief > 0 and an IN1 dough-ready exit: R4 ON for exactly the relief time, R3 OFF throughout, then both press outputs OFF for the hold time.
4. With relief > 0 and a timeout exit: same as 3.
5. Pause and resume during relief: R4 OFF while paused; the remaining relief time resumes.
6. No state ever has R3 and R4 both ON.
7. Settings: the new field appears on the Settings screen, validates at its limits, and saves to NVS.
8. Settings migration: a v4 blob keeps its values and gets `press_relief_duration_ms = 0` (if option a is chosen).
9. Docs updated; no change to other documented behaviour.

Host tests do not exist yet. Checks 2–6 can be written as a host test if the owner wants one; otherwise they are verified by reading the code and a bench run.

## Bench

Tune `press_relief_duration_ms` on the machine, starting small. Watch the chamber: too much relief pulls dough back and leaves a gap; too little does nothing. Record the chosen value in `SETTINGS_SPECIFICATION.md` with the date.

## Open questions for the owner

1. Approve the approach (one REV pulse between forward and hold, every cycle).
2. Settings migration: (a) migrate, or (b) reset.
3. Default and maximum: 0 ms default and 2000 ms max, as proposed?
4. Should the relief also run after the boot and Start Auto press returns? Proposed: no.
