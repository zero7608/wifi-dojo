#pragma once
#include <stdbool.h>

typedef enum {
    MODE_HANDSHAKE,      // scan -> connect -> hold 60s -> reconnect (regenerate 4-way handshakes)
    MODE_CONFIG_PORTAL,  // softAP captive portal to edit the target SSID + passwords
    MODE_COUNT,
} client_mode_t;

extern volatile client_mode_t current_mode;
extern volatile bool          sta_connected;  // true while associated to the target
