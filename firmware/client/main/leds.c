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

// The led_strip RMT driver is not thread safe; led_task and the boot
// animation both drive the strip.  Serialize every set/refresh sequence so
// each frame renders atomically (avoids "rmt_tx_enable: channel not in init
// state").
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

static void flash_white(int times) {
    for (int i = 0; i < times; i++) {
        set_all(200, 200, 200);
        vTaskDelay(pdMS_TO_TICKS(80));
        set_all(0, 0, 0);
        vTaskDelay(pdMS_TO_TICKS(80));
    }
}

void boot_animation(void) {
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

void led_task(void *pvParameters) {
    client_mode_t displayed_mode = MODE_HANDSHAKE;

    int breathe_val = 20, breathe_dir = 1;
    int scan_pos = 0, scan_dir = 1;
    int cp_val = 20, cp_dir = 1;

    while (1) {
        if (current_mode != displayed_mode) {
            displayed_mode = current_mode;
            breathe_val = 20; breathe_dir = 1;
            scan_pos = 0;     scan_dir = 1;
            cp_val = 20;      cp_dir = 1;
            flash_white(3);
        }

        switch (displayed_mode) {

            case MODE_HANDSHAKE:
                if (sta_connected) {
                    // Connected (handshake captured) -- green breathe.
                    breathe_val += breathe_dir * 5;
                    if (breathe_val >= 180) { breathe_val = 180; breathe_dir = -1; }
                    if (breathe_val <=  20) { breathe_val =  20; breathe_dir =  1; }
                    set_all(0, breathe_val, 0);
                    vTaskDelay(pdMS_TO_TICKS(20));
                } else if (strip) {
                    // Searching / reconnecting -- blue scanner sweep.
                    STRIP_LOCK();
                    led_strip_clear(strip);
                    led_strip_set_pixel(strip, scan_pos, 0, 0, 180);
                    led_strip_refresh(strip);
                    STRIP_UNLOCK();
                    scan_pos += scan_dir;
                    if (scan_pos >= LED_COUNT - 1 || scan_pos <= 0) scan_dir = -scan_dir;
                    vTaskDelay(pdMS_TO_TICKS(120));
                } else {
                    vTaskDelay(pdMS_TO_TICKS(120));
                }
                break;

            case MODE_CONFIG_PORTAL:
                // Cyan pulse.
                cp_val += cp_dir * 3;
                if (cp_val >= 160) { cp_val = 160; cp_dir = -1; }
                if (cp_val <=  20) { cp_val =  20; cp_dir =  1; }
                set_all(0, cp_val, cp_val);
                vTaskDelay(pdMS_TO_TICKS(20));
                break;

            default:
                vTaskDelay(pdMS_TO_TICKS(100));
                break;
        }
    }
}
