# Settings Specification

Matches `main/machine/settings.c` and `settings.h` in the working tree (2026-12-11). Field names below are the C struct names.

## Storage

| Item | Value |
|------|-------|
| Backend | ESP-IDF **NVS** |
| Namespace | `piaya_cfg` |
| Keys | `magic` (u32), `version` (u16), `cfg` (blob = `machine_settings_t`) |
| Schema version | **5** in the working tree (HEAD is 2) |
| Load | At boot, before `machine_task` accepts Start. A v4 blob is migrated to v5 and saved. An unreadable blob loads defaults |
| Save | Explicit Save on the Settings screen, and the v4→v5 migration |
| Defaults | `settings_get_defaults()`; invalid magic, unreadable blob, or a version other than 4 or 5 → defaults |

History uses a separate namespace `piaya_hist` (see below).

> **Correction (2026-12-11):** earlier revisions listed per-key NVS entries (`mix_ms`, `xfer_ms`, …). The firmware stores the whole struct as one blob under `cfg`. The short names are not keys in the code.

## Parameters

| Struct field | Type | Default | Min | Max | Unit | Description |
|---|---|---|---|---|---|---|
| `mixing_duration_ms` | u32 | 60000 | 1000 | 10800000 | ms | Mixer run time |
| `door_open_duration_ms` | u32 | 3000 | 200 | 180000 | ms | Door extend time |
| `door_close_duration_ms` | u32 | 3000 | 200 | 180000 | ms | Door close / retract wait |
| `dough_transfer_duration_ms` | u32 | 2000 | 0 | 180000 | ms | Dough transfer dwell (door open, mixer running) |
| `press_advancement_duration_ms` | u32 | 500 | 50 | 30000 | ms | Press FWD maximum; ends early on IN1 dough-ready |
| `press_relief_duration_ms` | u32 | 0 | 0 | 2000 | ms | Press REV pulse after forward stops, before the hold. 0 skips the pulse. Not tuned on the machine yet |
| `press_hold_duration_ms` | u32 | 500 | 0 | 90000 | ms | Commanded hold after relief (or after the advance when relief is 0) |
| `press_return_duration_ms` | u32 | 2000 | 50 | 30000 | ms | Press REV home pulse (boot and Start Auto) |
| `cutter_extend_duration_ms` | u32 | 800 | 50 | 90000 | ms | Cutter extend |
| `cutter_return_duration_ms` | u32 | 800 | 50 | 90000 | ms | Cutter return wait |
| `conveyor_duration_ms` | u32 | 2000 | 100 | 360000 | ms | Conveyor run |
| `flattener_extend_duration_ms` | u32 | 1000 | 50 | 90000 | ms | Flattener extend |
| `flattener_return_duration_ms` | u32 | 1000 | 50 | 90000 | ms | Flattener return wait |
| `target_quantity` | u32 | 50 | 1 | 300000 | count | Production target |
| `dough_sensor_active_high` | u32 | 1 | 0 | 1 | flag | 1: IN1 ON = dough ready. 0: inverted |
| `modbus_slave_id` | u8 | 1 | 1 | 47 | ID | N4D8B08 Modbus slave ID |
| `modbus_baud` | u32 | 9600 | — | — | baud | One of 2400, 4800, 9600, 19200 (8N1) |

Defaults are **starting estimates** for commissioning. Tune on the real machine.

## Validation rules (as coded in `settings_validate()`)

- Every field must be within its min and max. `modbus_baud` must be one of the four listed values.
- `dough_sensor_active_high` must be 0 or 1.
- `press_hold_duration_ms` may be 0. `press_relief_duration_ms` may be 0 and must be at most 2000. `dough_transfer_duration_ms` may be 0.
- Start Auto is refused if validation fails (`FAULT_SETTINGS_INVALID`).
- The Modbus settings are validated before the relay backend is initialised.

**Checked in code:** Save validates first and shows "Invalid values - not saved". Settings cannot be edited while Auto runs (`scr_settings.c`). Restore defaults changes RAM only until Save.

**Not implemented:** an HMI warning when the NVS blob is invalid. `settings_load()` falls back to defaults silently (OPEN_DECISIONS D10).

## NVS layout

```
namespace: piaya_cfg
  magic    u32 = 0x50494159   /* 'PIAY' */
  version  u16 = 5
  cfg      blob = machine_settings_t
```

Bump `version` when the struct layout changes. Version 5 migrates a version 4 blob (below). Any other old version still loads defaults and is not written back. Version history: 2 at HEAD; 3 added press return; 4 added the dough sensor field; 5 adds `press_relief_duration_ms` and migrates v4.

### Migration from version 4

On load, a blob with `version == 4` and a length equal to the v4 struct is copied field by field into the v5 struct. `press_relief_duration_ms` is set to 0. The other fields keep the stored values. If that result passes `settings_validate()`, it is kept and saved as version 5.

The v4 layout is the struct without `press_relief_duration_ms`, in this order: the fourteen `uint32_t` fields from `mixing_duration_ms` through `dough_sensor_active_high`, then `uint8_t modbus_slave_id`, then `uint32_t modbus_baud`. On the ESP32 ABI that is 64 bytes (`modbus_baud` at offset 60). `settings.c` static-asserts that size.

Fall back to defaults, without writing them, when:

- magic or version cannot be read, or magic is wrong
- the version is not 4 or 5
- the blob length does not match that version
- the blob cannot be read
- the values fail `settings_validate()` (including a v4 blob that was already invalid)

A failed migration save keeps the migrated values in RAM for this boot and logs the error. The next boot tries the migration again. An unreadable blob, an invalid blob, or a version other than 4 or 5 loads defaults and is not written back.

## Runtime structure

```c
typedef struct {
    uint32_t mixing_duration_ms;
    uint32_t door_open_duration_ms;
    uint32_t door_close_duration_ms;
    uint32_t dough_transfer_duration_ms;
    uint32_t press_advancement_duration_ms;
    uint32_t press_relief_duration_ms;
    uint32_t press_hold_duration_ms;
    uint32_t press_return_duration_ms;
    uint32_t cutter_extend_duration_ms;
    uint32_t cutter_return_duration_ms;
    uint32_t conveyor_duration_ms;
    uint32_t flattener_extend_duration_ms;
    uint32_t flattener_return_duration_ms;
    uint32_t target_quantity;
    uint32_t dough_sensor_active_high;
    uint8_t  modbus_slave_id;
    uint32_t modbus_baud;
} machine_settings_t;
```

`machine_task` takes a copy of the settings at Start Auto, so a run uses one consistent set of values. Edits are allowed only when IDLE.

## UI behavior (requirements)

- Edit only when the machine is IDLE.
- Save writes NVS and shows success or failure.
- Restore defaults changes RAM only until Save. Confirm before writing.
- No relay polarity control. The I/O self-test covers R1–R8.

## Production history

Namespace `piaya_hist`:

| Key | Type | Description |
|-----|------|-------------|
| `last_qty` | u32 | Last completed run quantity |
| `total_cycles` | u32 | Lifetime forming cycles |
| `last_duration_ms` | u32 | Last run duration |
| `last_unix` | u32 | Timestamp if clock available; else 0 |

Keys checked against `main/machine/history.c` on 2026-12-11.

## Related

- [MACHINE_SEQUENCE.md](MACHINE_SEQUENCE.md)
- [LVGL_UI_SPECIFICATION.md](LVGL_UI_SPECIFICATION.md)
- [OPEN_DECISIONS.md](OPEN_DECISIONS.md)
