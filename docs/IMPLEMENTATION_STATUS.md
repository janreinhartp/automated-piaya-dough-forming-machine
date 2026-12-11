# Implementation Status

What the firmware actually does, checked against the source on 2026-12-11. Each row names the file where the behaviour lives.

- Repo: `automated-piaya-dough-forming-machine`, branch `main`
- Last commit: `6e3e423` (2026-11-26, "Update relay channel map and split settings keypad layout.")
- Working tree: **uncommitted**. 24 tracked files modified (including `main/CMakeLists.txt`, which adds `sensors.c`), `main/machine/sensors.c/.h` untracked, and two approved specs untracked (5 untracked files in total).
- Build: **passes** with ESP-IDF 5.4.3 (2026-12-11, `idf.py build` run from PowerShell; Git Bash refuses to run `idf.py`). Binary 0x182e50 bytes, 81% of the app partition free. Not flashed.
- Bench: **nothing verified on the machine.** No flash, no relay wiring check, no laser test is recorded.
- Tests: **no host or on-target test programs** exist in the repo.

## 1. Committed (HEAD `6e3e423`)

| Feature | Where | Notes |
|---|---|---|
| N4D8B08 Modbus RTU driver: FC06 open/close, close-all, FC03 read | `components/n4d8b08/n4d8b08.c` | UART1, TX GPIO16, RX GPIO15, 8N1; retries 3×; checks CRC and echo |
| Relay HAL R1–R8 → channels 1–8 | `main/machine/relays.c` | Skips redundant writes; marks state unverified after a failed write |
| Press mutual exclusion | `relays.c` `relays_set()` | Opposite press channel is closed before the other is opened |
| Actuator API | `main/machine/actuators.c` | Named calls for mixer, door, press, cutter, conveyor, flattener |
| Automatic sequence, Stage A and Stage B | `main/machine/machine_sm.c` | Timer-based. The HEAD version has no press return, mixer hold or laser; those are in section 2 |
| Pause / Resume / Stop | `machine_sm.c`, `machine_task.c` | Pause freezes remaining step time |
| Fault latch `FAULT_IO_COMM` on relay failure | `machine_sm.c` `machine_sm_handle_io_error()` | |
| Recovery gate: Start Auto and Manual rejected until acknowledged | `main/machine/safety.c`, `machine_task.c` | |
| Recovery checklist and acknowledgement button | `main/hmi/screens/scr_recovery.c` | Records operator acknowledgement, not sensor confirmation |
| Start, Pause, Resume, Stop, Fault clear from the HMI | `scr_auto.c`, `scr_auto_run.c`, `scr_dashboard.c` | |
| Manual commands for each actuator | `scr_manual.c`, `machine_task.c` | Manual is refused while Auto runs or while locked |
| Motion confirmation dialog for OPEN, FWD, REV, EXT | `scr_manual.c` | Cancel / Confirm before the command is sent |
| I/O self-test, R1–R8, 500 ms each, then all safe | `machine_task.c` `handle_manual()` | Listen for clicks; check outputs physically |
| All-safe button | `scr_manual.c` | Manual action only |
| Settings: validate before save | `scr_settings.c` | Shows "Invalid values - not saved" |
| Settings: restore defaults changes RAM only until Save | `scr_settings.c` `on_defaults()` | |
| Settings: edit locked while Auto runs | `scr_settings.c` (checks `auto_active`) | |
| NVS settings, schema v2 | `main/machine/settings.c` | Invalid blob loads defaults silently |
| Production history on completion | `machine_sm.c` → `history.c` | Keys `last_qty`, `total_cycles`, `last_duration_ms`, `last_unix` |
| Dashboard shows COMPLETED; History screen | `scr_dashboard.c`, `scr_history.c` | |
| LVGL screens: Recovery, Dashboard, Manual, Auto, Settings, History | `main/hmi/screens/` | Layouts ported from Figma. Usability not yet reviewed on hardware |
| Display config 1024 × 600 RGB | `components/rgb_lcd_port/rgb_lcd_port.h` | |

## 2. Working tree (uncommitted)

These are the approved 2026-12-01 and 2026-12-05 changes, plus the input-link fix.

