# Open Decisions

Items that are intentionally unresolved or require bench/operator confirmation before commissioning. Firmware architecture can proceed with documented defaults.

## Open now (review of the working tree, 2026-12-11)

These came out of reading the code against the docs. Items D1–D3 should be settled before anything is wired to a load.

| ID | Priority | Topic | Current state | Needs |
|----|----------|-------|---------------|-------|
| D1 | High | **Boot press return before Recovery** | The 2026-12-01 spec runs Press REV for `press_return_duration_ms` at boot, after N4D8B08 init and before the operator acknowledges Recovery. `MACHINE_SEQUENCE.md` says the operator inspects the machine before any motion. | Owner decision: keep as a documented exception, or move it behind the Recovery acknowledgement. |
| D2 | High | **Machine task not on a watchdog; no GPIO6 watchdog** | `sdkconfig` enables the ESP task watchdog (5 s, log only, idle tasks), but `machine_task` is never subscribed (`esp_task_wdt_add` absent), so a hung machine task is not detected. The design repo (`piaya-dough-forming-machine`, `docs/04` §6) requires a GPIO6 watchdog kick as equipment protection; this firmware has none. | Owner decision: (a) subscribe `machine_task` to the TWDT with panic or reset, and (b) carry the GPIO6 watchdog into this design, or record it as not required. Confirm GPIO6 is free before use (see H8). |
| D9 | Medium | **No force-safe on leaving Manual** | `scr_manual.c` has no exit handler. Outputs stay on after leaving Manual unless the operator presses All-Safe. `MACHINE_SEQUENCE.md` requires force-safe on mode exit. | Add a force-safe on Manual exit (firmware), or document the operator rule. |
| D10 | Low | **No HMI warning for invalid NVS settings** | `settings_load()` silently falls back to defaults; `main.c` ignores the return value. `SETTINGS_SPECIFICATION.md` requires a warning. | Add the warning, or document the silent fallback. |
| D3 | High | **Relay coil polarity unverified** | Logical ON sends command `0x0100` ("open" in the module datasheet summary). Safe idle sends close-all `0x0800`. The datasheet summary does not say which contact state energises a coil. If the close state energises a coil, the boot and Stop "safe" state drives every output on. | Meter the N4D8B08 channel contacts with the coils disconnected, record which state is energised, then update the HAL or wiring. Nothing is wired to a load until recorded. |
| D4 | Medium | Dough laser wiring and polarity | IN1 is wired per the board manual (NPN, not yet confirmed on the bench). Default polarity assumes IN1 ON = dough ready. | Bench check with a known beam state; confirm `dough_sensor_active_high`. |
| D5 | Medium | Laser already ready at press-advance start | The state machine ends press advance at once if IN1 already reads ready when `PRESS_ADVANCING` begins. There is no leading-edge check, so a blocked beam would skip the advance. | Decide: require IN1 to go not-ready, then ready, within the advance, or accept the risk. Record the decision. |
| D6 | Medium | `0x00FD` not read back | Written to `0x0000` at init; the firmware never reads it back. The datasheet says a factory reset restores self-locking (`0x0001`). | Add a read-back at init and a fault on any non-zero value (the same check the fish grinder firmware uses). |
| D7 | Low | Hardware board revision | The panel config is 1024 × 600 (`rgb_lcd_port.h`), a 7-inch panel, which matches the 7B. The old README was the 4.3 demo template and has been rewritten. | Read the board label on the bench and record it. |
| D8 | Low | Design repo is the older PCF8575 design | The duplicate `piaya-dough-forming-machine` repo (PCF8575, 24 V safety relay, client drawing alignment, PRD) is superseded by the N4D8B08 design (2026-11-09) but holds documents this repo does not have. | Move the still-valid documents into this repo, then archive the duplicate. See `IMPLEMENTATION_STATUS.md`. |

## Hardware

| ID | Topic | Current assumption | Needs |
|----|-------|--------------------|-------|
| H1 | RS485 DE/RE direction control | **Closed:** Waveshare onboard SP3485 has automatic TX/RX direction; no DE/RE GPIO. Still confirm unplug → Modbus timeout (not a local TX echo mistaken for FC06 success) | N/A |
| H2 | N4D8B08 supply | 12 V vs 24 V is an electrical integration choice | Confirm installed board supply |
| H3 | N4D8B08 channel mapping | Channel 1=R1 … channel 8=R8 | Verify each channel during bench bring-up |
| H4 | Valve coil voltage | Likely 24 V DC (unconfirmed) | Nameplate check |
| H5 | Mixer/conveyor interface | Contactor or VFD DI via relay | Electrical design |
| H6 | Relay duty vs solenoid rate | Module adequate for lab | Check contact rating vs cycle rate |
| H7 | E-stop power topology | Kills ESP32 + loads | Confirm which rails drop |
| H8 | Board EXIO0/6/7 use | Unused | Keep free unless needed |

## Mechanical / pneumatic

| ID | Topic | Current assumption | Risk |
|----|-------|--------------------|------|
| M1 | Press mid-hold with **4V230C-08 (closed-centre) + speed controllers on each cylinder port** | Both solenoids OFF = centre, ports blocked; the press should hold mid-stroke | Replaced the 4V220-08 (detented 5/2, creep possible). Speed controller model and whether it locks the cylinder are unconfirmed. Hold, leakage and stroke speed still to be measured on the bench |
| M2 | Incremental repeatability without sensors | Time + ASP sufficient for product | Dough load variation |
| M3 | Press reset | Press REV pulse at boot and at every Start Auto (2026-12-01 spec); no reset at end of batch | End-of-batch reset still not automated |
| M4 | Door/cutter/flattener spring return times | Settings mins | Tune on machine |

