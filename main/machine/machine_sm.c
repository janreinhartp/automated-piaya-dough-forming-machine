#include "machine_sm.h"
#include "actuators.h"
#include "history.h"
#include "sensors.h"
#include "settings.h"

#include "esp_err.h"
#include "esp_log.h"

#include <string.h>

static const char *TAG = "machine_sm";

static void arm_deadline(machine_sm_t *sm, uint32_t now_ms, uint32_t dur_ms)
{
    sm->step_deadline_ms = now_ms + dur_ms;
}

static bool deadline_reached(const machine_sm_t *sm, uint32_t now_ms)
{
    return (int32_t)(now_ms - sm->step_deadline_ms) >= 0;
}

void machine_sm_reset(machine_sm_t *sm)
{
    memset(sm, 0, sizeof(*sm));
    sm->state = MACHINE_IDLE;
}

const char *machine_sm_step_name(machine_state_t state)
{
    switch (state) {
    case MACHINE_IDLE: return "Idle";
    case MACHINE_PRESS_RETURNING: return "Press Returning";
    case MACHINE_MIXING: return "Mixing";
    case MACHINE_MIXING_COMPLETE: return "Mix Complete";
    case MACHINE_DOOR_OPENING: return "Door Opening";
    case MACHINE_DOUGH_TRANSFER: return "Dough Transfer";
    case MACHINE_DOOR_CLOSING: return "Door Closing";
    case MACHINE_PRESS_ADVANCING: return "Press Advancing";
    case MACHINE_PRESS_RELIEF: return "Press Relief";
    case MACHINE_PRESS_HOLDING: return "Press Holding";
    case MACHINE_CUTTER_EXTENDING: return "Cutter Extending";
    case MACHINE_CUTTER_RETRACTING: return "Cutter Retracting";
    case MACHINE_CONVEYOR_RUNNING: return "Conveyor";
    case MACHINE_FLATTENER_EXTENDING: return "Flattener Extending";
    case MACHINE_FLATTENER_RETRACTING: return "Flattener Retracting";
    case MACHINE_COUNTER_UPDATE: return "Counting";
    case MACHINE_PAUSED: return "Paused";
    case MACHINE_STOPPING: return "Stopping";
    case MACHINE_COMPLETED: return "Completed";
    case MACHINE_FAULT: return "Fault";
    default: return "Unknown";
    }
}

/* Run one actuator call; remember the first failure but keep driving the rest. */
#define ACC(call)                    \
    do {                             \
        esp_err_t acc_e_ = (call);   \
        if (rc == ESP_OK) {          \
            rc = acc_e_;             \
        }                            \
    } while (0)

