#ifndef MACHINE_SETTINGS_H
#define MACHINE_SETTINGS_H

#include "esp_err.h"
#include "machine_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Max limits (ms unless noted). 3x prior commissioning caps. */
#define SETTINGS_MIX_MAX_MS              10800000u
#define SETTINGS_DOOR_OPEN_MAX_MS        180000u
#define SETTINGS_DOOR_CLOSE_MAX_MS       180000u
#define SETTINGS_TRANSFER_MAX_MS         180000u
#define SETTINGS_PRESS_ADV_MAX_MS        30000u
#define SETTINGS_PRESS_RELIEF_MAX_MS     2000u
#define SETTINGS_PRESS_HOLD_MAX_MS       90000u
#define SETTINGS_PRESS_RETURN_MAX_MS     30000u
#define SETTINGS_CUTTER_EXT_MAX_MS       90000u
#define SETTINGS_CUTTER_RET_MAX_MS       90000u
#define SETTINGS_CONVEYOR_MAX_MS         360000u
#define SETTINGS_FLAT_EXT_MAX_MS         90000u
#define SETTINGS_FLAT_RET_MAX_MS         90000u
#define SETTINGS_TARGET_QTY_MAX          300000u

void settings_get_defaults(machine_settings_t *out);
esp_err_t settings_load(machine_settings_t *out);
esp_err_t settings_save(const machine_settings_t *in);
bool settings_validate(const machine_settings_t *in);
void settings_get(machine_settings_t *out);
esp_err_t settings_set(const machine_settings_t *in);

#ifdef __cplusplus
}
#endif

#endif /* MACHINE_SETTINGS_H */
