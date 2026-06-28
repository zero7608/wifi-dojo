#include "nvs_flash.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "modes.h"
#include "config.h"
#include <string.h>

// GPIO assignments for Nano ESP32-C6 v1.0
// Verify pin labels on your board against the underlying GPIO numbers before wiring.
// GPIO6  = WS2812B data (via 300 ohm series resistor)
// GPIO9  = tactile button to GND (this is the onboard BOOT button -- works as normal input post-boot)

// SSID and Practice AP passwords are runtime-editable via the captive portal
// (192.168.4.1/settings) and persisted in NVS -- see config.c.  The portal
// SSID stays compiled in.
#define AP_SSID_PORTAL  "FREE_WIFI"

static bool portal_running = false;

// defined in other translation units
extern void button_init(void);
extern void led_strip_init(void);
extern void boot_scan_animation(void);
extern void build_ssid_pool(void);
extern void captive_portal_start(void);
extern void captive_portal_stop(void);

extern void led_task(void *pvParameters);
extern void button_task(void *pvParameters);
extern void beacon_flood_task(void *pvParameters);

static void wifi_event_handler(void *arg, esp_event_base_t base,
                               int32_t id, void *data) {
    if      (id == WIFI_EVENT_AP_STACONNECTED)    client_connected = true;
    else if (id == WIFI_EVENT_AP_STADISCONNECTED) client_connected = false;
}

static void wifi_init(void) {
    esp_netif_create_default_wifi_ap();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_wifi_init(&cfg);

    esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                        wifi_event_handler, NULL, NULL);
    esp_wifi_set_mode(WIFI_MODE_APSTA);
    // esp_wifi_start() called from app_main after initial AP config is set
}

static void configure_ap(device_mode_t mode, ap_security_t sec) {
    wifi_config_t ap_cfg = { 0 };

    if (mode == MODE_CAPTIVE_PORTAL) {
        strncpy((char *)ap_cfg.ap.ssid, AP_SSID_PORTAL, 32);
        ap_cfg.ap.authmode       = WIFI_AUTH_OPEN;
        ap_cfg.ap.max_connection = 8;
    } else {
        strncpy((char *)ap_cfg.ap.ssid, config_get_ssid(), 32);
        ap_cfg.ap.max_connection = 4;

        switch (sec) {
            case AP_SEC_WPA2_WEAK:
                strncpy((char *)ap_cfg.ap.password, config_get_pass_weak(), 64);
                ap_cfg.ap.authmode = WIFI_AUTH_WPA2_PSK;
                break;
            case AP_SEC_WPA2_STRONG:
                strncpy((char *)ap_cfg.ap.password, config_get_pass_strong(), 64);
                ap_cfg.ap.authmode = WIFI_AUTH_WPA2_PSK;
                break;
            case AP_SEC_WPA3:
                strncpy((char *)ap_cfg.ap.password, config_get_pass_strong(), 64);
                ap_cfg.ap.authmode         = WIFI_AUTH_WPA3_PSK;
                ap_cfg.ap.pmf_cfg.required = true;
                break;
            default: break;
        }
    }

    esp_wifi_set_config(WIFI_IF_AP, &ap_cfg);
}

static void ap_manager_task(void *pvParameters) {
    device_mode_t last_mode = MODE_PRACTICE_AP;
    ap_security_t last_sec  = AP_SEC_WPA2_WEAK;
    // initial config already applied in app_main before esp_wifi_start()

    while (1) {
        bool mode_changed = (current_mode != last_mode);
        bool sec_changed  = (current_security != last_sec);

        bool needs_restart = mode_changed &&
                             (current_mode  == MODE_CAPTIVE_PORTAL ||
                              last_mode     == MODE_CAPTIVE_PORTAL ||
                              (current_mode == MODE_PRACTICE_AP && sec_changed));

        if (mode_changed || sec_changed) {

            if (last_mode == MODE_CAPTIVE_PORTAL && current_mode != MODE_CAPTIVE_PORTAL) {
                captive_portal_stop();
                portal_running = false;
            }

            if (needs_restart) {
                esp_wifi_stop();
                configure_ap(current_mode, current_security);
                esp_wifi_start();
            } else if (current_mode == MODE_PRACTICE_AP) {
                // security level change without portal -- just reconfigure
                configure_ap(current_mode, current_security);
            }

            if (current_mode == MODE_CAPTIVE_PORTAL && !portal_running) {
                captive_portal_start();
                portal_running = true;
            }

            last_mode = current_mode;
            last_sec  = current_security;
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
    configure_ap(MODE_PRACTICE_AP, AP_SEC_WPA2_WEAK);  // set config before start
    esp_wifi_start();

    boot_scan_animation();
    build_ssid_pool();

    xTaskCreate(led_task,          "led",    4096, NULL, 3, NULL);
    xTaskCreate(button_task,       "btn",    2048, NULL, 5, NULL);
    xTaskCreate(beacon_flood_task, "bcn",    4096, NULL, 2, NULL);
    xTaskCreate(ap_manager_task,   "ap_mgr", 4096, NULL, 4, NULL);
}
