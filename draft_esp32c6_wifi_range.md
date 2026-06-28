# Build Your Own Portable WiFi Practice Target with the ESP32-C6

If you want to practice WiFi security techniques, you have a problem: you need a target. Attacking your neighbor's network is illegal. Setting up a dedicated router just for practice is overkill and costs $30 or more. Even then it needs a power outlet and a permanent spot on the bench.

This build solves that. A pocket-sized WiFi practice range built around the ESP32-C6-WROOM-N4R2, powered by any USB power bank, in a 3D-printed case. Total parts cost is under $10. It fits in a jacket pocket and runs for hours.

<!-- IMAGE: finished device on a desk, LEDs lit -->

Three modes, one button:

- **Practice AP**: A real WPA2 or WPA3 access point with configurable password strength. Capture handshakes, run hashcat, practice the full attack chain against a target you own.
- **Beacon Flood**: Hundreds of fake access points flooding every WiFi scanner in range. Clones nearby SSIDs if any are visible, falls back to Norse and Celtic mythology if you are somewhere quiet.
- **Captive Portal**: An open AP that serves an educational page to anyone who connects. Demonstrates how portal-based credential interception works.

A short press cycles modes. A long press in Practice AP mode cycles the security level: WPA2 with a weak password, WPA2 with a strong password, then WPA3-SAE. Four WS2812B LEDs show status with color and animation.

The ESP32-C6 is the interesting part here. Most hobbyist security content ignores it. The C6 adds WiFi 6 (802.11ax) and native WPA3-SAE support. Most practice range builds use older ESP32 variants that cannot do WPA3 at all. This one can, and the WPA3 behavior is worth exploring on its own.

---

## What You Need

<!-- IMAGE: parts laid out on a bench -->

| Qty | Part | Approx cost |
|-----|------|-------------|
| 1 | ESP32-C6-WROOM-N4R2 | $4.50 |
| 1 | AMS1117-3.3 LDO | $0.50 |
| 1 | WS2812B strip, 4 LEDs | $1.50 |
| 1 | 6mm tactile button | $0.50 |
| 1 | 300 ohm resistor | <$0.10 |
| 1 | 100uF electrolytic cap | <$0.10 |
| 1 | 100nF ceramic cap | <$0.10 |
| 1 | 40x30mm perfboard | $0.50 |
| 4 | M2x6mm screws (lid) | $0.25 |
| 4 | M2x4mm screws (PCB) | $0.25 |
| 1 | USB power bank | on hand |

You will also need a USB-UART programmer (CH340, CP2102, or similar) for flashing. The WROOM module has no onboard USB, so this is a one-time requirement if you do not already have one.

Total: around $8 in parts plus the power bank.

---

## Wiring

<!-- IMAGE: wiring diagram or perfboard photo -->

Everything runs at 3.3V from the AMS1117 except the LED strip, which takes 5V directly from the USB input. WS2812B LEDs are more reliable at 5V, and the ESP32-C6 GPIO signal at 3.3V drives the data line cleanly enough in practice. If you get flicker, a 74AHCT125 level shifter between GPIO6 and the strip data pin will fix it.

```
USB 5V ─────────────────────────── WS2812B VCC
        │
        AMS1117-3.3
        │           │
       10uF        100nF   (both to GND)
        │
       3.3V ──────── ESP32-C6-WROOM VDD33

ESP32 GPIO6 ── 300 ohm ── WS2812B DATA IN
ESP32 GPIO9 ── button ── GND   (internal pullup enabled in firmware)
USB GND ─────────────────────────── common GND
```

**GPIO8 warning:** GPIO8 controls the ROM boot mode on the ESP32-C6. Leave it floating or tie it to 3.3V. Do not connect anything to it.

**GPIO9 note:** GPIO9 doubles as the BOOT pin. It needs to be high during boot, which the internal pullup handles automatically. After boot it works as a normal input with no issues.

