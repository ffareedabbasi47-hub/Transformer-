# STSMN V37.1 | ESP32 engineering prototype

V37.1 is the Wi-Fi demo firmware paired with Android 1.3.0. [Source and setup](../ESP32/STSMN_V37_1/). The 103 Android JVM tests include 64 firmware-generated status frames covering all sensor availability combinations. They do not exercise a physical phone.

## Behavior

1. Start with output inhibited. Check storage and watchdog, sample the current offset while inhibited, then collect temperature, current, voltage, smoke, flame and liquid-level readings.
2. Require all six channels, smoke warm-up (at least 60 seconds), a valid flame baseline and a stable healthy interval. Unknown readings cannot authorize arming. All 17 GPIO assignments match V36.
3. Supervise the acquisition task independently. A missing frame beyond 750 ms inhibits the commanded output on the supervisor's next check. If protection is lost while armed, latch a trip. A known emergency takes precedence over a missing channel.
4. Keep sampling during a trip. Require at least 10 seconds open and 10 continuous seconds of healthy recovery, then a deliberate acknowledgement and a fresh stability check. A current drop on cutoff alone cannot restore the relay.
5. Keep each alert's original incident ID, cause, uptime, risk and available temperature through retries. The eight-entry RAM queue uses attempt IDs, bounded retries and a modem-acceptance rate limit. Check dropped messages in health telemetry.

The status response keeps SAFE, WARNING and EMERGENCY and adds a phase, fault mask, sample times and reset readiness. Unavailable measurements may be null. The per-channel endpoint reads a snapshot without initiating a competing hardware conversion. Runtime flame tuning is read-only. The BOOT input no longer changes relay polarity.

## Validation

The ESP32 Dev Module build succeeded with PlatformIO Espressif32 6.10.0, Arduino ESP32 2.0.17, OneWire 2.3.8 and DallasTemperature 3.11.0. Final linker estimates were 49,724 bytes of static RAM (15.2%) and 822,617 bytes of flash (62.8%). Static allocation excludes runtime peaks.

| Host scenario family | Passed |
|---|---:|
| Missing channel at startup and recovery | 1,000 / 1,000 |
| Warm-up and stable arming | 1,000 / 1,000 |
| SMS queue, stale responses and retry | 1,000 / 1,000 |
| Simulated ADC and temperature pipeline | 1,000 / 1,000 |
| Armed sensor loss | 1,000 / 1,000 |
| Current warning and timed trip | 1,000 / 1,000 |
| Temperature warning and timed trip | 1,000 / 1,000 |
| Flame with a concurrent sensor fault | 1,000 / 1,000 |
| Stale frame | 1,000 / 1,000 |
| Low liquid level and smoke | 1,000 / 1,000 |

The suite ran 10,000 deterministic seeded variations across ten families. C++ recorded 712,127 checks including boundary cases. Thirty additional-channel changes were observed with one unavailable input at a time. All 64 sensor availability masks produced parseable status JSON with expected null fields. The host suite uses production sensor, supervisor, outbox and status formatting code with simulated clocks and devices. It does not execute the full FreeRTOS runtime.

## Remaining bench work

No board was flashed or electrically tested. Verify sensor calibration, no-load offset, relay polarity and actual contact behavior, disconnects, noise, timing under load, brownouts, storage failures, network clients and SMS reception on an isolated low-voltage demonstration rig. The calibration flags remain unverified. A plausible floating voltage or stuck signal can resemble a real reading. If the voltage input only sees power after the relay closes, this version intentionally stays inhibited at startup. Contact position cannot be inferred from GPIO alone. Modem acceptance does not establish handset delivery. In-memory alerts do not survive power loss. Phone pairing and authenticated device changes still need a physical test.

No mains or real transformer use. This prototype is not certified protection equipment.

## Repository review for Android 1.3.0

- Android release build and signature verification are separate from the debug APK built in CI. Release lint reported zero errors and eleven warnings. Remaining items include SDK and dependency updates, local HTTP, backup rules and a design editor warning. Treat the ESP32 Wi-Fi as an isolated demo network.
- The Node server now preserves unknown smoke and flame readings while requiring explicit relay and alarm booleans. Nine Node tests passed. The ws dependency was updated from 8.21.3 to 8.23.3 and the production npm audit reported zero known vulnerabilities at review time.
- Host tests compare the complete 64-frame fixture with the Android tests. CI also runs legacy firmware tests. The standalone file is generated from the modular sources by tools/make_v37.py. Only the public configuration template is used.
- Checked the tracked inventory for local device credentials, the old alert number and release key material. Removed personal examples from current files. Historical commits remain unchanged.
- This is a build, dependency and cross-component review. It does not certify every path, real hardware, live SMS, maps, device pairing, cloud deployment or the absence of defects.
