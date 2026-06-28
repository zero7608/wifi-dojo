#pragma once
#include <stdbool.h>

typedef enum {
    MODE_PRACTICE_AP,
    MODE_BEACON_FLOOD,
    MODE_CAPTIVE_PORTAL,
    MODE_COUNT,
} device_mode_t;

typedef enum {
    AP_SEC_WPA2_WEAK,
    AP_SEC_WPA2_STRONG,
    AP_SEC_WPA3,
    AP_SEC_COUNT,
} ap_security_t;

extern volatile device_mode_t current_mode;
extern volatile ap_security_t current_security;
extern volatile bool          client_connected;
