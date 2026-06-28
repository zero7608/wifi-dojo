#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "modes.h"
#include "config.h"
#include <string.h>

#define TAG                 "sta"
#define CONNECT_TIMEOUT_MS  12000
#define HOLD_MS             60000   // stay connected one minute before reconnecting
#define RETRY_GAP_MS        3000

#define BIT_CONNECTED  BIT0
#define BIT_DISCONN    BIT1

static EventGroupHandle_t wifi_events;
static volatile bool      enabled  = false;
static int                last_good = -1;   // index of the password that last worked

static void sta_event_handler(void *arg, esp_event_base_t base,
                              int32_t id, void *data) {
    if (base != WIFI_EVENT) return;
    if (id == WIFI_EVENT_STA_CONNECTED) {
        // Association + 4-way handshake complete.
        sta_connected = true;
        xEventGroupSetBits(wifi_events, BIT_CONNECTED);
    } else if (id == WIFI_EVENT_STA_DISCONNECTED) {
        sta_connected = false;
        xEventGroupSetBits(wifi_events, BIT_DISCONN);
    }
}

void sta_init(void) {
    wifi_events = xEventGroupCreate();
    esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                        sta_event_handler, NULL, NULL);
}

void sta_set_enabled(bool e) {
    enabled = e;
}

// Returns true if the target SSID is currently visible.
static bool scan_for_target(void) {
    wifi_scan_config_t sc = {
        .ssid        = (uint8_t *)config_get_ssid(),
        .show_hidden = false,
    };
    if (esp_wifi_scan_start(&sc, true) != ESP_OK) return false;

    uint16_t num = 0;
    esp_wifi_scan_get_ap_num(&num);

    // Always fetch records to release the driver's internal result list.
    wifi_ap_record_t recs[8];
    uint16_t got = sizeof(recs) / sizeof(recs[0]);
    esp_wifi_scan_get_ap_records(&got, recs);

    return num > 0;
}

// Try one password; returns true once associated (handshake done).
static bool attempt(const char *pass) {
    wifi_config_t sc = { 0 };
    strncpy((char *)sc.sta.ssid, config_get_ssid(), 32);
    strncpy((char *)sc.sta.password, pass, 64);
    sc.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;  // accept WPA2 and above (incl. WPA3-SAE)
    sc.sta.pmf_cfg.capable    = true;                // needed for WPA3-SAE
    esp_wifi_set_config(WIFI_IF_STA, &sc);

    xEventGroupClearBits(wifi_events, BIT_CONNECTED | BIT_DISCONN);
    if (esp_wifi_connect() != ESP_OK) return false;

    EventBits_t bits = xEventGroupWaitBits(wifi_events,
                                           BIT_CONNECTED | BIT_DISCONN,
                                           pdFALSE, pdFALSE,
                                           pdMS_TO_TICKS(CONNECT_TIMEOUT_MS));
    if (bits & BIT_CONNECTED) return true;

    esp_wifi_disconnect();
    vTaskDelay(pdMS_TO_TICKS(300));
    return false;
}

// Try the easy then hard password (last known good first).  Covers the
// target's WPA2-weak (easy) and WPA2-strong / WPA3 (hard) levels.
static bool try_connect(void) {
    const char *cands[2] = { config_get_pass_easy(), config_get_pass_hard() };
    int order[2] = { 0, 1 };
    if (last_good == 1) { order[0] = 1; order[1] = 0; }

    for (int i = 0; i < 2 && enabled && current_mode == MODE_HANDSHAKE; i++) {
        int idx = order[i];
        ESP_LOGI(TAG, "trying %s password", idx == 0 ? "easy" : "hard");
        if (attempt(cands[idx])) {
            last_good = idx;
            return true;
        }
    }
    return false;
}

void sta_task(void *pvParameters) {
    while (1) {
        if (!enabled || current_mode != MODE_HANDSHAKE) {
            vTaskDelay(pdMS_TO_TICKS(200));
            continue;
        }

        if (!scan_for_target()) {
            ESP_LOGI(TAG, "target '%s' not found, rescanning", config_get_ssid());
            vTaskDelay(pdMS_TO_TICKS(RETRY_GAP_MS));
            continue;
        }

        if (!try_connect()) {
            ESP_LOGW(TAG, "no password worked, retrying");
            vTaskDelay(pdMS_TO_TICKS(RETRY_GAP_MS));
            continue;
        }

        ESP_LOGI(TAG, "connected -- 4-way handshake generated, holding %ds", HOLD_MS / 1000);
        uint32_t held = 0;
        while (held < HOLD_MS && enabled &&
               current_mode == MODE_HANDSHAKE && sta_connected) {
            vTaskDelay(pdMS_TO_TICKS(500));
            held += 500;
        }

        ESP_LOGI(TAG, "disconnecting to force a fresh handshake on reconnect");
        esp_wifi_disconnect();
        xEventGroupWaitBits(wifi_events, BIT_DISCONN, pdTRUE, pdFALSE,
                            pdMS_TO_TICKS(3000));
        vTaskDelay(pdMS_TO_TICKS(1000));  // brief gap, then loop -> reconnect
    }
}
