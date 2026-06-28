#pragma once

// Runtime-editable Practice AP credentials, persisted in NVS.
// Editable from the captive portal at 192.168.4.1/settings.

#define CFG_SSID_MAX   32   // includes null terminator (max 31 usable)
#define CFG_PASS_MAX   64   // includes null terminator (max 63 usable)

// Load persisted values from NVS, falling back to the compiled defaults.
// Call once at startup before configure_ap().
void config_load(void);

// Persist the current values to NVS.
void config_save(void);

const char *config_get_ssid(void);
const char *config_get_pass_weak(void);
const char *config_get_pass_strong(void);

// Setters copy at most CFG_*_MAX-1 chars and always null-terminate.
void config_set_ssid(const char *s);
void config_set_pass_weak(const char *s);
void config_set_pass_strong(const char *s);
