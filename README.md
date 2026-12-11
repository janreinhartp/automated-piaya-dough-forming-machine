# Automated Piaya Dough Forming Machine — Firmware

Touchscreen controller for an automated piaya dough forming machine: mixes the dough, transfers it to the press chamber, then forms, cuts, conveys and flattens the pieces. Manual and Automatic modes, Recovery lock on power-up, and production history.

**Status (2026-12-11):** most firmware is committed (`6e3e423`). The dough-forming changes (boot press return, mixer during transfer, dough laser, `0x00FD` link fix, settings v4) are in the working tree and not yet committed. Nothing has been verified on the machine. See [docs/IMPLEMENTATION_STATUS.md](docs/IMPLEMENTATION_STATUS.md).

## Target

| Item | Value |
|------|-------|
| MCU board | Waveshare ESP32-S3-Touch-LCD-7B (per `docs/HARDWARE_ARCHITECTURE.md`). The 1024 × 600 panel config matches a 7-inch board; confirm the label on the bench (OPEN_DECISIONS D7) |
| Display | 7-inch RGB, 1024 × 600 (`components/rgb_lcd_port/rgb_lcd_port.h`), GT911 touch |
| Relay module | Eletechsup N4D8B08 (8 relays, 8 NPN inputs), Modbus RTU, slave 1, 9600 8N1 |
| RS485 | ESP32 TX GPIO16 / RX GPIO15 (board SP3485, automatic direction) |
| Framework | ESP-IDF (`sdkconfig` generated with 5.4.3). Confirm the version before the next build. |

Emergency stop is hardwired and removes power from the whole machine, including the ESP32. The firmware does not replace it.

## Build

```
idf.py set-target esp32s3
idf.py build
```

Flashing is **not** done from this repo without owner approval. The `build/` folder in the working tree is an old output. Do not commit it.

## Documentation

| Document | Contents |
|----------|----------|
| [docs/IMPLEMENTATION_STATUS.md](docs/IMPLEMENTATION_STATUS.md) | What is done, what is uncommitted, what is unverified |
| [docs/PROJECT_OVERVIEW.md](docs/PROJECT_OVERVIEW.md) | Objectives, scope, architecture summary |
| [docs/MACHINE_SEQUENCE.md](docs/MACHINE_SEQUENCE.md) | Boot, Stage A, Stage B, state machine, pause, stop, recovery |
| [docs/IO_MAPPING.md](docs/IO_MAPPING.md) | Relay R1–R8, N4D8B08 channels, IN1 dough laser, I2C and RS485 |
| [docs/HARDWARE_ARCHITECTURE.md](docs/HARDWARE_ARCHITECTURE.md) | Controller, relay module, valves, motors |
| [docs/SETTINGS_SPECIFICATION.md](docs/SETTINGS_SPECIFICATION.md) | Settings table, validation, NVS layout |
| [docs/SAFETY_AND_FAULT_HANDLING.md](docs/SAFETY_AND_FAULT_HANDLING.md) | Safety boundary, recovery, faults |
| [docs/FIRMWARE_ARCHITECTURE.md](docs/FIRMWARE_ARCHITECTURE.md) | Module layout, tasks, boot sequence |
| [docs/LVGL_UI_SPECIFICATION.md](docs/LVGL_UI_SPECIFICATION.md) | HMI screens |
| [docs/TEST_PLAN.md](docs/TEST_PLAN.md) | Bench and acceptance tests |
| [docs/OPEN_DECISIONS.md](docs/OPEN_DECISIONS.md) | Open items and decision log |

Design specs and plans: `docs/superpowers/specs/` and `docs/superpowers/plans/`.

## Repos

- **This repo** (`automated-piaya-dough-forming-machine`) is the firmware and the active project.
- `piaya-dough-forming-machine` is a duplicate design repo for the earlier PCF8575 design, to be archived. Its PRD, requirements and client drawing alignment documents need to move here before archiving (OPEN_DECISIONS D8). Archiving is pending owner approval.
