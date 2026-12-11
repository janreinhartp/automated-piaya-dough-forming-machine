# Machine Sequence and State Machine

Describes the working-tree behaviour (uncommitted, 2026-12-11). Items marked **OPEN** are decisions or verifications still pending; see `OPEN_DECISIONS.md`.

## Operating modes

| Mode | Behavior |
|------|----------|
| Recovery locked | After every boot/power restore until operator acknowledges Recovery screen |
| Manual | Individual actuator commands with interlocks |
| Automatic | Full production sequence to target quantity |
| Fault | Outputs safe; requires clear/ack path |

## Boot (power-up)

1. NVS settings load. Invalid or old blob → defaults.
2. N4D8B08 init: UART, close-all (`0x0800`), then `0x00FD = 0x0000` so IN1 is not linked to any relay.
3. If init succeeded: **Press REV** energised for `press_return_duration_ms` (default 2000 ms), then all outputs safe. **OPEN (D1):** this runs before the Recovery acknowledgement. See the note under Recovery.
4. If init failed: no press return; HMI runs with outputs unavailable.
5. `machine_task` starts with Recovery locked. HMI opens on the Recovery screen.

## Start Auto: Stage A — press return, mixing and dough transfer

Start Auto is refused unless Recovery is acknowledged and the settings validate.

| # | State | Outputs | Ends when |
|---|-------|---------|-----------|
| 0 | `PRESS_RETURNING` | Press REV ON (R4); all others OFF | `press_return_duration_ms` |
| 1 | `MIXING` | Mixer ON (R7); press coast | `mixing_duration_ms` |
| 2 | `MIXING_COMPLETE` | Mixer OFF | 50 ms |
| 3 | `DOOR_OPENING` | Mixer ON (R7); door extend (R5) | `door_open_duration_ms` |
| 4 | `DOUGH_TRANSFER` | Mixer ON (R7); door extend (R5) | `dough_transfer_duration_ms` |
| 5 | `DOOR_CLOSING` | Mixer OFF; door de-energised (spring return) | `door_close_duration_ms` |

The mixer runs while the door is open so dough keeps feeding into the press chamber. It stops when the door starts to close.

## Stage B — repeating forming cycle

Until `current_quantity >= target_quantity`:

1. **Press advance** (`PRESS_ADVANCING`): Press FWD ON (R3); mixer and door OFF. The machine polls IN1 (dough laser) every tick.
   - If the laser reads dough-ready (IN1 with polarity applied) → go to step 2 early.
   - If `press_advancement_duration_ms` elapses first → go to step 2. The timer is the maximum, not the target.
   - A failed IN1 read is logged and the timer governs. It does not fault the batch.
2. **Press hold** (`PRESS_HOLDING`): both press solenoids OFF (coast); commanded hold timer `press_hold_duration_ms`. This is a timer, not a verified position.
3. **Cut** (`CUTTER_EXTENDING` → `CUTTER_RETRACTING`): R1 ON for `cutter_extend_duration_ms`, then OFF and wait `cutter_return_duration_ms`.
4. **Convey** (`CONVEYOR_RUNNING`): R6 ON for `conveyor_duration_ms`.
5. **Flatten** (`FLATTENER_EXTENDING` → `FLATTENER_RETRACTING`): R2 ON for `flattener_extend_duration_ms`, then OFF and wait `flattener_return_duration_ms`.
6. **Count** (`COUNTER_UPDATE`): increment. If below target, repeat from step 1; else complete.

The press does **not** reverse each cycle. Accumulated advancement stays until a Press REV (manual, or the press return at the next Start Auto). The Start Auto press return gives each batch a known starting point.

## State enumeration

| State | Description |
|-------|-------------|
| `MACHINE_IDLE` | Safe outputs; may be recovery-locked |
| `MACHINE_PRESS_RETURNING` | Press REV timed pulse at batch start |
| `MACHINE_MIXING` | Mixer running |
| `MACHINE_MIXING_COMPLETE` | Mixer stopped; 50 ms transit |
| `MACHINE_DOOR_OPENING` | Door extend commanded; mixer still running |
| `MACHINE_DOUGH_TRANSFER` | Door open dwell; mixer still running |
| `MACHINE_DOOR_CLOSING` | Door de-energised; mixer stopped |
| `MACHINE_PRESS_ADVANCING` | Press FWD; ends on IN1 ready or timer |
| `MACHINE_PRESS_HOLDING` | Both press solenoids OFF; commanded hold timer |
| `MACHINE_CUTTER_EXTENDING` | Cutter extend |
| `MACHINE_CUTTER_RETRACTING` | Cutter OFF + return wait |
| `MACHINE_CONVEYOR_RUNNING` | Conveyor ON |
| `MACHINE_FLATTENER_EXTENDING` | Flattener extend |
| `MACHINE_FLATTENER_RETRACTING` | Flattener OFF + return wait |
| `MACHINE_COUNTER_UPDATE` | Increment and decide next |
| `MACHINE_PAUSED` | Sequence frozen; see pause policy |
| `MACHINE_STOPPING` | Declared in the enum; the current Stop path goes straight to IDLE |
| `MACHINE_COMPLETED` | Target reached; safe outputs |
| `MACHINE_FAULT` | Fault latched; safe outputs |

