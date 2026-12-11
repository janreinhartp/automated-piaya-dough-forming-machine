# Dough laser ends Press Advance

**Date:** 2026-12-05  
**Status:** Approved (approach 1)

## Hardware

- Sensor: laser → N4D8B08 **IN1** (NPN opto input; wire per board manual to IN1 + GND).
- Read via Modbus **FC03** register `0x0081` (`0` = off, `1` = on).
- On init, set input/output relationship register `0x00FD` = `0x0000` (**unrelated**) so IN1 does not drive R1.

## Behavior

During `MACHINE_PRESS_ADVANCING`:

1. Poll IN1 each machine tick.
2. If dough-ready (after polarity) → coast press, enter `PRESS_HOLDING`.
3. Else if `press_advancement_duration_ms` deadline → same transition (safety max).

Default polarity: **ON = dough ready**. Setting `dough_sensor_active_high` (1/0) can invert.

## Software

- `n4d8b08_read_input(1..8, bool *on)`
- `sensors_dough_ready(bool *ready)`
- Status exposes last dough-ready for HMI commissioning
