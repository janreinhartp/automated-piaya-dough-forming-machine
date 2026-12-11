# Boot press return + mixer during transfer

**Date:** 2026-12-01  
**Status:** Approved

## Changes

1. **Boot press return** — After successful N4D8B08 `relays_init`, energize Press REV for `press_return_duration_ms` (new NVS setting), then force all outputs safe. Skip if relay init failed.
2. **Batch start press return** — `Start Auto` enters `MACHINE_PRESS_RETURNING` (Press REV for `press_return_duration_ms`) before Mixing.
3. **Mixer during transfer** — Keep mixer ON during `DOOR_OPENING` and `DOUGH_TRANSFER`. Turn mixer OFF when `DOOR_CLOSING` starts.

## New setting

| Field | Default | Min | Max |
|-------|---------|-----|-----|
| `press_return_duration_ms` | 2000 | 50 | 10000 |

Settings schema version bumped to 3 (struct size change). Invalid/old blobs load defaults.

## Non-goals

- Automating press return at end of batch
- Mixing during door close or forming loop