---

## Firmware

Full source is on GitHub at [github.com/zero7608/wifi-dojo](https://github.com/zero7608/wifi-dojo). Here is a walkthrough of the key pieces.

### Structure

Five source files:

- `modes.h` - shared enums and extern declarations
- `button.c` - short and long press detection via GPIO interrupt
- `leds.c` - WS2812B animations via ESP-IDF RMT driver
- `beacon.c` - raw 802.11 frame injection and SSID pool management
- `captive_portal.c` - DNS server and HTTP server for portal mode
- `app_main.c` - init, task creation, AP configuration and management

### Modes

```c
typedef enum {
    MODE_PRACTICE_AP,
    MODE_BEACON_FLOOD,
    MODE_CAPTIVE_PORTAL,
} device_mode_t;

typedef enum {
    AP_SEC_WPA2_WEAK,
    AP_SEC_WPA2_STRONG,
    AP_SEC_WPA3,
} ap_security_t;
```

`current_mode` and `current_security` are volatile globals shared across tasks. The AP manager task polls them at 100ms intervals and reconfigures WiFi when either changes.

### Boot sequence

On power-up, the device initializes WiFi in APSTA mode (needed to scan while also running an AP later), then runs the boot animation while scanning for nearby networks. The scan results become the beacon flood SSID pool.

If fewer than three networks are found, the device loads a fallback list of about 60 Norse and Celtic figures: Odin, Fenrir, Surtr, Morrigan, Cernunnos, Dagda, and the rest. The fallback is a nice touch when you are working somewhere quiet and the scanner would otherwise just show a handful of fake clones.

### Button

The button task detects short and long presses using a rising-edge timestamp approach. The ISR fires on both edges: falling edge records the press time, rising edge computes the duration and sends an event to a FreeRTOS queue.

```c
static void IRAM_ATTR button_isr(void *arg) {
    uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);
    if (gpio_get_level(BUTTON) == 0) {
        press_start_ms = now;
    } else {
        uint32_t duration = now - press_start_ms;
        if (duration < DEBOUNCE_MS) return;
        btn_event_t evt = (duration >= LONG_PRESS_MS) ? BTN_LONG : BTN_SHORT;
        xQueueSendFromISR(btn_queue, &evt, NULL);
    }
}
```

Short press cycles modes. Long press in Practice AP mode cycles security level and flashes blue once, twice, or three times to confirm which level is now active.

### Beacon flood

The beacon flood sends raw 802.11 beacon frames using `esp_wifi_80211_tx()`. Each frame gets a freshly randomized BSSID:

```c
static void random_bssid(uint8_t *mac) {
    esp_fill_random(mac, 6);
    mac[0] = (mac[0] & 0xfe) | 0x02;  // locally administered, unicast
}
```

Setting the locally-administered bit marks the address as not from a real manufacturer. Most scanners show it anyway.

The task cycles through the SSID pool at 1ms intervals, roughly 1000 frames per second. Because the BSSID is random on every frame, each pass through the pool generates a fresh set of phantom APs. A scanner watching during a flood sees the pool SSIDs multiplied across hundreds of unique-looking BSSIDs.

The AP stays running during beacon flood mode. `esp_wifi_80211_tx()` works alongside the soft-AP interface, so you can flood beacons and still have a real connectable AP active at the same time.

### WPA3

WPA3-SAE requires Protected Management Frames. Without `pmf_cfg.required = true`, the AP silently falls back to WPA2. Set it explicitly:

```c
case AP_SEC_WPA3:
    strncpy((char *)ap_cfg.ap.password, PASS_STRONG, 64);
    ap_cfg.ap.authmode         = WIFI_AUTH_WPA3_PSK;
    ap_cfg.ap.pmf_cfg.required = true;
    break;
```

Connect to the WPA3 AP with aircrack-ng or hcxdumptool and watch what happens. Current tooling has limited SAE capture support. The handshake mechanism is fundamentally different from WPA2 and offline dictionary attacks do not work the same way. That is the lesson.

### Captive portal

The captive portal runs two services: a minimal UDP DNS server on port 53 that answers every query with 192.168.4.1, and an HTTP server that serves the portal page at the root and redirects everything else.

The DNS server builds its response in place on the receive buffer, appending an A record pointing to 192.168.4.1. Combined with the HTTP redirect, this triggers the "sign in to network" popup on iOS, Android, and Windows without any OS-specific handling.

<!-- IMAGE: phone showing captive portal popup and portal page -->

The portal page tells the connected user what just happened:

> You connected to a controlled hacking target. Your 4-way WPA2 handshake was captured on connect. This captive portal demonstrates credential interception. No data is logged or stored.

### LEDs

The LED strip uses the ESP-IDF `led_strip` managed component, which drives the WS2812B via the RMT peripheral. No bit-banging.

| State | Color | Pattern |
|-------|-------|---------|
| Boot scan | Blue | Sweep back and forth |
| Practice AP, no client | Green | Dim steady |
| Practice AP, client connected | Green | Slow breathe |
| Beacon flood | Orange/red | Fire chase |
| Captive portal | Magenta | Slow pulse |
| Mode transition | White | 3 flashes |
| Security level change | Blue | 1, 2, or 3 flashes |

The fire chase for beacon flood mode uses a hardcoded brightness falloff across the four LEDs: full orange at the head, stepping down to dim red at the tail. It looks intentional rather than glitchy, which matters when you are demoing this to someone.

---

## Case

<!-- IMAGE: case print on the AD5X bed, or finished case -->

The case is a two-part print. Body dimensions are 55mm x 44mm x 18mm with 2mm walls throughout. A perfboard with M2 standoffs sits 3mm above the floor. The LED strip sits in a shallow recessed channel in the floor, facing up through the lid.

The lid has a 25mm x 8mm translucent PETG window inset directly over the LED strip. The rest of the lid is black. On the FlashForge AD5X, the window and lid print as one piece with a material change, no post-processing needed. The button cap is a separate 10mm press-fit piece in orange PETG.

Four M2x6mm screws hold the lid down. Four M2x4mm screws hold the perfboard to the bosses.

STL files are in the repo.

---

## Using It

<!-- IMAGE: device next to a laptop running airodump-ng or a similar tool -->

**Practice AP mode:**

Power on and wait for the blue boot sweep to finish. The device starts in Practice AP mode with WPA2 weak. SSID is `RANGE_TARGET`, password is `password123`.

From another device, either connect directly or use `airodump-ng` to capture the 4-way handshake and crack it with hashcat or aircrack-ng. Long press to step up to WPA2 strong and repeat. Long press again for WPA3 and watch your toolchain.

**Beacon flood:**

Short press once. The fire chase starts. Open any WiFi scanner. If you are somewhere with real nearby networks, you will see clones of every local SSID spread across dozens of phantom BSSIDs. If you are somewhere quiet, you get the Norse and Celtic fallback pool.

**Captive portal:**

Short press twice from Practice AP. Open network `FREE_WIFI` appears. Connect from a phone. The OS popup opens the portal page.

---

## A Few Notes

The beacon flood creates real interference on channel 6. Keep it on the bench or in a Faraday bag in any space where disrupting real networks is a problem. The channel is hardcoded to 6 in `send_beacon()` and is one line to change.

If `esp_wifi_80211_tx()` returns `ESP_ERR_NOT_SUPPORTED` on your C6 build, check that `CONFIG_ESP_WIFI_ENABLE_WIFI_TX_BUFFER` is enabled in menuconfig. The ESP32-C6 radio architecture differs from the original ESP32 and this option is not always on by default.

This device is a target. You attack it. Taking it somewhere public and flooding the local beacon pool affects everyone in range. That is not what it is for.