| Feature | Where | Spec | Status |
|---|---|---|---|
| Boot press return: Press REV for `press_return_duration_ms`, then all safe | `main/main.c` | 2026-12-01 | Implemented. Runs **before** Recovery acknowledgement (OPEN_DECISIONS D1) |
| Press return at each Start Auto (`MACHINE_PRESS_RETURNING`) | `machine_sm.c` | 2026-12-01 | Implemented |
| Mixer stays ON during door opening and dough transfer; OFF at door closing | `machine_sm.c` | 2026-12-01 | Implemented |
| Setting `press_return_duration_ms` (default 2000, 50–30000) | `settings.c/.h`, `machine_types.h` | 2026-12-01 | Implemented |
| Dough laser on N4D8B08 IN1 (FC03 `0x0081`); `dough_sensor_active_high` (default 1) | `main/machine/sensors.c`, `machine_sm.c` | 2026-12-05 | Implemented. Press advance ends on dough-ready; the timer is the maximum. Wiring and polarity **unverified** |
| `dough_ready` status on Auto and Manual screens | `machine_task.c`, `scr_auto_run.c`, `scr_manual.c` | 2026-12-05 | Implemented |
| `0x00FD` set to `0x0000` at init, so IN1 cannot drive R1 | `n4d8b08.c` `n4d8b08_init()` | 2026-12-05 | Implemented as **write only** (D6) |
| Settings schema v4 | `settings.c` | — | Implemented. HEAD is v2; old blobs load defaults |
| Press relief: Press REV for `press_relief_duration_ms` after the forward stroke, before the hold (`MACHINE_PRESS_RELIEF`). Default 0 (off), max 2000 ms | `machine_sm.c`, `settings.c/.h`, `scr_settings.c` | 2026-12-11 plan | Implemented by piaya-grok; build passes; not bench-tested. Relief runs on both forward exits |
| Settings schema v5 with v4→v5 migration (copies all v4 values, relief = 0) | `settings.c` | 2026-12-11 plan | Implemented. A board last flashed with v2 or v3 gets defaults, not migrated values |

## 3. Not implemented, or not verified

| Item | Status | Where it is tracked |
|---|---|---|
| Relay coil polarity (which contact state energises a load) | **Unverified.** Logical ON is sent as `0x0100` (open); safe idle is close-all `0x0800`. The datasheet summary does not say which contact state energises a coil. | D3 |
| `machine_task` on the task watchdog | **Not subscribed.** `sdkconfig` enables the TWDT (5 s timeout, log only, `CONFIG_ESP_TASK_WDT_PANIC` not set; idle tasks checked). No `esp_task_wdt_add()` call exists, so a hung machine task is not detected. | D2 |
| GPIO6 hardware watchdog (equipment protection) | **Not implemented.** Required by the design repo. GPIO6 is defined as `LED_GPIO_PIN` in `components/gpio/gpio.h` with no caller in `main/`. | D2 |
| Force outputs safe on leaving Manual | **Not implemented.** Only the All-Safe button does it. `scr_manual.c` has no exit handler. | D9 |
| HMI warning when NVS settings are invalid | **Not implemented.** `settings_load()` silently falls back to defaults; `main.c` ignores its return value. | D10 |
| `0x00FD` read-back and fault on non-zero | **Not implemented** | D6 |
| Laser leading-edge check at press-advance start | **Not implemented** | D5 |
| `MACHINE_STOPPING` state | Declared in the enum and named in `process_map.c`, but never entered. Stop goes straight to IDLE | — |
| Host or on-target tests | **None in repo** | `TEST_PLAN.md` |
| Contactor or VFD wiring for R6 conveyor and R7 mixer | Not designed in this repo | H5 |
| Valve coil voltage; N4D8B08 supply voltage | Unconfirmed | H2, H4 |
| Press hold on 4V230C-08 (closed-centre) with speed controllers (creep, stroke speed) | Valve changed; speed controller model to confirm; hold and creep not measured | M1 |
| Board label confirmed on the bench | Panel config is 1024 × 600 (a 7-inch panel); physical board not checked | D7 |

## 4. Next steps (need owner decisions first)

1. Owner decides D1 (boot press return before Recovery) and D2 (machine task watchdog and GPIO6).
2. Meter the N4D8B08 channel contacts with coils disconnected, to settle relay polarity (D3). No load is wired until this is recorded.
3. Decide D9 and D10 (force-safe on Manual exit; NVS warning).
4. Write host tests for the state machine (none exist).
5. Commit the working tree when the owner asks, as separate commits: press return, dough sensor, docs.
6. Bench-verify without loads: boot sequence, IN1 with a known beam state, `0x00FD` read-back.
