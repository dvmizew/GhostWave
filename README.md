# GhostWave

ESP32 RF scanner and Web Serial dashboard. Scans FM (87.5–108.0 MHz via TEA5767), 2.4 GHz Wi-Fi (promiscuous mode, channels 1–13), and Bluetooth LE (active scan via NimBLE), streaming single-line JSON over serial at 921600 baud.

## Quick start

```bash
./start.sh          # serve dashboard on http://localhost:8080 and open browser
./start.sh all      # build, flash ESP32, and open dashboard
./start.sh flash    # build and upload firmware
./start.sh monitor  # serial monitor (921600 baud)
./start.sh check    # cppcheck + build + dashboard JS check
```

On Windows, run `start.bat` (or `start.bat all` / `start.bat flash`).

Requires a browser with Web Serial support (Chrome, Edge, Brave, Opera). Click **Connect** and select the ESP32 port.

## Wiring

Board: `esp32dev` (ESP32-WROOM-32) + TEA5767 module on `Wire1`:

| TEA5767 | ESP32   | Notes |
| ------- | ------- | ----- |
| VCC     | 3V3     | 3.3V matches ESP32 I2C logic |
| GND     | GND     | |
| SDA     | GPIO 27 | I2C1, 100 kHz |
| SCL     | GPIO 26 | I2C1, 100 kHz |

Plug an antenna or headphones into the TEA5767 3.5mm jack.

## Tabs

- **Radio FM** — 103-bin EU (87.5–108.0 MHz) or 161-bin Extended (76.0–108.0 MHz) spectrum + waterfall, clear-channel finder, live tuner (3.5mm audio out, seek, mute, mono, SM/HCC/SNC DSP toggles, presets), near-field mono carrier detector (`BUG_HUNTER`), detected stations list.
- **Wi-Fi 2.4G** — channel density/traffic chart, AP list (Wi-Fi 4–7, MLO, WPA/WPA2/WPA3, PMF, WPS model, 802.11k/v/r, Mesh, country/TX power, deauth/evil-twin flags, channel lock), associated clients (TX/RX, PHY/MCS, EAPOL M1–M4), directed probe requests.
- **BLE** — 120 ms active scan on Ch 37/38/39 with Bluetooth SIG company/service/member lookups and IEEE OUI lookups cached in `localStorage` for offline use.
- **Signals** — ASTM F3411 OpenDroneID receiver (Wi-Fi Beacon, Wi-Fi NAN, BLE `0xFFFA`), 802.11 P2P/vendor protocol detector (`ESP-NOW`, Apple `AWDL`, Wi-Fi Direct `P2P`, Miracast `WFD`), `.jsonl` session record/replay, browser GPS, and WiGLE v1.6 CSV / GeoJSON export.
- **System** — on-demand (`SYS_INFO`) ESP32 chip/clocks/MACs, heap/DRAM/Flash/NVS stats, FreeRTOS task stack watermarks, RF state, and TEA5767 5-byte `TX`/`RX` register decoder.

## Serial protocol

921600 baud, newline-terminated commands:

```text
SWEEP                     normal FM + Wi-Fi + BLE sweep
TUNE <87.5..108.0>        tune TEA5767 and enter live tuner mode
SEEK_UP | SEEK_DOWN       hardware FM seek
MUTE <1|0>                audio mute
MONO <1|0>                force mono / auto stereo
FM_DSP <sm> <hcc> <snc>   TEA5767 Soft Mute, High Cut, Stereo Noise Cancelling
FM_SCAN <1|0>             enable/pause FM sweep
FM_BAND <EU|EXT>          switch FM band: EU (87.5–108 MHz) or EXT (76–108 MHz)
BUG_HUNTER                near-field mono carrier scan
BUG_SENS <3..15>          bug hunter level threshold
WIFI_LOCK <1..13>         lock Wi-Fi sniffer to one channel
WIFI_UNLOCK               resume 1–13 channel hopping
SYS_INFO                  emit one-shot {"mode":"sys",...} diagnostics JSON
```

Telemetry frames are newline-delimited JSON with `"mode"` set to `"sweep"`, `"tuner"`, `"bug_hunter"`, or `"sys"`.

## Troubleshooting

- **Port busy:** close `pio device monitor` or any other serial terminal before connecting in the browser.
- **Linux permissions:** `sudo usermod -a -G dialout "$USER"` and re-login.
- **Flat FM / I2C NACK:** check GPIO 27 (SDA), GPIO 26 (SCL), 3.3V power, and antenna connection.
