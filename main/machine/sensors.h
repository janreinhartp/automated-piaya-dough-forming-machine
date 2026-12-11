#ifndef MACHINE_SENSORS_H
#define MACHINE_SENSORS_H

#include "esp_err.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Raw IN1: true when board input is ON (LED lit). */
esp_err_t sensors_dough_raw_on(bool *on);

/**
 * Logical dough-ready after polarity.
 * active_high=1: ON (LED) means ready (beam break with typical NPN).
 * active_high=0: inverted.
 */
esp_err_t sensors_dough_ready(bool *ready, uint32_t active_high);

#ifdef __cplusplus
}
#endif

#endif /* MACHINE_SENSORS_H */
