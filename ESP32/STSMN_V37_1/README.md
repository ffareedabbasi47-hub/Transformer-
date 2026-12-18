# V37.1 firmware for Android 1.3.0

For a single file use [STSMN_V37.ino](../STSMN_V37/STSMN_V37.ino). For this modular version download the entire sketch directory. Run `python configure.py` here once to create a local private.h or copy private.h.example to private.h and fill both empty credentials with distinct random values (Wi-Fi 8–63 characters, token 16–64). Keep private.h private. Preserve your existing V37 credentials by copying your local private.h instead. No phone number is bundled.

## Build

The tested target is esp32dev in platformio.ini. Run `pio run` from this directory. Alternatively open STSMN_V37_1.ino in the Arduino IDE with ESP32 Dev Module, OneWire 2.3.8 and DallasTemperature 3.11.0. The IDE route has not been separately built. Keep the pins unchanged. No upload was performed.

## Demo controls

Use an isolated low-voltage DC simulator only. Read [the validation report](../../docs/STSMN_V37_VALIDATION.md) before use. Confirm the existing hardware's no-load condition and output polarity independently before startup. Startup current zero is inhibited-output calibration, not proof of zero physical current. The ADC settings are inherited prototype assumptions. A valid but incorrect input, including a loaded startup, can bias calibration. Do not treat the displayed risk as a probability.

- The network name is STSMN-TR001. Read credentials only in private.h. Status, health, events and GET flame are available on the local AP. POST contact and POST reset use a separate token parameter. Runtime flame configuration is read-only. V36 saved flame tuning is not applied. Review settings.h before use.
- GET /api/sensor?name=current returns one cached measurement. Accepted names are temp, current, voltage, smoke, flame and oil. Smoke and flame values here are signal percentages. Status fault mask bits 0 through 5 use that order. rawMv is current, voltage, smoke, flame, level. Missing readings can be null. Reject old or nonadvancing frames even when a connection is available.
- BOOT after startup requires a release followed by a three-second hold. If current zero was rejected and output is inhibited, this requests a new calibration. Only request this after confirming no load. If the zero is valid and phase is RESET_READY, the hold requests manual recovery. The supervisor rechecks readiness. The button never flips polarity. Do not hold BOOT during power-up.
- The minimum fault-free interval before manual reset is ten seconds. Wait for RESET_READY rather than relying on resetWaitS alone. A missing sensor at startup prevents arming. A fault while armed locks the output. When a warning occurs while already armed, monitoring continues until a trip criterion is met. An invalid reading is different from a confirmed zero.
- The event ring is best effort. The SMS queue is volatile and only captures trips with SMS enabled. A restored trip does not resend a previous SMS. Check the modem and saved contact separately. No SMS was sent during tests.

## Repeat the host suite

Use a separate working directory for test executables. Example from the kit directory with a C++11 compiler and Python 3:

    g++ -std=c++11 -O2 -x c++ simulation.cpp.test -o verify
    ./verify > frames.txt
    python check.py frames.txt

The recorded host run used Zig 0.13.0 in C++11 mode on Windows. The program writes 64 JSON lines and the summary. Any failed C++ assertion returns a nonzero exit code. See results.txt and the validation report for scope. This test does not simulate RTOS scheduling, blocked driver execution, RF delivery or the physical board.

## Android 1.3.0 pairing

Use Wi-Fi mode with STSMN-TR001. Stay connected if Android warns that this network has no internet. Set the app host to 192.168.4.1 and connect. The phone uses WIFI_AP_PASSWORD to join Wi-Fi. For changes to the saved alert number and trip resets, save STSMN_API_TOKEN separately under Settings in the app. Both are in private.h. They are not packaged in the APK. Use only the isolated demo network. Device HTTP is unencrypted.

Sensor Data shows all channels. Read requests one channel snapshot including its frame number and age at request time. The app reads phase, faultMask, trips, resetReady and nullable smoke/flame. V37.1 advertises protocol 37 and read-only flame diagnostics. The reset endpoint refuses stale frames with 503 and an absent trip with 409. Check the next live frame for the outcome.
