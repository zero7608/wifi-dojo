#include "driver/gpio.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "modes.h"

#define BUTTON          GPIO_NUM_9
#define LONG_PRESS_MS   500
#define DEBOUNCE_MS     50

volatile device_mode_t current_mode     = MODE_PRACTICE_AP;
volatile ap_security_t current_security = AP_SEC_WPA2_WEAK;
volatile bool          client_connected = false;

typedef enum { BTN_SHORT, BTN_LONG } btn_event_t;

static QueueHandle_t        btn_queue;
static volatile uint32_t    press_start_ms = 0;

static void IRAM_ATTR button_isr(void *arg) {
    uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);
    if (gpio_get_level(BUTTON) == 0) {
        press_start_ms = now;
    } else {
        uint32_t duration = now - press_start_ms;
        if (duration < DEBOUNCE_MS) return;
        btn_event_t evt = (duration >= LONG_PRESS_MS) ? BTN_LONG : BTN_SHORT;
        xQueueSendFromISR(btn_queue, &evt, NULL);
    }
}

void button_init(void) {
    gpio_config_t cfg = {
        .pin_bit_mask = (1ULL << BUTTON),
        .mode         = GPIO_MODE_INPUT,
        .pull_up_en   = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_ANYEDGE,
    };
    gpio_config(&cfg);
    btn_queue = xQueueCreate(4, sizeof(btn_event_t));
    gpio_install_isr_service(0);
    gpio_isr_handler_add(BUTTON, button_isr, NULL);
}

// defined in leds.c
extern void security_flash(int count);

void button_task(void *pvParameters) {
    btn_event_t evt;
    while (1) {
        if (xQueueReceive(btn_queue, &evt, portMAX_DELAY)) {
            if (evt == BTN_SHORT) {
                current_mode = (current_mode + 1) % MODE_COUNT;
            } else {
                if (current_mode == MODE_PRACTICE_AP) {
                    current_security = (current_security + 1) % AP_SEC_COUNT;
                    security_flash(current_security + 1);
                }
            }
        }
    }
}
