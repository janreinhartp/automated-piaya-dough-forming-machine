#include "sensors.h"
#include "n4d8b08.h"

#include "esp_log.h"

#define DOUGH_LASER_IN  1

static const char *TAG = "sensors";

esp_err_t sensors_dough_raw_on(bool *on)
{
    if (on == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    return n4d8b08_read_input(DOUGH_LASER_IN, on);
}

esp_err_t sensors_dough_ready(bool *ready, uint32_t active_high)
{
    if (ready == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    bool raw_on = false;
    esp_err_t err = sensors_dough_raw_on(&raw_on);
    if (err != ESP_OK) {
        return err;
    }

    if (active_high) {
        *ready = raw_on;
    } else {
        *ready = !raw_on;
    }
    ESP_LOGD(TAG, "IN1 raw=%d ready=%d (active_high=%lu)", (int)raw_on, (int)(*ready),
             (unsigned long)active_high);
    return ESP_OK;
}
