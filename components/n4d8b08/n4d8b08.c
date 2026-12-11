#include "n4d8b08.h"
#include "modbus_crc.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "n4d8b08";
static uint8_t s_slave = N4D8B08_DEFAULT_SLAVE;
static bool s_ready;
static SemaphoreHandle_t s_mutex;

static esp_err_t fc06(uint16_t reg, uint16_t value)
{
    uint8_t req[8];
    req[0] = s_slave;
    req[1] = 0x06;
    req[2] = (uint8_t)(reg >> 8);
    req[3] = (uint8_t)(reg & 0xFF);
    req[4] = (uint8_t)(value >> 8);
    req[5] = (uint8_t)(value & 0xFF);
    uint16_t crc = modbus_crc16(req, 6);
    req[6] = (uint8_t)(crc & 0xFF);
    req[7] = (uint8_t)(crc >> 8);

    /* 3.5 char quiet time @9600 ≈ 4ms */
    vTaskDelay(pdMS_TO_TICKS(5));
    uart_flush_input(N4D8B08_UART_NUM);
    int w = uart_write_bytes(N4D8B08_UART_NUM, (const char *)req, 8);
    if (w != 8) return ESP_FAIL;
    esp_err_t err = uart_wait_tx_done(N4D8B08_UART_NUM, pdMS_TO_TICKS(100));
    if (err != ESP_OK) return err;
    /* Auto DE/RE needs a short settle before RO is valid again. */
    vTaskDelay(pdMS_TO_TICKS(2));

    uint8_t resp[8];
    int r = uart_read_bytes(N4D8B08_UART_NUM, resp, 8, pdMS_TO_TICKS(200));
    if (r != 8) {
        ESP_LOGW(TAG,
                 "FC06 timeout/short read %d (reg=0x%04X val=0x%04X) tx=%02X%02X%02X%02X%02X%02X%02X%02X",
                 r, reg, value,
                 req[0], req[1], req[2], req[3], req[4], req[5], req[6], req[7]);
        return ESP_ERR_TIMEOUT;
    }
    uint16_t rcrc = modbus_crc16(resp, 6);
    if (resp[6] != (rcrc & 0xFF) || resp[7] != (rcrc >> 8)) {
        return ESP_ERR_INVALID_CRC;
    }
    /* Expect echo of request for FC06 */
    for (int i = 0; i < 6; i++) {
        if (resp[i] != req[i]) return ESP_ERR_INVALID_RESPONSE;
    }
    return ESP_OK;
}

