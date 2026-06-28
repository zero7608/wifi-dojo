#include "config.h"
#include "nvs.h"
#include "esp_log.h"
#include <string.h>

#define TAG       "config"
#define NVS_NS    "practice"
#define KEY_SSID  "ssid"
#define KEY_WEAK  "pw_weak"
#define KEY_STRONG "pw_strong"

// Compiled defaults -- used on first boot before anything is saved.
#define DEFAULT_SSID    "RANGE_TARGET"
#define DEFAULT_WEAK    "password123"
#define DEFAULT_STRONG  "X7#mK9@pL2!q"

static char cfg_ssid[CFG_SSID_MAX]        = DEFAULT_SSID;
static char cfg_pass_weak[CFG_PASS_MAX]   = DEFAULT_WEAK;
static char cfg_pass_strong[CFG_PASS_MAX] = DEFAULT_STRONG;

static void load_str(nvs_handle_t h, const char *key, char *dst, size_t dst_size) {
    size_t len = dst_size;
    esp_err_t err = nvs_get_str(h, key, dst, &len);
    if (err != ESP_OK) {
        ESP_LOGD(TAG, "key '%s' not stored, keeping default", key);
    }
}

void config_load(void) {
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READONLY, &h);
    if (err != ESP_OK) {
        ESP_LOGI(TAG, "no stored config, using defaults");
        return;
    }
    load_str(h, KEY_SSID,   cfg_ssid,        sizeof(cfg_ssid));
    load_str(h, KEY_WEAK,   cfg_pass_weak,   sizeof(cfg_pass_weak));
    load_str(h, KEY_STRONG, cfg_pass_strong, sizeof(cfg_pass_strong));
    nvs_close(h);
    ESP_LOGI(TAG, "loaded config: ssid='%s'", cfg_ssid);
}

void config_save(void) {
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &h);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs_open failed: %s", esp_err_to_name(err));
        return;
    }
    nvs_set_str(h, KEY_SSID,   cfg_ssid);
    nvs_set_str(h, KEY_WEAK,   cfg_pass_weak);
    nvs_set_str(h, KEY_STRONG, cfg_pass_strong);
    nvs_commit(h);
    nvs_close(h);
    ESP_LOGI(TAG, "saved config: ssid='%s'", cfg_ssid);
}

const char *config_get_ssid(void)        { return cfg_ssid; }
const char *config_get_pass_weak(void)   { return cfg_pass_weak; }
const char *config_get_pass_strong(void) { return cfg_pass_strong; }

void config_set_ssid(const char *s) {
    strncpy(cfg_ssid, s, CFG_SSID_MAX - 1);
    cfg_ssid[CFG_SSID_MAX - 1] = '\0';
}

void config_set_pass_weak(const char *s) {
    strncpy(cfg_pass_weak, s, CFG_PASS_MAX - 1);
    cfg_pass_weak[CFG_PASS_MAX - 1] = '\0';
}

void config_set_pass_strong(const char *s) {
    strncpy(cfg_pass_strong, s, CFG_PASS_MAX - 1);
    cfg_pass_strong[CFG_PASS_MAX - 1] = '\0';
}