esp_err_t machine_sm_apply_outputs(const machine_sm_t *sm)
{
    esp_err_t rc = ESP_OK;
    switch (sm->state) {
    case MACHINE_PRESS_RETURNING:
        ACC(actuators_mixer(false));
        ACC(actuators_door_extend(false));
        ACC(actuators_press_reverse(true));
        ACC(actuators_cutter_extend(false));
        ACC(actuators_conveyor(false));
        ACC(actuators_flattener_extend(false));
        break;
    case MACHINE_MIXING:
        ACC(actuators_mixer(true));
        ACC(actuators_door_extend(false));
        ACC(actuators_press_coast());
        ACC(actuators_cutter_extend(false));
        ACC(actuators_conveyor(false));
        ACC(actuators_flattener_extend(false));
        break;
    case MACHINE_DOOR_OPENING:
    case MACHINE_DOUGH_TRANSFER:
        /* Keep mixer running so dough continues to feed while the door is open. */
        ACC(actuators_mixer(true));
        ACC(actuators_door_extend(true));
        ACC(actuators_press_coast());
        ACC(actuators_cutter_extend(false));
        ACC(actuators_conveyor(false));
        ACC(actuators_flattener_extend(false));
        break;
    case MACHINE_DOOR_CLOSING:
    case MACHINE_MIXING_COMPLETE:
        ACC(actuators_mixer(false));
        ACC(actuators_door_extend(false));
        ACC(actuators_press_coast());
        ACC(actuators_cutter_extend(false));
        ACC(actuators_conveyor(false));
        ACC(actuators_flattener_extend(false));
        break;
    case MACHINE_PRESS_ADVANCING:
        ACC(actuators_mixer(false));
        ACC(actuators_door_extend(false));
        ACC(actuators_press_forward(true));
        ACC(actuators_cutter_extend(false));
        ACC(actuators_conveyor(false));
        ACC(actuators_flattener_extend(false));
        break;
    case MACHINE_PRESS_RELIEF:
        ACC(actuators_mixer(false));
        ACC(actuators_door_extend(false));
        ACC(actuators_press_reverse(true));
        ACC(actuators_cutter_extend(false));
        ACC(actuators_conveyor(false));
        ACC(actuators_flattener_extend(false));
        break;
    case MACHINE_PRESS_HOLDING:
        ACC(actuators_mixer(false));
        ACC(actuators_door_extend(false));
        ACC(actuators_press_coast());
        ACC(actuators_cutter_extend(false));
        ACC(actuators_conveyor(false));
        ACC(actuators_flattener_extend(false));
        break;
    case MACHINE_CUTTER_EXTENDING:
        ACC(actuators_cutter_extend(true));
        ACC(actuators_press_coast());
        ACC(actuators_conveyor(false));
        ACC(actuators_flattener_extend(false));
        break;
    case MACHINE_CUTTER_RETRACTING:
        ACC(actuators_cutter_extend(false));
        ACC(actuators_press_coast());
        ACC(actuators_conveyor(false));
        ACC(actuators_flattener_extend(false));
        break;
    case MACHINE_CONVEYOR_RUNNING:
        ACC(actuators_conveyor(true));
        ACC(actuators_cutter_extend(false));
        ACC(actuators_flattener_extend(false));
        ACC(actuators_press_coast());
        break;
    case MACHINE_FLATTENER_EXTENDING:
        ACC(actuators_conveyor(false));
        ACC(actuators_flattener_extend(true));
        ACC(actuators_press_coast());
        break;
    case MACHINE_FLATTENER_RETRACTING:
    case MACHINE_COUNTER_UPDATE:
        ACC(actuators_flattener_extend(false));
        ACC(actuators_conveyor(false));
        ACC(actuators_press_coast());
        break;
    case MACHINE_PAUSED:
        ACC(actuators_mixer(false));
        ACC(actuators_conveyor(false));
        ACC(actuators_door_extend(false));
        ACC(actuators_cutter_extend(false));
        ACC(actuators_flattener_extend(false));
        ACC(actuators_press_coast());
        break;
    case MACHINE_IDLE:
    case MACHINE_STOPPING:
    case MACHINE_COMPLETED:
    case MACHINE_FAULT:
    default:
        ACC(actuators_all_safe());
        break;
    }
    return rc;
}

bool machine_sm_handle_io_error(machine_sm_t *sm, esp_err_t err)
{
    if (err == ESP_OK) {
        return false;
    }
    if (sm->state == MACHINE_FAULT) {
        /* Already faulted: do not re-enter (no apply_outputs recursion). */
        ESP_LOGE(TAG, "I/O error while already in FAULT: %s", esp_err_to_name(err));
        return false;
    }
    ESP_LOGE(TAG, "Modbus/relay I/O failure (%s) -> FAULT_IO_COMM", esp_err_to_name(err));
    machine_sm_enter_fault(sm, FAULT_IO_COMM);
    return true;
}

/* Apply outputs for the current state; raise FAULT_IO_COMM on failure. */
static bool apply_or_fault(machine_sm_t *sm)
{
    return !machine_sm_handle_io_error(sm, machine_sm_apply_outputs(sm));
}