static esp_err_t fc06_retry(uint16_t reg, uint16_t value)
{
    esp_err_t err = ESP_FAIL;
    for (int i = 0; i < 3; i++) {
        err = fc06(reg, value);
        if (err == ESP_OK) return ESP_OK;
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    return err;
}

/* FC03 read one holding register → 16-bit value.
 * Example (IN1): req 01 03 00 81 00 01 .. .. → resp 01 03 02 00 01 .. .. */
static esp_err_t fc03_u16(uint16_t reg, uint16_t *out)
{
    if (out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    uint8_t req[8];
    req[0] = s_slave;
    req[1] = 0x03;
    req[2] = (uint8_t)(reg >> 8);
    req[3] = (uint8_t)(reg & 0xFF);
    req[4] = 0x00;
    req[5] = 0x01; /* one register */
    uint16_t crc = modbus_crc16(req, 6);
    req[6] = (uint8_t)(crc & 0xFF);
    req[7] = (uint8_t)(crc >> 8);

    vTaskDelay(pdMS_TO_TICKS(5));
    uart_flush_input(N4D8B08_UART_NUM);
    int w = uart_write_bytes(N4D8B08_UART_NUM, (const char *)req, 8);
    if (w != 8) {
        return ESP_FAIL;
    }
    esp_err_t err = uart_wait_tx_done(N4D8B08_UART_NUM, pdMS_TO_TICKS(100));
    if (err != ESP_OK) {
        return err;
    }
    /* SP3485 auto DE/RE: allow bus turnaround before sampling RO. */
    vTaskDelay(pdMS_TO_TICKS(10));

    /* slave, FC, byte_count, data_hi, data_lo, crc_lo, crc_hi (+ possible noise) */
    uint8_t resp[16];
    int r = uart_read_bytes(N4D8B08_UART_NUM, resp, sizeof(resp), pdMS_TO_TICKS(200));
    if (r < 7) {
        ESP_LOGW(TAG,
                 "FC03 short read %d (reg=0x%04X) tx=%02X%02X%02X%02X%02X%02X%02X%02X",
                 r, reg, req[0], req[1], req[2], req[3], req[4], req[5], req[6], req[7]);
        return ESP_ERR_TIMEOUT;
    }

    /* Find a valid 7-byte FC03 frame in the buffer (skip leading noise). */
    int start = -1;
    for (int i = 0; i + 6 < r; i++) {
        if (resp[i] != s_slave || resp[i + 1] != 0x03 || resp[i + 2] != 0x02) {
            continue;
        }
        uint16_t rcrc = modbus_crc16(&resp[i], 5);
        if (resp[i + 5] == (rcrc & 0xFF) && resp[i + 6] == (rcrc >> 8)) {
            start = i;
            break;
        }
    }
    if (start < 0) {
        ESP_LOGW(TAG, "FC03 bad frame len=%d reg=0x%04X raw=%02X%02X%02X%02X%02X%02X%02X",
                 r, reg, resp[0], resp[1], resp[2], resp[3], resp[4], resp[5], resp[6]);
        return ESP_ERR_INVALID_RESPONSE;
    }
    *out = (uint16_t)((resp[start + 3] << 8) | resp[start + 4]);
    return ESP_OK;
}

static esp_err_t fc03_u16_retry(uint16_t reg, uint16_t *out)
{
    esp_err_t err = ESP_FAIL;
    for (int i = 0; i < 3; i++) {
        err = fc03_u16(reg, out);
        if (err == ESP_OK) {
            return ESP_OK;
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    return err;
}

esp_err_t n4d8b08_init(uint8_t slave_id, uint32_t baud)
{
    s_ready = false;
    s_slave = slave_id ? slave_id : N4D8B08_DEFAULT_SLAVE;
    if (baud == 0) baud = N4D8B08_DEFAULT_BAUD;
    if (s_mutex == NULL) {
        s_mutex = xSemaphoreCreateMutex();
        if (s_mutex == NULL) return ESP_ERR_NO_MEM;
    }

    uart_config_t cfg = {
        .baud_rate = (int)baud,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    esp_err_t err = uart_driver_install(N4D8B08_UART_NUM, 256, 256, 0, NULL, 0);
    if (err != ESP_OK) return err;

    err = uart_param_config(N4D8B08_UART_NUM, &cfg);
    if (err != ESP_OK) {
        (void)uart_driver_delete(N4D8B08_UART_NUM);
        return err;
    }

    err = uart_set_pin(N4D8B08_UART_NUM, N4D8B08_TX_GPIO, N4D8B08_RX_GPIO,
                       UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    if (err != ESP_OK) {
        (void)uart_driver_delete(N4D8B08_UART_NUM);
        return err;
    }

    s_ready = true;
    err = n4d8b08_close_all();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "close_all at init failed: %s (module may be unpowered)", esp_err_to_name(err));
        /* Still mark ready so HMI can retry; machine treats failures per command */
    }
    /* Default board links INx→Rx; unlink so laser IN1 cannot fire cutter R1. */
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    esp_err_t link_err = fc06_retry(N4D8B08_REG_IO_LINK, N4D8B08_IO_LINK_NONE);
    xSemaphoreGive(s_mutex);
    if (link_err != ESP_OK) {
        ESP_LOGW(TAG, "IO unlink (0x00FD=0) failed: %s", esp_err_to_name(link_err));
    }
    ESP_LOGI(TAG, "ready slave=%u baud=%lu TX=%d RX=%d", s_slave, (unsigned long)baud,
             N4D8B08_TX_GPIO, N4D8B08_RX_GPIO);
    return ESP_OK;
}

esp_err_t n4d8b08_set_channel(uint8_t channel_1_to_8, bool open)
{
    if (channel_1_to_8 < 1 || channel_1_to_8 > 8) return ESP_ERR_INVALID_ARG;
    if (!s_ready || s_mutex == NULL) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    esp_err_t err = fc06_retry(channel_1_to_8, open ? N4D8B08_CMD_OPEN : N4D8B08_CMD_CLOSE);
    xSemaphoreGive(s_mutex);
    return err;
}

esp_err_t n4d8b08_close_all(void)
{
    if (!s_ready || s_mutex == NULL) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    esp_err_t err = fc06_retry(0x0000, N4D8B08_CMD_CLOSE_ALL);
    xSemaphoreGive(s_mutex);
    return err;
}

esp_err_t n4d8b08_read_input(uint8_t channel_1_to_8, bool *on)
{
    if (channel_1_to_8 < 1 || channel_1_to_8 > 8 || on == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (!s_ready || s_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    uint16_t val = 0;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    esp_err_t err = fc03_u16_retry((uint16_t)(N4D8B08_REG_IN1 + (channel_1_to_8 - 1u)), &val);
    xSemaphoreGive(s_mutex);
    if (err != ESP_OK) {
        return err;
    }
    *on = (val != 0u);
    return ESP_OK;
}

bool n4d8b08_is_ready(void) { return s_ready; }
