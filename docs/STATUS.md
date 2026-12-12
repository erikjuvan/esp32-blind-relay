# Development status

The standalone DevKit V1 firmware implements Wi-Fi station reconnect, browser control and HTTP set/read operations on GPIO25. The Python client uses the same API. The firmware keeps the last command across Wi-Fi reconnects and de-energizes the relay on boot. Active-low inputs are selectable in menuconfig.

The exact Sonoff model and firmware are unspecified. The integration point is the documented HTTP API. The client can run on a computer that can reach the ESP32.

The GPIO25 ESP32 build passed with ESP-IDF v5.5.6 and Xtensa GCC 14.2.0. The GPIO25 client passed loopback HTTP checks for status, on and off, and the browser displayed the GPIO25 readback from a mock response. Earlier CLI verification covered numeric aliases, rejected keys, redirects and a mismatched acknowledgement. The page script passed mocked fetch checks for initial status, both buttons and a rejected key.

On 2026-12-12, esptool identified the relay DevKit as an ESP32-D0WDQ6 (MAC `24:6f:28:b1:98:98`) and verified the bootloader, application and partition table writes at 460800 baud. The `COM5` alias resolved to com0com rather than the CP210x bridge. Flashing via the physical CP210x serial interface succeeded. On restart, the USB log at 115200 baud repeatedly reported `Brownout detector was triggered` and printed no HTTP address.

After the PC restart, the operator reconnected the DevKit with the relay circuit removed. USB-only startup still repeatedly triggers the brownout detector. The complete log reaches app_main and Wi-Fi initialization, then resets during full PHY calibration after reporting unavailable stored calibration data. HTTP has no confirmed address. The measured supply voltage is unknown. Check a different USB cable and a direct PC USB port, then measure the board supply or compare another DevKit if resets persist.

After the operator removed the com0com port, Windows mapped `COM5` to the Silicon Labs driver. The startup log was readable on `COM5` and still showed repeated brownout resets.

The Python client's `power-sequence` command skips the initial 20-second wait if the relay reports that it is already on. Both starting states proceed through the off/on/off sequence and finish on. The API reports current state, so the client has no elapsed on-time measurement. Mocked checks verified the request order and wait times for both starting states and that a failed write stops the sequence.

Once the board boots reliably, verify Wi-Fi and HTTP status, then check GPIO25 and relay operation on the low-voltage bench.