## Transition diagram (automatic)

```mermaid
stateDiagram-v2
  [*] --> IDLE
  IDLE --> PRESS_RETURNING: StartAuto
  PRESS_RETURNING --> MIXING: pressReturnDone
  MIXING --> MIXING_COMPLETE: mixTimerDone
  MIXING_COMPLETE --> DOOR_OPENING: auto
  DOOR_OPENING --> DOUGH_TRANSFER: doorOpenTimerDone
  DOUGH_TRANSFER --> DOOR_CLOSING: transferTimerDone
  DOOR_CLOSING --> PRESS_ADVANCING: doorCloseTimerDone
  PRESS_ADVANCING --> PRESS_HOLDING: IN1 ready OR advanceTimerDone
  PRESS_HOLDING --> CUTTER_EXTENDING: holdDone
  CUTTER_EXTENDING --> CUTTER_RETRACTING: cutterExtDone
  CUTTER_RETRACTING --> CONVEYOR_RUNNING: cutterRetDone
  CONVEYOR_RUNNING --> FLATTENER_EXTENDING: conveyorDone
  FLATTENER_EXTENDING --> FLATTENER_RETRACTING: flatExtDone
  FLATTENER_RETRACTING --> COUNTER_UPDATE: flatRetDone
  COUNTER_UPDATE --> PRESS_ADVANCING: qtyBelowTarget
  COUNTER_UPDATE --> COMPLETED: qtyReached
  COMPLETED --> IDLE: AckComplete
```

Any active auto state → `PAUSED` on Pause; `PAUSED` → prior state on Resume (`state_before_pause`).
Any non-idle auto state → Stop → `IDLE` with all outputs safe.
Fault conditions → `FAULT` (`FAULT_IO_COMM` on a failed relay write).

Timing uses **elapsed time** in `machine_task` (`esp_timer`), never the LVGL refresh period.

## Pause behavior

Pause **blocks advancement to the next process state**. While paused:

| Subsystem | Policy |
|-----------|--------|
| Mixer | OFF |
| Conveyor | OFF |
| Door / cutter / flattener | De-energised (spring return toward rest) |
| Press (R3/R4) | Both OFF; pneumatic motion may continue briefly; commanded hold only |
| Timers | Remaining time for the interrupted step is frozen and resumes |

The HMI must not imply verified stopped cylinders.

## Stop behavior

Stop ends automatic sequencing and drives **all outputs to safe idle** (close-all; see IO_MAPPING for the polarity question).

| Topic | Policy |
|-------|--------|
| Press position | Remains wherever the pneumatics left it; not homed on Stop |
| Remaining dough | Operator must clear and inspect before the next Start |
| Counter | Retains last `current_quantity` for display |
| Mode | IDLE; Manual allowed only if Recovery is unlocked |

## Completion

On target reached:

1. Enter `MACHINE_COMPLETED`.
2. All outputs safe OFF.
3. HMI shows Production Complete.
4. Persist the history record.
5. Operator acknowledges → `MACHINE_IDLE`.

## Recovery after E-stop / power loss

E-stop removes power including the ESP32. On boot:

1. Runtime sequence state is discarded (no resume mid-cycle).
2. Settings and history load from NVS.
3. N4D8B08 init, then the **boot press return** (see Boot above).
4. Recovery screen is mandatory. Manual and Auto are disabled until acknowledged.
5. Operator inspects press position, dough, guards → Acknowledge → IDLE unlocked.

> **OPEN (D1): the boot press return runs before the operator acknowledges Recovery.**
> The approved 2026-12-01 spec requires it, but the rule above says the operator inspects the machine before any motion. Confirm which applies before commissioning. Options: keep the boot press return and document it as an explicit exception, or move it behind the Recovery acknowledgement.

## Manual mode notes

- One command path through the actuator API, with the same interlocks.
- Press FWD and REV are mutually exclusive in the HAL.
- Manual commands are rejected while Automatic is running and while Recovery is locked.
- Motion confirmation dialogs are implemented in `scr_manual.c` for OPEN (door), FWD, REV and EXT (cutter/flattener). Not yet tested on the HMI.
- **Not implemented:** leaving Manual does not force outputs safe. Only the All-Safe button does. Required by this doc; see OPEN_DECISIONS D9.

## Related

- [SETTINGS_SPECIFICATION.md](SETTINGS_SPECIFICATION.md)
- [SAFETY_AND_FAULT_HANDLING.md](SAFETY_AND_FAULT_HANDLING.md)
- [IO_MAPPING.md](IO_MAPPING.md)
- [OPEN_DECISIONS.md](OPEN_DECISIONS.md)
