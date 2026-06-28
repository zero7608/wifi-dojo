#include "config.h"
#include "nvs.h"
#include "esp_log.h"
#include <string.h>

#define TAG        "config"
#define NVS_NS     "client"
#define KEY_SSID   "ssid"
#define KEY_EASY   "pw_easy"
#define KEY_HARD   "pw_hard"

// Defaults match the target firmware's out-of-box credentials.
#define DEFAULT_SSID  "RANGE_TARGET"
#define DEFAULT_EASY  "password123"
#define DEFAULT_HARD  "X7#mK9@pL2!q"

static char cfg_ssid[CFG_SSID_MAX]      = DEFAULT_SSID;
static char cfg_pass_easy[CFG_PASS_MAX] = DEFAULT_EASY;
static char cfg_pass_hard[CFG_PASS_MAX] = DEFAULT_HARD;

static void load_str(nvs_handle_t h, const char *key, char *dst, size_t dst_size) {
    size_t len = dst_size;
    if (nvs_get_str(h, key, dst, &len) != ESP_OK) {
        ESP_LOGD(TAG, "key '%s' not stored, keeping default", key);
    }
}

void config_load(void) {
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) != ESP_OK) {
        ESP_LOGI(TAG, "no stored config, using defaults");
        return;
    }
    load_str(h, KEY_SSID, cfg_ssid,      sizeof(cfg_ssid));
    load_str(h, KEY_EASY, cfg_pass_easy, sizeof(cfg_pass_easy));
    load_str(h, KEY_HARD, cfg_pass_hard, sizeof(cfg_pass_hard));
    nvs_close(h);
    ESP_LOGI(TAG, "loaded config: target='%s'", cfg_ssid);
}

void config_save(void) {
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs_open failed: %s", esp_err_to_name(err));
        return;
    }
    nvs_set_str(h, KEY_SSID, cfg_ssid);
    nvs_set_str(h, KEY_EASY, cfg_pass_easy);
    nvs_set_str(h, KEY_HARD, cfg_pass_hard);
    nvs_commit(h);
    nvs_close(h);
    ESP_LOGI(TAG, "saved config: target='%s'", cfg_ssid);
}

const char *config_get_ssid(void)      { return cfg_ssid; }
const char *config_get_pass_easy(void) { return cfg_pass_easy; }
const char *config_get_pass_hard(void) { return cfg_pass_hard; }

void config_set_ssid(const char *s) {
    strncpy(cfg_ssid, s, CFG_SSID_MAX - 1);
    cfg_ssid[CFG_SSID_MAX - 1] = '\0';
}

void config_set_pass_easy(const char *s) {
    strncpy(cfg_pass_easy, s, CFG_PASS_MAX - 1);
    cfg_pass_easy[CFG_PASS_MAX - 1] = '\0';
}

void config_set_pass_hard(const char *s) {
    strncpy(cfg_pass_hard, s, CFG_PASS_MAX - 1);
    cfg_pass_hard[CFG_PASS_MAX - 1] = '\0';
}
