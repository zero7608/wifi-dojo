#include "led_strip.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "modes.h"

#define TAG          "leds"
#define LED_DATA_PIN  GPIO_NUM_6
#define LED_COUNT     4

static led_strip_handle_t strip;
static SemaphoreHandle_t  strip_lock;

// The led_strip RMT driver is not thread safe.  led_task and button_task
// (via security_flash) both drive the strip, and two concurrent refresh
// calls leave the RMT channel enabled when the second one tries to enable
// it -- which surfaces as "rmt_tx_enable: channel not in init state".
// Serialize every set/refresh sequence so each frame renders atomically.
#define STRIP_LOCK()    xSemaphoreTake(strip_lock, portMAX_DELAY)
#define STRIP_UNLOCK()  xSemaphoreGive(strip_lock)

void led_strip_init(void) {
    strip_lock = xSemaphoreCreateMutex();

    led_strip_config_t cfg = {
        .strip_gpio_num   = LED_DATA_PIN,
        .max_leds         = LED_COUNT,
        .led_pixel_format = LED_PIXEL_FORMAT_GRB,
        .led_model        = LED_MODEL_WS2812,
    };
    led_strip_rmt_config_t rmt_cfg = {
        .clk_src        = RMT_CLK_SRC_DEFAULT,
        .resolution_hz  = 10 * 1000 * 1000,
        .flags.with_dma = false,
    };
    esp_err_t err = led_strip_new_rmt_device(&cfg, &rmt_cfg, &strip);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "led_strip_new_rmt_device failed on GPIO%d: %s",
                 LED_DATA_PIN, esp_err_to_name(err));
        return;
    }
    STRIP_LOCK();
    led_strip_clear(strip);
    led_strip_refresh(strip);
    STRIP_UNLOCK();
}

static void set_all(uint8_t r, uint8_t g, uint8_t b) {
    if (!strip) return;
    STRIP_LOCK();
    for (int i = 0; i < LED_COUNT; i++)
        led_strip_set_pixel(strip, i, r, g, b);
    led_strip_refresh(strip);
    STRIP_UNLOCK();
}

// Light the first n LEDs, clear the rest.  Used in Practice AP mode to show
// the encryption level: 2 lit = WPA2 weak, 3 lit = WPA2 strong, 4 = WPA3.
static void set_n(int n, uint8_t r, uint8_t g, uint8_t b) {
    if (!strip) return;
    if (n < 0) n = 0;
    if (n > LED_COUNT) n = LED_COUNT;
    STRIP_LOCK();
    for (int i = 0; i < LED_COUNT; i++) {
        if (i < n) led_strip_set_pixel(strip, i, r, g, b);
        else       led_strip_set_pixel(strip, i, 0, 0, 0);
    }
    led_strip_refresh(strip);
    STRIP_UNLOCK();
}

static void flash_white(int times) {
    for (int i = 0; i < times; i++) {
        set_all(200, 200, 200);
        vTaskDelay(pdMS_TO_TICKS(80));
        set_all(0, 0, 0);
        vTaskDelay(pdMS_TO_TICKS(80));
    }
}

void boot_scan_animation(void) {
    if (!strip) { vTaskDelay(pdMS_TO_TICKS(24 * 80)); return; }
    int pos = 0, dir = 1;
    for (int steps = 0; steps < 24; steps++) {
        STRIP_LOCK();
        led_strip_clear(strip);
        led_strip_set_pixel(strip, pos, 0, 0, 180);
        led_strip_refresh(strip);
        STRIP_UNLOCK();
        pos += dir;
        if (pos >= LED_COUNT - 1 || pos <= 0) dir = -dir;
        vTaskDelay(pdMS_TO_TICKS(80));
    }
    STRIP_LOCK();
    led_strip_clear(strip);
    led_strip_refresh(strip);
    STRIP_UNLOCK();
}

void security_flash(int count) {
    if (!strip) return;
    for (int i = 0; i < count; i++) {
        set_all(0, 0, 180);
        vTaskDelay(pdMS_TO_TICKS(120));
        set_all(0, 0, 0);
        vTaskDelay(pdMS_TO_TICKS(120));
    }
}

void led_task(void *pvParameters) {
    device_mode_t displayed_mode = MODE_PRACTICE_AP;

    int breathe_val = 20;
    int breathe_dir = 1;

    int fire_pos = 0;
    static const uint8_t fire_r[4] = { 255, 180, 100,  40 };
    static const uint8_t fire_g[4] = {  64,  45,  25,  10 };

    int cp_val = 20;
    int cp_dir = 1;

    while (1) {
        if (current_mode != displayed_mode) {
            displayed_mode = current_mode;
            fire_pos    = 0;
            breathe_val = 20;
            breathe_dir = 1;
            cp_val      = 20;
            cp_dir      = 1;
            flash_white(3);
        }

        switch (displayed_mode) {

            case MODE_PRACTICE_AP: {
                // Number of lit LEDs encodes the security level:
                // 2 = WPA2 weak, 3 = WPA2 strong, 4 = WPA3.
                int lit = current_security + 2;
                if (client_connected) {
                    breathe_val += breathe_dir * 5;
                    if (breathe_val >= 180) { breathe_val = 180; breathe_dir = -1; }
                    if (breathe_val <=  20) { breathe_val =  20; breathe_dir =  1; }
                    set_n(lit, 0, breathe_val, 0);
                    vTaskDelay(pdMS_TO_TICKS(20));
                } else {
                    set_n(lit, 0, 30, 0);
                    vTaskDelay(pdMS_TO_TICKS(100));
                }
                break;
            }

            case MODE_BEACON_FLOOD:
                if (strip) {
                    STRIP_LOCK();
                    for (int i = 0; i < LED_COUNT; i++) {
                        int idx = (fire_pos - i + LED_COUNT) % LED_COUNT;
                        led_strip_set_pixel(strip, idx, fire_r[i], fire_g[i], 0);
                    }
                    led_strip_refresh(strip);
                    STRIP_UNLOCK();
                }
                fire_pos = (fire_pos + 1) % LED_COUNT;
                vTaskDelay(pdMS_TO_TICKS(80));
                break;

            case MODE_CAPTIVE_PORTAL:
                cp_val += cp_dir * 3;
                if (cp_val >= 160) { cp_val = 160; cp_dir = -1; }
                if (cp_val <=  20) { cp_val =  20; cp_dir =  1; }
                set_all(cp_val, 0, cp_val / 2);
                vTaskDelay(pdMS_TO_TICKS(20));
                break;

            default:
                vTaskDelay(pdMS_TO_TICKS(100));
                break;
        }
    }
}
