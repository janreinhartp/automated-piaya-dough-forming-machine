#include "settings.h"

#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <stddef.h>
#include <string.h>

static const char *TAG = "settings";
static const char *NVS_NS = "piaya_cfg";
static const uint32_t MAGIC = 0x50494159; /* PIAY */
static const uint16_t VERSION = 5;
static const uint16_t VERSION_V4 = 4;

/* Frozen schema v4 layout: machine_settings_t before press_relief_duration_ms.
 * Field order and padding must stay as written by version 4. */
typedef struct {
    uint32_t mixing_duration_ms;
    uint32_t door_open_duration_ms;
    uint32_t door_close_duration_ms;
    uint32_t dough_transfer_duration_ms;
    uint32_t press_advancement_duration_ms;
    uint32_t press_hold_duration_ms;
    uint32_t press_return_duration_ms;
    uint32_t cutter_extend_duration_ms;
    uint32_t cutter_return_duration_ms;
    uint32_t conveyor_duration_ms;
    uint32_t flattener_extend_duration_ms;
    uint32_t flattener_return_duration_ms;
    uint32_t target_quantity;
    uint32_t dough_sensor_active_high;
    uint8_t modbus_slave_id;
    uint32_t modbus_baud;
} settings_blob_v4_t;

_Static_assert(sizeof(settings_blob_v4_t) == 64, "v4 settings blob size");
_Static_assert(offsetof(settings_blob_v4_t, modbus_baud) == 60, "v4 settings blob alignment");

static machine_settings_t s_cfg;
static SemaphoreHandle_t s_mutex;
static bool s_loaded = false;

void settings_get_defaults(machine_settings_t *out)
{
    out->mixing_duration_ms = 60000;
    out->door_open_duration_ms = 3000;
    out->door_close_duration_ms = 3000;
    out->dough_transfer_duration_ms = 2000;
    out->press_advancement_duration_ms = 500;
    out->press_relief_duration_ms = 0;
    out->press_hold_duration_ms = 500;
    out->press_return_duration_ms = 2000;
    out->cutter_extend_duration_ms = 800;
    out->cutter_return_duration_ms = 800;
    out->conveyor_duration_ms = 2000;
    out->flattener_extend_duration_ms = 1000;
    out->flattener_return_duration_ms = 1000;
    out->target_quantity = 50;
    out->dough_sensor_active_high = 1;
    out->modbus_slave_id = 1;
    out->modbus_baud = 9600;
}

bool settings_validate(const machine_settings_t *in)
{
    if (in == NULL) {
        return false;
    }
    if (in->mixing_duration_ms < 1000 || in->mixing_duration_ms > SETTINGS_MIX_MAX_MS) return false;
    if (in->door_open_duration_ms < 200 || in->door_open_duration_ms > SETTINGS_DOOR_OPEN_MAX_MS) return false;
    if (in->door_close_duration_ms < 200 || in->door_close_duration_ms > SETTINGS_DOOR_CLOSE_MAX_MS) return false;
    if (in->dough_transfer_duration_ms > SETTINGS_TRANSFER_MAX_MS) return false;
    if (in->press_advancement_duration_ms < 50 ||
        in->press_advancement_duration_ms > SETTINGS_PRESS_ADV_MAX_MS) return false;
    if (in->press_relief_duration_ms > SETTINGS_PRESS_RELIEF_MAX_MS) return false;
    if (in->press_hold_duration_ms > SETTINGS_PRESS_HOLD_MAX_MS) return false;
    if (in->press_return_duration_ms < 50 ||
        in->press_return_duration_ms > SETTINGS_PRESS_RETURN_MAX_MS) return false;
    if (in->cutter_extend_duration_ms < 50 ||
        in->cutter_extend_duration_ms > SETTINGS_CUTTER_EXT_MAX_MS) return false;
    if (in->cutter_return_duration_ms < 50 ||
        in->cutter_return_duration_ms > SETTINGS_CUTTER_RET_MAX_MS) return false;
    if (in->conveyor_duration_ms < 100 || in->conveyor_duration_ms > SETTINGS_CONVEYOR_MAX_MS) return false;
    if (in->flattener_extend_duration_ms < 50 ||
        in->flattener_extend_duration_ms > SETTINGS_FLAT_EXT_MAX_MS) return false;
    if (in->flattener_return_duration_ms < 50 ||
        in->flattener_return_duration_ms > SETTINGS_FLAT_RET_MAX_MS) return false;
    if (in->target_quantity < 1 || in->target_quantity > SETTINGS_TARGET_QTY_MAX) return false;
    if (in->dough_sensor_active_high > 1) return false;
    if (in->modbus_slave_id < 1 || in->modbus_slave_id > 47) return false;
    if (in->modbus_baud != 2400 && in->modbus_baud != 4800 &&
        in->modbus_baud != 9600 && in->modbus_baud != 19200) return false;
    return true;
}

static void ensure_mutex(void)
{
    if (s_mutex == NULL) {
        s_mutex = xSemaphoreCreateMutex();
    }
}