bool machine_sm_start_auto(machine_sm_t *sm, const machine_settings_t *cfg, uint32_t now_ms)
{
    if (cfg == NULL || !settings_validate(cfg)) {
        return false;
    }
    sm->run_cfg = *cfg;
    sm->current_qty = 0;
    sm->auto_active = true;
    sm->fault = FAULT_NONE;
    sm->run_start_ms = now_ms;
    /* Home press before mix so each batch starts from a known press position. */
    sm->state = MACHINE_PRESS_RETURNING;
    arm_deadline(sm, now_ms, sm->run_cfg.press_return_duration_ms);
    /* On I/O failure this enters FAULT_IO_COMM; start request itself was valid. */
    (void)apply_or_fault(sm);
    return true;
}

void machine_sm_pause(machine_sm_t *sm, uint32_t now_ms)
{
    if (!sm->auto_active || sm->state == MACHINE_PAUSED ||
        sm->state == MACHINE_IDLE || sm->state == MACHINE_COMPLETED ||
        sm->state == MACHINE_FAULT) {
        return;
    }
    sm->pause_remaining_ms = (sm->step_deadline_ms > now_ms) ? (sm->step_deadline_ms - now_ms) : 0;
    sm->state_before_pause = sm->state;
    sm->state = MACHINE_PAUSED;
    (void)apply_or_fault(sm);
}

void machine_sm_resume(machine_sm_t *sm, uint32_t now_ms)
{
    if (sm->state != MACHINE_PAUSED) {
        return;
    }
    sm->state = sm->state_before_pause;
    arm_deadline(sm, now_ms, sm->pause_remaining_ms);
    (void)apply_or_fault(sm);
}

void machine_sm_stop(machine_sm_t *sm)
{
    sm->auto_active = false;
    sm->state = MACHINE_IDLE;
    (void)apply_or_fault(sm);
}

void machine_sm_enter_fault(machine_sm_t *sm, machine_fault_t fault)
{
    sm->fault = fault;
    sm->auto_active = false;
    sm->state = MACHINE_FAULT;
    /* Already faulting: log only; never recurse into enter_fault. */
    esp_err_t err = machine_sm_apply_outputs(sm);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "safe-state apply failed in FAULT (%s): %s",
                 machine_sm_step_name(sm->state), esp_err_to_name(err));
    }
}

static void enter(machine_sm_t *sm, machine_state_t next, uint32_t now_ms, uint32_t dur)
{
    sm->state = next;
    arm_deadline(sm, now_ms, dur);
    (void)apply_or_fault(sm);
}

/* Relief is skipped when the setting is 0, so that path matches the previous sequence. */
static void enter_after_press_advance(machine_sm_t *sm, uint32_t now_ms)
{
    if (sm->run_cfg.press_relief_duration_ms > 0u) {
        enter(sm, MACHINE_PRESS_RELIEF, now_ms, sm->run_cfg.press_relief_duration_ms);
    } else {
        enter(sm, MACHINE_PRESS_HOLDING, now_ms, sm->run_cfg.press_hold_duration_ms);
    }
}

