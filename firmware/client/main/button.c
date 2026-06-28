#include "driver/gpio.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "modes.h"

#define BUTTON       GPIO_NUM_9
#define DEBOUNCE_MS  50

volatile client_mode_t current_mode  = MODE_HANDSHAKE;
volatile bool          sta_connected = false;

static QueueHandle_t     btn_queue;
static volatile uint32_t press_start_ms = 0;

static void IRAM_ATTR button_isr(void *arg) {
    uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);
    if (gpio_get_level(BUTTON) == 0) {
        press_start_ms = now;
    } else {
        uint32_t duration = now - press_start_ms;
        if (duration < DEBOUNCE_MS) return;
        uint8_t evt = 1;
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
    btn_queue = xQueueCreate(4, sizeof(uint8_t));
    gpio_install_isr_service(0);
    gpio_isr_handler_add(BUTTON, button_isr, NULL);
}

void button_task(void *pvParameters) {
    uint8_t evt;
    while (1) {
        if (xQueueReceive(btn_queue, &evt, portMAX_DELAY)) {
            // Short or long press both cycle between the two modes.
            current_mode = (current_mode + 1) % MODE_COUNT;
        }
    }
}