static void settings_migrate_v4(const settings_blob_v4_t *src, machine_settings_t *dst)
{
    dst->mixing_duration_ms = src->mixing_duration_ms;
    dst->door_open_duration_ms = src->door_open_duration_ms;
    dst->door_close_duration_ms = src->door_close_duration_ms;
    dst->dough_transfer_duration_ms = src->dough_transfer_duration_ms;
    dst->press_advancement_duration_ms = src->press_advancement_duration_ms;
    dst->press_relief_duration_ms = 0;
    dst->press_hold_duration_ms = src->press_hold_duration_ms;
    dst->press_return_duration_ms = src->press_return_duration_ms;
    dst->cutter_extend_duration_ms = src->cutter_extend_duration_ms;
    dst->cutter_return_duration_ms = src->cutter_return_duration_ms;
    dst->conveyor_duration_ms = src->conveyor_duration_ms;
    dst->flattener_extend_duration_ms = src->flattener_extend_duration_ms;
    dst->flattener_return_duration_ms = src->flattener_return_duration_ms;
    dst->target_quantity = src->target_quantity;
    dst->dough_sensor_active_high = src->dough_sensor_active_high;
    dst->modbus_slave_id = src->modbus_slave_id;
    dst->modbus_baud = src->modbus_baud;
}

esp_err_t settings_load(machine_settings_t *out)
{
    ensure_mutex();
    settings_get_defaults(&s_cfg);

    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READONLY, &h);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "NVS open failed, using defaults");
        if (out) {
            *out = s_cfg;
        }
        s_loaded = true;
        return ESP_OK;
    }

    uint32_t magic = 0;
    uint16_t ver = 0;
    bool save_migration = false;

    if (nvs_get_u32(h, "magic", &magic) != ESP_OK || magic != MAGIC ||
        nvs_get_u16(h, "version", &ver) != ESP_OK) {
        ESP_LOGW(TAG, "invalid NVS settings, using defaults");
    } else if (ver == VERSION) {
        size_t len = sizeof(s_cfg);
        machine_settings_t tmp;
        if (nvs_get_blob(h, "cfg", &tmp, &len) != ESP_OK || len != sizeof(tmp) ||
            !settings_validate(&tmp)) {
            ESP_LOGW(TAG, "invalid NVS settings, using defaults");
        } else {
            s_cfg = tmp;
        }
    } else if (ver == VERSION_V4) {
        size_t len = sizeof(settings_blob_v4_t);
        settings_blob_v4_t old;
        memset(&old, 0, sizeof(old));
        if (nvs_get_blob(h, "cfg", &old, &len) != ESP_OK || len != sizeof(old)) {
            ESP_LOGW(TAG, "unreadable v4 settings blob, using defaults");
        } else {
            machine_settings_t migrated;
            settings_migrate_v4(&old, &migrated);
            if (!settings_validate(&migrated)) {
                ESP_LOGW(TAG, "v4 settings failed validation, using defaults");
            } else {
                s_cfg = migrated;
                save_migration = true;
            }
        }
    } else {
        ESP_LOGW(TAG, "settings version %u is not migrated, using defaults", (unsigned)ver);
    }

    nvs_close(h);

    if (save_migration) {
        err = settings_save(&s_cfg);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "v4 to v5 save failed (%s); migrated values kept in RAM",
                     esp_err_to_name(err));
        } else {
            ESP_LOGI(TAG, "migrated settings v4 to v5; press_relief_duration_ms = 0");
        }
    }

    s_loaded = true;
    if (out) {
        *out = s_cfg;
    }
    return ESP_OK;
}

esp_err_t settings_save(const machine_settings_t *in)
{
    if (!settings_validate(in)) {
        return ESP_ERR_INVALID_ARG;
    }

    ensure_mutex();
    xSemaphoreTake(s_mutex, portMAX_DELAY);

    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) {
        xSemaphoreGive(s_mutex);
        return err;
    }

    err = nvs_set_u32(h, "magic", MAGIC);
    if (err == ESP_OK) {
        err = nvs_set_u16(h, "version", VERSION);
    }
    if (err == ESP_OK) {
        err = nvs_set_blob(h, "cfg", in, sizeof(*in));
    }
    if (err == ESP_OK) {
        err = nvs_commit(h);
    }
    nvs_close(h);

    if (err == ESP_OK) {
        s_cfg = *in;
        s_loaded = true;
    }

    xSemaphoreGive(s_mutex);
    return err;
}

void settings_get(machine_settings_t *out)
{
    ensure_mutex();
    if (!s_loaded) {
        settings_load(NULL);
    }
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    *out = s_cfg;
    xSemaphoreGive(s_mutex);
}

esp_err_t settings_set(const machine_settings_t *in)
{
    if (!settings_validate(in)) {
        return ESP_ERR_INVALID_ARG;
    }
    ensure_mutex();
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_cfg = *in;
    s_loaded = true;
    xSemaphoreGive(s_mutex);
    return ESP_OK;
}
