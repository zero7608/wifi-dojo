# ESP32-C6 WiFi Practice Range

A pocket-sized WiFi security lab built from two ESP32-C6 boards.  One plays the target.  The other attacks it.  Parts cost is under twenty dollars for the pair, and both run off any USB power bank.

I built this because practicing WiFi attacks needs a target you actually own.  Attacking your neighbor's network is illegal.  A spare router is overkill and eats a power outlet.  Everything here is mine to break, and yours once you build it.

The C6 is the reason this exists.  It does WiFi 6 and native WPA3-SAE, which most hobbyist ESP32 builds skip entirely.  The WPA3 behavior alone is worth poking at.

## What's in here

```
firmware/target/   The practice target.  Builds wifi_range.bin.
firmware/client/   The companion attacker.  Builds wifi_client.bin.
diagrams/          Wiring and layout.
```

Both firmwares assume the same board: a Nano ESP32-C6 v1.0, four WS2812B LEDs on GPIO6, and a tactile button to GND on GPIO9.  Flash one board with the target, another with the client.

## The target (`firmware/target`)

A real access point with three modes.  One button cycles them.  Four LEDs show what it is doing.

- **Practice AP**: a connectable WPA2 or WPA3 AP.  Capture the handshake, run hashcat, work the whole chain.  A long press cycles the security level: WPA2 with a weak password, WPA2 with a strong one, then WPA3-SAE.  The number of lit green LEDs tells you which: two for weak, three for strong, four for WPA3.
- **Beacon Flood**: hundreds of phantom APs with randomized BSSIDs.  Clones nearby SSIDs if it sees any, falls back to Norse and Celtic names when the air is quiet.
- **Captive Portal**: an open AP named `FREE_WIFI` that pops the "sign in to network" page.  Browse to `192.168.4.1/settings` to change the Practice AP SSID and both passwords.  Those settings persist in NVS.

Default Practice AP credentials are `RANGE_TARGET` and `password123`.

## The client (`firmware/client`)

The other board.  Two modes, same button.

- **Handshake generator**: scans for the target SSID, connects using the easy password or the hard one, holds the link for a minute, then drops and reconnects.  Every reconnect forces a fresh 4-way handshake, so you get a steady supply to capture.  Two passwords cover all three target security levels because the hard password is shared by WPA2-strong and WPA3.  The LEDs sweep blue while searching and breathe green once associated.
- **Config portal**: brings up an open AP named `CLIENT_CONFIG` with a captive portal.  The page at `192.168.4.1` edits the target SSID and the easy and hard passwords the client tries.  Stored in NVS.  LEDs pulse cyan.

## Building and flashing

Both projects target ESP-IDF v5.4.1.  Install it, source the environment, then build and flash one board at a time.

```
. ~/esp/esp-idf/export.sh

cd firmware/target
idf.py set-target esp32c6
idf.py build
idf.py -p /dev/ttyACM0 flash monitor
```

Swap `target` for `client` to do the second board.  The Nano ESP32-C6 has two USB-C ports, one of them wired to an onboard CH343 USB-to-serial chip, so no external programmer is needed.  Plug into the CH343 port and it shows up as `/dev/ttyACM0`.

## Wiring

The Nano ESP32-C6 has an onboard 3.3V regulator, so there's no separate LDO to add.  The WS2812B strip takes 5V off the board's 5V pin, GPIO6 drives its data line through a 300 ohm resistor, and GPIO9 reads the button with the internal pullup.  Full diagram and parts list live in the write-up.

Leave GPIO8 alone.  It sets the ROM boot mode on the C6.  Tie it to 3.3V or let it float, and connect nothing to it.

## A few warnings

The beacon flood throws real interference on channel 6.  Keep it on the bench or in a Faraday bag anywhere that breaking real networks would be a problem.

This whole thing is a target you own attacking another target you own.  Pointing the client at a network you do not control is a crime.  Don't.
