# Development status

The standalone DevKit V1 firmware implements Wi-Fi station reconnect, browser control and HTTP set/read operations on GPIO25. The Python client uses the same API. The firmware keeps the last command across Wi-Fi reconnects and de-energizes the relay on boot. Active-low inputs are selectable in menuconfig.

The exact Sonoff model and firmware are unspecified. The integration point is the documented HTTP API. The client can run on a computer that can reach the ESP32.

The GPIO25 ESP32 build passed with ESP-IDF v5.5.6 and Xtensa GCC 14.2.0. The GPIO25 client passed loopback HTTP checks for status, on and off, and the browser displayed the GPIO25 readback from a mock response. Earlier CLI verification covered numeric aliases, rejected keys, redirects and a mismatched acknowledgement. The page script passed mocked fetch checks for initial status, both buttons and a rejected key.

On 2026-12-12, esptool identified the relay DevKit as an ESP32-D0WDQ6 (MAC `24:6f:28:b1:98:98`) and verified the bootloader, application and partition table writes at 460800 baud. Flashing via the physical CP210x serial interface bypassed a `COM5` conflict with com0com. After the operator removed the virtual port, Windows mapped `COM5` to the Silicon Labs driver and the startup log was readable at 115200 baud.

The original USB cable caused brownout resets during Wi-Fi radio calibration, including with the relay circuit disconnected. The operator replaced the cable and reported that the controller worked without further brownout resets in their test.

The Python client's `power-sequence` command skips the initial 20-second wait if the relay reports that it is already on. Both starting states proceed through the off/on/off sequence and finish on. The API reports current state, so the client has no elapsed on-time measurement. Mocked checks verified the request order and wait times for both starting states and that a failed write stops the sequence.