**M1 status (2026-12-11):** the press valve has been changed to a 4V230C-08 (5/3 closed-centre). Owner confirms it locks in centre when no solenoid is energised. Whether the speed controllers also lock is still unconfirmed. The escalation in the earlier plan is done, and no separate Center/Hold command is needed: both solenoids OFF is the centre position. Speed controllers are fitted on each cylinder port. Their model (the design docs name ASP330F, unverified) and any lock behaviour still need confirming. Still to measure: creep under load and stroke speed.

## Electrical uncertainties

| ID | Topic | Notes |
|----|-------|-------|
| E1 | RS485 A/B wiring | Confirm A/B and GND during bring-up (DE/RE is automatic) |
| E2 | Shared grounds | Avoid ground loops with motor VFDs |
| E3 | Inrush on ESP32 supply after E-stop restore | Ensure clean reset |

## Software / product

| ID | Topic | Current assumption |
|----|-------|--------------------|
| S1 | Demo Wi-Fi/SD/RS485/CAN | **Removed** from tree (2026-11-06) |
| S2 | RTC for history timestamps | Best-effort; may be `0` without SNTP/RTC |
| S3 | Language | English v1 |
| S4 | SquareLine deletion | **Removed** `main/ui` + demo `main/user` (2026-11-06) |
| S5 | C vs C++ for new modules | Prefer C to match demo |

## Operator confirmations required

1. N4D8B08 supply, A/B wiring, and channel-by-channel operation (DE/RE confirmed automatic).
2. Accept Recovery-screen workflow (option B locked).  
3. Bench sign-off on press hold behavior (M1).  
4. Contactor/VFD wiring diagram before energizing motors.  
5. Explicit **architecture approval** before firmware implementation phase.
6. Dough laser (IN1) wiring, input polarity and the leading-edge decision (D4, D5).

## Decision log

| Date | Decision |
|------|----------|
| 2026-12-11 | Approved: after press forward stops (dough-ready or timeout), run Press REV for `press_relief_duration_ms` (default 0 ms, max 2000 ms) before the hold, every forming cycle. 0 skips the pulse. Schema v5 migrates a v4 blob and keeps existing values, with the new field at 0. Relief does not run on the boot or Start Auto press return. The duration is not yet tuned on the machine. |
| 2026-12-11 | Press valve changed from 4V220-08 (detented 5/2) to 4V230C-08 (5/3 closed-centre). Speed controllers on each cylinder port (model to confirm). Hold relies on the centre position; creep and stroke speed to be measured (M1). |
| 2026-12-11 | Docs brought in line with the working tree. Open items D1–D8 recorded. No code changed. |
| 2026-12-05 | Approved (approach 1): dough laser on N4D8B08 IN1 ends Press Advance early; timer is the maximum; `0x00FD = 0x0000` at init so IN1 does not drive R1. Working tree, not committed. |
| 2026-12-01 | Approved: boot press return (`press_return_duration_ms`, default 2000 ms); press return at each Start Auto; mixer kept running during door opening and dough transfer, stopped at door closing. Working tree, not committed. **See D1.** |
| 2026-11-12 | Fix N4D8B08 FC06 data words to Command<<8\|Delay (`0x0100`/`0x0200`/`0x0800`); close H1 — Waveshare SP3485 auto DE/RE |
| 2026-11-09 | Replace the PCF8575 I2C relay backend with Eletechsup N4D8B08 over Modbus RTU (slave 1, 9600 8N1, TX GPIO16, RX GPIO15); remove relay polarity configuration |
| 2026-11-06 | External PCF8575 on I2C 8/9 (not onboard IO_EXTENSION for R1–R8) |
| 2026-11-06 | Keep 4V220-08 + ASP330F; timed pulse advance; validate hold on bench |
| 2026-11-06 | ~~Relay polarity configurable; default active-LOW~~ Superseded 2026-11-09 by the N4D8B08 backend. Polarity of the physical outputs is now open item D3. |
| 2026-11-06 | E-stop kills whole machine including ESP32 |
| 2026-11-06 | Dedicated Recovery screen before Manual/Auto |
| 2026-11-06 | Preserve Waveshare LCD/touch/LVGL; replace application UI layer |
| 2026-11-06 | Architecture **approved**; firmware implementation started |
| 2026-11-06 | PCF8575 address initially assumed 0x20; relay polarity **active-LOW** confirmed |
| 2026-11-06 | I2C scan found PCF8575 at **0x27** (with 0x24 IO_EXTENSION, 0x5D GT911); firmware default updated |
| 2026-11-06 | Mechanical completion pending operator update before press-hold / full machine commissioning |
| 2026-11-06 | Stripped unused demo: `main/ui`, `main/user`, and components twai/usart/sd/gui_paint/fonts/image |

## Related

- [IO_MAPPING.md](IO_MAPPING.md)
- [HARDWARE_ARCHITECTURE.md](HARDWARE_ARCHITECTURE.md)
- [SAFETY_AND_FAULT_HANDLING.md](SAFETY_AND_FAULT_HANDLING.md)
