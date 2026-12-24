# STSMN – Smart Transformer Safety & Monitoring Network

ESP32 (protection controller) → local Wi-Fi → Android app (dashboard).
**LOW-VOLTAGE DEMO ONLY – never connect to 230 V mains or a real transformer.**

## Android 1.8.0 (build 17) and ESP32 V39

[Signed APK](https://github.com/ffareedabbasi47-hub/Transformer-/releases/download/v1.8.0/STSMN-1.8.0-final.apk) · [V39 sketch](ESP32/STSMN_V39/STSMN_V39.ino) · [Release files](https://github.com/ffareedabbasi47-hub/Transformer-/releases/tag/v1.8.0)

Set Wi-Fi credentials, API token and any alert number locally. Keep them private. Phone SMS backup defaults to off and requires opt-in, SMS permission and a live foreground emergency. Carrier charges may apply. The relay can turn on automatically after recovery. Use only an isolated low-voltage indicator.

## Previous release — Android 1.7.0 and ESP32 V38.1

**[Download signed APK](https://github.com/ffareedabbasi47-hub/Transformer-/releases/download/v1.7.0/STSMN-1.7.0.apk)** · [Complete sketch](ESP32/STSMN_V381_GPIO39/STSMN_V381_GPIO39.ino) · [Download INO](https://github.com/ffareedabbasi47-hub/Transformer-/releases/download/v1.7.0/STSMN_V381_GPIO39.ino) · [Release notes](https://github.com/ffareedabbasi47-hub/Transformer-/releases/tag/v1.7.0)

**Automatic relay operation. Use only an isolated low-voltage indicator demo.** Keep load power disconnected during startup and calibration. The relay can energize without an app command after startup and recovery. Physical contact position is unverified. Do not use this prototype for safety-critical control or with a load that could cause harm on restart.

- Green indicates SAFE. Yellow starts at 55 and clears below 45. Low oil and voltage contribute points without forcing the score to 55. Red and buzzer indicate emergency at 80 or a critical event.
- The current channel retains the 30 A ACS712 on GPIO39, 3 A warning and 5 A trip after 1.5 seconds. GPIO21 controls the relay. The displayed current is not a calibrated reference. A previous unloaded test produced false current readings when the relay switched. Check against a reference instrument before relying on readings.
- The relay stays open during the first 15 seconds and until inputs are ready, including MQ2 warm-up. After a trip, recovery requires valid inputs below 60 for 10 seconds and normal conditions for 3 more seconds. Persistent sensor loss inhibits the output. Stale frames and controller faults can inhibit it immediately.
- The dashboard monitors the ESP32. There is no motor Start or Reset Lock button. Emergency SMS uses the ESP32 modem. No phone SMS permission is required.

Save the INO inside a folder named STSMN_V381_GPIO39. Set unique private WIFI_AP_PASSWORD and STSMN_API_TOKEN values before compiling. Use ESP32 Dev Module, OneWire 2.3.8 and DallasTemperature 3.11.0. Keep the configured sketch private.

## Previous release — Android 1.4.0 and ESP32 V37.3

**[Download signed Android APK](https://github.com/ffareedabbasi47-hub/Transformer-/releases/download/v1.4.0/STSMN-1.4.0.apk)** · [Full Arduino sketch](ESP32/STSMN_V373/STSMN_V373.ino) · [Release files](https://github.com/ffareedabbasi47-hub/Transformer-/releases/tag/v1.4.0) · [Android source](Android/)

The previous V37.3 requires a manual **Start** after startup, sensor loss or a cleared emergency. The app sends Start only when live readings indicate readiness. Relay contact position is not measured.

Save STSMN_V373.ino in a folder named STSMN_V373. Set distinct private WIFI_AP_PASSWORD and STSMN_API_TOKEN values, then enter the same API token in the app. Install OneWire 2.3.8 and DallasTemperature 3.11.0. Select ESP32 Dev Module. Keep your configured sketch private.

This DC demo uses an ACS712 30 A on GPIO34, a 10 kΩ / 20.02 kΩ divider, a measured 4.65 V sensor supply and DS18B20 on GPIO4. Verify calibration with the motor supply disconnected. The 0.10 A warning and 0.15 A trip thresholds are demo settings. Physical motor operation and the ADC discrepancy remain unverified.

## Previous release — V37.1 firmware and Android 1.3.0

- **[V37 full code in one .ino file](ESP32/STSMN_V37/STSMN_V37.ino)** · [Download raw sketch](https://raw.githubusercontent.com/ffareedabbasi47-hub/Transformer-/main/ESP32/STSMN_V37/STSMN_V37.ino)
- [Modular sketch folder and setup](ESP32/STSMN_V37_1/) · [Download firmware ZIP](https://github.com/ffareedabbasi47-hub/Transformer-/releases/download/v1.3.0/STSMN_V37_1.zip)
- [Download signed release APK](https://github.com/ffareedabbasi47-hub/Transformer-/releases/download/v1.3.0/STSMN-1.3.0.apk) · [Android source](Android/) · [Validation](docs/STSMN_V37_VALIDATION.md)

Both previous options contain V37.1. The standalone sketch includes all project code. The modular entry point loads controller.h and requires its folder. Choose one version. Use V38.1 with Android 1.7.0. The relay is on GPIO21, unchanged from V36.

### 1. Android
Install the release APK on Android 7 or later. A previous debug build may have a different signing certificate. Back up settings and history before replacing any installation. Keep the signing key for future updates. The repository contains no signing key.

To build from source, use JDK 17, Gradle 8.10.2 and Android SDK 35. From Android run `gradle testDebugUnitTest assembleDebug`. Release builds use the signing environment variables in app/build.gradle.kts.

### 2. ESP32
For one file, save STSMN_V37.ino in a folder named STSMN_V37. Set WIFI_AP_PASSWORD and STSMN_API_TOKEN near the top to distinct private values. Install OneWire and DallasTemperature and use ESP32 Dev Module. Do not publish your configured copy.

For the modular version, extract the firmware ZIP. Inside STSMN_V37_1, run `python configure.py` once or follow the manual steps in the [firmware guide](ESP32/STSMN_V37_1/README.md). Keep private.h local. Open STSMN_V37_1.ino with the ESP32 Dev Module profile or run `pio run` in that folder. Use only an isolated low-voltage DC demo. No real transformer or mains connection.

### 3. Pair and verify
Join STSMN-TR001 using WIFI_AP_PASSWORD from private.h and keep the connection without internet. In the app choose Wi-Fi and 192.168.4.1. Save STSMN_API_TOKEN separately in Settings for device changes. Read individual channels in Sensor Data. Unavailable readings remain unknown. Check readiness and trip state on the dashboard. The relay display reports a command only. Physical contacts are unverified.

### 4. GPIO reference
See [settings.h](ESP32/STSMN_V37_1/settings.h) for the complete pin map. Sensor inputs use GPIO4 (temperature), 34 (current), 35 (voltage), 32 (smoke), 33 (demo liquid level), 25 and 36 (digital and analog flame). No wiring changes were made for this release.

## Realtime fleet (v1.2.0)
See `docs/REALTIME.md`. Many transformers, each with its own ID/token, live on one map, emergency notifications.

## Live Map (v1.1.0)
One transformer on an Uttar Pradesh map. Setup, internet/tile note and test status: `docs/MAP_SETUP.md`.

## Security
See `docs/SECURITY_AUDIT.md` (checklist, what was fixed, what is still open).

## Map tab: one Earth
One screen, nothing to choose. It opens on a native 3D Earth (real Esri satellite imagery wrapped on a sphere and drawn by the app itself, no WebView or WebGL) centred on India: drag to rotate, pinch or tap **Zoom in** to dive into the satellite map at that spot, tap a transformer marker to open it directly. 🌍 on the left edge returns to the globe, 📋 opens the list of every transformer. The globe picture (about 1.5 MB) is downloaded once on first start and then cached, so it needs internet only the first time. The flat map offers **Satellite / Streets** and **Show all**; before showing pictures the app checks which servers (Esri, OpenStreetMap) this phone can reach. Tap a transformer for live telemetry and **Open Street View** (Google Maps app, no API key).

### Manual phone checklist for the 3D Map
1. Map tab opens on the satellite Earth over India (or the native satellite map if 3D cannot draw on the phone).
2. Zoom in/out anywhere, tap Show all, Streets/Satellite, Tilt 3D, and the 📋 list button.
3. Tap a transformer marker to view live telemetry; tap Open Street View.
4. Switch to another tab and back; send the app to background and back.
5. Turn mobile data off: a "No internet" notice appears; Home/History/Health keep working.
