# Hardware Architecture

## Controller — Waveshare ESP32-S3-Touch-LCD-7B

| Property | Value (from demo) |
|----------|-------------------|
| MCU | ESP32-S3 |
| ESP-IDF | ≥ 5.1.0 |
| Flash | 16 MB, QIO, 120 MHz |
| PSRAM | Octal, 120 MHz (framebuffers in PSRAM) |
| CPU | 240 MHz |
| Display | ST7262 RGB parallel, **1024 × 600**, 16 bpp |
| Touch | GT911, I2C addr `0x5D` (backup `0x14`) |
| I2C bus | GPIO **8** (SDA), GPIO **9** (SCL), 400 kHz, `I2C_NUM_0` |
| LVGL | Vendored **8.4.0** via `components/lvgl_port` |

### Onboard IO_EXTENSION

| Item | Value |
|------|-------|
| Address | `0x24` |
| API | `components/io_extension` |
| EXIO1 | Touch reset |
| EXIO2 | Backlight / DISP_EN |
| EXIO3 | LCD reset (defined; usage limited) |
| EXIO4 | SD CS |
| EXIO5 | USB vs CAN mux |
| EXIO0 / EXIO6 / EXIO7 | Appears unused (~3 free lines only) |

Do **not** repurpose EXIO1/2/4/5 for machine relays. R1–R8 are controlled by the external N4D8B08 over RS485.

### ESP GPIO reality

RGB data/control, SDMMC, RS485, TWAI, I2C, and touch INT consume essentially all convenient ESP GPIOs in this demo. **Eight relay channels must not be assigned to invented “free” ESP pins.** Relay control uses the board RS485 interface on TX GPIO16 and RX GPIO15.

## External Eletechsup N4D8B08

| Item | Decision |
|------|----------|
| Purpose | Eight relay outputs for contactor and valve control |
| Transport | Waveshare ESP32 UART RS485: TX GPIO16, RX GPIO15 |
| Protocol | Modbus RTU, 9600 8N1 |
| Slave | ID 1 (default; setting `modbus_slave_id`); only RS485 peripheral in v1 |
| Commands | FC06 channel open/close and close-all; FC03 IN1–IN8 status |
| Inputs | IN1–IN8 opto NPN; IN1 = dough laser |
| Direction control | Waveshare SP3485 automatic DE/RE (no GPIO) |

## Relay channels

| Channel | Logical load |
|---------|----------------|
| R1 | Cutter extend solenoid |
| R2 | Flattener extend solenoid |
| R3 | Press forward solenoid |
| R4 | Press reverse solenoid |
| R5 | Mixer door extend solenoid |
| R6 | Conveyor motor command |
| R7 | Mixer motor command (to contactor/VFD run input) |
| R8 | Spare |

### Electrical rules

- Relay PCB contacts are for **control signals**, not raw motor current.
- Mixer/conveyor: use contactors or VFD digital inputs sized for the motor.
- Solenoids: ensure relay/driver ratings match coil voltage/current and expected cycle rate.
- Firmware issues the N4D8B08 close-all command during initialization before machine control starts.
- Coil polarity of each channel (which contact state energises the load) is **unverified**. Meter it before wiring any load (OPEN_DECISIONS D3).
- Confirm whether the installed N4D8B08 is supplied at 12 V or 24 V as part of electrical integration.

## Pneumatic valves

| Function | Valve | Notes |
|----------|-------|-------|
| Mixer door | 4V210-08 (single solenoid) | Spring return; de-energize → retract |
| Press chamber | **4V230C-08** (5-way, 3-position, closed-centre, double solenoid). Replaces the 4V220-08 (detented 5/2) | Mutual exclusion R3/R4; both solenoids off = centre, ports blocked |
| String cutter | 4V210-08 | Spring return |
| Flattener | 4V210-08 | Spring return |

### Press cylinder accessories

- **Speed controllers on both cylinder ports** (owner, 2026-12-11): one fitted at the end of each cylinder input. The model is **to be confirmed** (the design docs name ASP330F; that is unverified). No datasheet is in the repo, so their check-valve or lock behaviour is not verified.
- Incremental advance: timed **Forward** pulse (R3), then both solenoids OFF; do not reverse each cycle.
- **Closed-centre valve (4V230C-08):** owner confirms (2026-12-11) the valve locks in centre when no solenoid is energised. The press ports are then blocked, so the cylinder holds mid-stroke. Creep is mainly leakage. **Bench validation still required** under real load (OPEN_DECISIONS M1).
- With speed controllers fitted, stroke speed is set by them. Whether they also lock the cylinder during the hold is unverified, so the hold still depends on the closed-centre valve, seal leakage and air compressibility. Retune the timed pulses (press advance, press relief) on the machine.
- Confirm on the nameplate: coil voltage and port size. No datasheet for the 4V230C-08 is in the knowledge base yet.

## Motors

| Motor | Control path |
|-------|----------------|
| Mixer | R7 → contactor/VFD |
| Conveyor | R6 → contactor/VFD |

Never switch motor mains through undersized module contacts.

## Electrical interfaces (summary)

```
ESP32-S3
  ├── I2C GPIO8/9
  │   ├── GT911 @ 0x5D
  │   └── IO_EXTENSION @ 0x24 → board backlight / TP_RST / SD / mux
  └── RS485 TX GPIO16 / RX GPIO15
      └── N4D8B08 slave 1 → relay channels 1..8 → contactors / valves
                         → inputs IN1 (dough laser) — FC03 read
```

Hardwired E-stop removes power from machine loads **and** the HMI/ESP32 supply path used in this design.

## Related

- [IO_MAPPING.md](IO_MAPPING.md)
- [SAFETY_AND_FAULT_HANDLING.md](SAFETY_AND_FAULT_HANDLING.md)
- [OPEN_DECISIONS.md](OPEN_DECISIONS.md)
