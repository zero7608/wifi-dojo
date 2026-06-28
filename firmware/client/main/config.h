#pragma once

// The target AP that the client tries to connect to, plus the two candidate
// passwords (easy + hard).  Editable from the config portal at 192.168.4.1
// and persisted in NVS.  Defaults match the target firmware.

#define CFG_SSID_MAX  32   // includes null terminator (max 31 usable)
#define CFG_PASS_MAX  64   // includes null terminator (max 63 usable)

void config_load(void);
void config_save(void);

const char *config_get_ssid(void);
const char *config_get_pass_easy(void);
const char *config_get_pass_hard(void);

void config_set_ssid(const char *s);
void config_set_pass_easy(const char *s);
void config_set_pass_hard(const char *s);
