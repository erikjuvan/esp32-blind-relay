# ESP32 blind relay

An ESP32 DevKit V1 joins the local 2.4 GHz Wi-Fi and drives a relay input on GPIO25. Use its browser page or the Python client to energize and de-energize the relay. The DevKit exposes a plain HTTP API that any LAN automation client can call. A Sonoff can be used alongside it as a separate device.

## Set up the DevKit

Use the classic ESP32 DevKit V1 (ESP-WROOM-32) and [ESP-IDF v5.5.6](https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32/get-started/index.html) with the ESP32 toolchain. The firmware uses the SDK's Wi-Fi station and HTTP server components and has no additional dependencies.

On this Windows setup, the ESP-IDF PowerShell profile omits the installed Xtensa compiler from `PATH`. In the activated ESP-IDF PowerShell session, add it with:

```powershell
$env:PATH = "C:\Espressif\tools\tools\xtensa-esp-elf\esp-14.2.0_20260121\xtensa-esp-elf\bin;$env:PATH"
Get-Command xtensa-esp32-elf-gcc
```

If that compiler folder is missing, install the ESP32 target toolchain with Espressif Installation Manager, then reopen the ESP-IDF PowerShell and check again. After the compiler is found, configure and build:

```text
idf.py set-target esp32
python -c "import secrets; print(secrets.token_hex(16))"
idf.py menuconfig
```

In **Blind relay**, set the Wi-Fi SSID, Wi-Fi password and generated relay access key. Set **Relay input is active low** only if the driver energizes with a low input. Wi-Fi setup requires a WPA2 or WPA3 network with an 8–63 byte passphrase. Keep the generated `sdkconfig`, firmware image and access key private.

```text
idf.py build
idf.py -p PORT flash monitor
```

Replace `PORT` with the dedicated relay DevKit's USB serial port. Open the `http://` address shown in the serial log. Enter the key and click **Relay on** or **Relay off**. Use **Refresh** to read the current state. A DHCP reservation lets scripts keep using the same address.

## Python and HTTP

The client uses the Python 3 standard library. Set the key in PowerShell, for example with `$env:BLIND_RELAY_KEY = Read-Host "Relay key"`. Then run these commands with the ESP32's address:

```text
python relay.py 192.168.1.50 status
python relay.py 192.168.1.50 off
python relay.py 192.168.1.50 on
```

For the timed power sequence, enter the key in PowerShell and run the following.

```powershell
$env:BLIND_RELAY_KEY = Read-Host "Relay key"
python relay.py 192.168.1.50 power-sequence
```

In Bash, use the following commands.

```bash
read -rsp 'Relay key: ' BLIND_RELAY_KEY
printf '\n'
export BLIND_RELAY_KEY
python relay.py 192.168.1.50 power-sequence
```

Replace the example address with the ESP32's IP. The script first reads relay state. If it is off, the script turns it on and waits 20 seconds. If it is already on, it skips only this initial 20-second wait. In either case it then turns the relay off for 2 seconds, on for 7 seconds, off for 2 seconds, and on again, leaving it on. Each requested state must be acknowledged before the timer starts or the sequence continues. If a request fails, the script stops and reports the error. A client or Wi-Fi failure during a power cut can leave the relay in its last state until another command reaches the ESP32.

| Request | Behavior |
| --- | --- |
| `GET /` | Browser controls |
| `GET /api/relay` | Read commanded relay state and GPIO input readback |
| `POST /api/relay` | Set relay state. Send `X-Relay-Key` and a one-byte body, `1` for on or `0` for off. |

Both API calls return JSON such as `{"on":true,"gpio":25,"level":1}`. With an active-low driver, relay on reports `"level":0`. Repeating a set request with the same body keeps the same state. HTTP sends the key in cleartext. Use the controller on a trusted LAN with no internet port forwarding. [ESP-IDF HTTP server](https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32/api-reference/protocols/esp_http_server.html)

## Relay connection and startup behavior

With USB facing down on the 30-pin DevKit V1, use D25 on the left header between D33 and D26. [Board pinout](https://www.circuitstate.com/wp-content/uploads/2022/12/ESP32-DevKit-V1-Pinout-r0.1-CIRCUITSTATE-Electronics.pdf)

Test GPIO25 first on a dedicated, USB-powered DevKit with the mains load disconnected. GPIO25 needs a driver input compatible with 3.3 V logic. Use the relay driver's specified supply and reference wiring, and have a competent electrician select and install the mains-side switching hardware for the blind motor load. Power the DevKit and driver independently of the switched blind supply so they stay reachable during a cut. [Espressif GPIO reference](https://docs.espressif.com/projects/esp-idf/en/v5.5.6/esp32/api-reference/peripherals/gpio.html) · [ESP32 datasheet](https://www.espressif.com/sites/default/files/documentation/esp32_datasheet_en.pdf) · [Electrical equipment safety](https://www.hse.gov.uk/electricity/withequip.htm)

Firmware starts with the relay de-energized and holds its last commanded state during a Wi-Fi outage. The driver needs an inactive bias while the ESP32 is in reset and GPIO25 is undriven. Default polarity is active high. With normally open contacts, the de-energized relay cuts power. With normally closed contacts, the de-energized relay restores power. The API reports the GPIO level and command state. Confirm actual relay operation and blind supply independently.

See [verification status](docs/STATUS.md) before connecting the relay to the installation.