bool machine_sm_tick(machine_sm_t *sm, uint32_t now_ms)
{
    if (!sm->auto_active || sm->state == MACHINE_PAUSED || sm->state == MACHINE_FAULT ||
        sm->state == MACHINE_IDLE || sm->state == MACHINE_COMPLETED) {
        return false;
    }

    if (sm->state == MACHINE_COUNTER_UPDATE) {
        sm->current_qty++;
        if (sm->current_qty >= sm->run_cfg.target_quantity) {
            uint32_t dur = now_ms - sm->run_start_ms;
            history_record_run(sm->current_qty, dur, 0);
            sm->auto_active = false;
            sm->state = MACHINE_COMPLETED;
            (void)apply_or_fault(sm);
            return true;
        }
        enter(sm, MACHINE_PRESS_ADVANCING, now_ms, sm->run_cfg.press_advancement_duration_ms);
        return true;
    }

    /* Laser ends press advance early; timer remains a safety maximum.
     * Sensor Modbus errors do not FAULT the batch — fall through to timeout. */
    if (sm->state == MACHINE_PRESS_ADVANCING) {
        bool ready = false;
        esp_err_t sens_err = sensors_dough_ready(&ready, sm->run_cfg.dough_sensor_active_high);
        if (sens_err != ESP_OK) {
            static uint32_t s_last_in1_warn_ms;
            if ((now_ms - s_last_in1_warn_ms) >= 1000u) {
                s_last_in1_warn_ms = now_ms;
                ESP_LOGW(TAG, "IN1 read failed (%s) — using press-advance timeout",
                         esp_err_to_name(sens_err));
            }
            ready = false;
        } else if (ready) {
            ESP_LOGI(TAG, "IN1 dough ready — ending press advance early");
            enter_after_press_advance(sm, now_ms);
            return true;
        }
        if (deadline_reached(sm, now_ms)) {
            ESP_LOGI(TAG, "press advance timeout (sensor not ready)");
            enter_after_press_advance(sm, now_ms);
            return true;
        }
        return false;
    }

    if (!deadline_reached(sm, now_ms)) {
        return false;
    }

    switch (sm->state) {
    case MACHINE_PRESS_RETURNING:
        enter(sm, MACHINE_MIXING, now_ms, sm->run_cfg.mixing_duration_ms);
        break;
    case MACHINE_MIXING:
        enter(sm, MACHINE_MIXING_COMPLETE, now_ms, 50);
        break;
    case MACHINE_MIXING_COMPLETE:
        enter(sm, MACHINE_DOOR_OPENING, now_ms, sm->run_cfg.door_open_duration_ms);
        break;
    case MACHINE_DOOR_OPENING:
        enter(sm, MACHINE_DOUGH_TRANSFER, now_ms, sm->run_cfg.dough_transfer_duration_ms);
        break;
    case MACHINE_DOUGH_TRANSFER:
        enter(sm, MACHINE_DOOR_CLOSING, now_ms, sm->run_cfg.door_close_duration_ms);
        break;
    case MACHINE_DOOR_CLOSING:
        enter(sm, MACHINE_PRESS_ADVANCING, now_ms, sm->run_cfg.press_advancement_duration_ms);
        break;
    case MACHINE_PRESS_RELIEF:
        enter(sm, MACHINE_PRESS_HOLDING, now_ms, sm->run_cfg.press_hold_duration_ms);
        break;
    case MACHINE_PRESS_HOLDING:
        enter(sm, MACHINE_CUTTER_EXTENDING, now_ms, sm->run_cfg.cutter_extend_duration_ms);
        break;
    case MACHINE_CUTTER_EXTENDING:
        enter(sm, MACHINE_CUTTER_RETRACTING, now_ms, sm->run_cfg.cutter_return_duration_ms);
        break;
    case MACHINE_CUTTER_RETRACTING:
        enter(sm, MACHINE_CONVEYOR_RUNNING, now_ms, sm->run_cfg.conveyor_duration_ms);
        break;
    case MACHINE_CONVEYOR_RUNNING:
        enter(sm, MACHINE_FLATTENER_EXTENDING, now_ms, sm->run_cfg.flattener_extend_duration_ms);
        break;
    case MACHINE_FLATTENER_EXTENDING:
        enter(sm, MACHINE_FLATTENER_RETRACTING, now_ms, sm->run_cfg.flattener_return_duration_ms);
        break;
    case MACHINE_FLATTENER_RETRACTING:
        sm->state = MACHINE_COUNTER_UPDATE;
        (void)apply_or_fault(sm);
        break;
    default:
        break;
    }
    return true;
}
