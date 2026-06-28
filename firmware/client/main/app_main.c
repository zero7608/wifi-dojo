#include "nvs_flash.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "modes.h"
#include "config.h"
#include <string.h>

// GPIO assignments (same hardware as the target board)
// GPIO6 = WS2812B data (via 300 ohm series resistor)
// GPIO9 = tactile button to GND (onboard BOOT button -- works as input post-boot)

#define AP_SSID_CONFIG  "CLIENT_CONFIG"

// defined in other translation units
extern void button_init(void);
extern void led_strip_init(void);
extern void boot_animation(void);
extern void sta_init(void);
extern void sta_set_enabled(bool enabled);
extern void config_portal_start(void);
extern void config_portal_stop(void);

extern void led_task(void *pvParameters);
extern void button_task(void *pvParameters);
extern void sta_task(void *pvParameters);

static bool portal_running = false;

static void wifi_init(void) {
    esp_netif_create_default_wifi_sta();
    esp_netif_create_default_wifi_ap();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_wifi_init(&cfg);
    esp_wifi_set_storage(WIFI_STORAGE_RAM);  // don't persist STA config across boots

    sta_init();  // registers STA event handler
}

static void configure_portal_ap(void) {
    wifi_config_t ap_cfg = { 0 };
    strncpy((char *)ap_cfg.ap.ssid, AP_SSID_CONFIG, 32);
    ap_cfg.ap.authmode       = WIFI_AUTH_OPEN;
    ap_cfg.ap.max_connection = 4;
    ap_cfg.ap.channel        = 1;
    esp_wifi_set_config(WIFI_IF_AP, &ap_cfg);
}

static void enter_handshake_mode(void) {
    if (portal_running) {
        config_portal_stop();
        portal_running = false;
    }
    esp_wifi_stop();
    esp_wifi_set_mode(WIFI_MODE_STA);
    esp_wifi_start();
    sta_set_enabled(true);
}

static void enter_config_portal_mode(void) {
    sta_set_enabled(false);
    esp_wifi_disconnect();
    esp_wifi_stop();
    esp_wifi_set_mode(WIFI_MODE_AP);
    configure_portal_ap();
    esp_wifi_start();
    config_portal_start();
    portal_running = true;
}

static void mode_manager_task(void *pvParameters) {
    client_mode_t last_mode = MODE_HANDSHAKE;  // initial mode started in app_main

    while (1) {
        if (current_mode != last_mode) {
            if (current_mode == MODE_CONFIG_PORTAL) enter_config_portal_mode();
            else                                    enter_handshake_mode();
            last_mode = current_mode;
        }
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

void app_main(void) {
    esp_err_t nvs_ret = nvs_flash_init();
    if (nvs_ret == ESP_ERR_NVS_NO_FREE_PAGES ||
        nvs_ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }

    config_load();

    esp_netif_init();
    esp_event_loop_create_default();

    button_init();
    led_strip_init();
    wifi_init();

    // Start in handshake mode (station).
    esp_wifi_set_mode(WIFI_MODE_STA);
    esp_wifi_start();
    sta_set_enabled(true);

    boot_animation();

    xTaskCreate(led_task,          "led",    4096, NULL, 3, NULL);
    xTaskCreate(button_task,       "btn",    2048, NULL, 5, NULL);
    xTaskCreate(sta_task,          "sta",    4096, NULL, 4, NULL);
    xTaskCreate(mode_manager_task, "mode",   4096, NULL, 4, NULL);
}
