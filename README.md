# BCA182 Smart Baby Monitoring System

An educational RT-Spark sensor-monitoring project with a local FastAPI and
SQLite backend, an Android dashboard, and a laptop-side cry-inference
prototype. It is not a medical device or certified safety-monitoring system.

## System overview

```text
RT-Spark sensors and microphone
       | periodic telemetry and event messages over trusted Wi-Fi
       v
FastAPI on the laptop <------ Android dashboard (Realme 8i)
       ^                         status, history, development score
       |
Laptop CNN runner <--- bounded WAV capture over USB serial
```

- **RT-Spark/Spark-1:** STM32F407ZGT6, STM32Cube HAL and FreeRTOS. The board
  reads AHT21 temperature/humidity, AP3216C light/proximity, ICM-20608 board
  tilt/movement, ES8388 microphone audio and RW007 Wi-Fi. Telemetry snapshots
  are sent by the network task every 30 seconds. The existing four-field
  `POST /events` format remains supported.
- **FastAPI backend:** accepts events and sensor telemetry, stores records in
  SQLite, and provides `/status` and paginated `/events` APIs. A separate
  development-only API stores laptop cry scores and model metadata; it does
  not create production alerts.
- **Android app:** Kotlin and Jetpack Compose dashboard. It polls the backend
  every 10 seconds while visible and shows device readings/freshness, recent
  events, connection errors and the latest development cry result.
- **Laptop inference:** the frozen Step 2A CNN processes a validated two-second
  mono 16 kHz PCM16 WAV captured from the board. The runner sends scores and a
  WAV hash to FastAPI; it does not upload audio.

## Prerequisites

- Windows PowerShell, Python 3.14, PlatformIO Core, and the PlatformIO STM32
  packages listed in `platformio.ini`.
- Android Studio with the project JDK and Android SDK configured. A Realme 8i
  or another Android device is needed for physical installation.
- The RT-Spark and laptop on the same trusted private Wi-Fi network for live
  telemetry. The phone must be on that network too.
- Cry inference additionally requires the frozen project artifacts in the
  ignored local `data/ml/step2a/` directory. Model artifacts are not included
  in this repository and must be provided through an approved project source.
  Do not generate or tune replacements for this prototype.

## Start the backend

From the repository root, create the backend environment, install dependencies,
and start the service:

```powershell
py -3.14 -m venv backend\.venv
backend\.venv\Scripts\python.exe -m pip install -r backend\requirements.txt
$env:BACKEND_DATABASE_PATH = Join-Path $env:LOCALAPPDATA 'RTSparkBabyMonitor\events.sqlite3'
backend\.venv\Scripts\python.exe -m uvicorn backend.main:app --host 127.0.0.1 --port 8000
```

The database is created under the current Windows user's LocalAppData and is
kept outside Git. The service accepts:

- `POST /events` for the existing STM32 event contract.
- `POST /telemetry` for bounded periodic device snapshots.
- `GET /status` and `GET /events` for the dashboard.
- `POST /development/cry-results` and
  `GET /development/cry-results/latest?device_id=...` for development-only
  model output.

## Network setup for the board and phone

For laptop-only backend testing, the `127.0.0.1` bind above is sufficient. For
the RT-Spark or phone to connect, bind to the laptop's private-network
interface and restrict Windows Firewall port 8000 to the **Private** profile.
Stop the loopback-only server first, then restart it with:

```powershell
backend\.venv\Scripts\python.exe -m uvicorn backend.main:app --host 0.0.0.0 --port 8000
```

Use the laptop's private IPv4 address in Android Settings and in the board's
local network configuration. Keep port 8000. The current backend and firmware
transport use unauthenticated plain HTTP; do not expose this service to public
networks.

For a clean firmware checkout, create local ignored configuration files only
when they do not already exist:

```powershell
if (-not (Test-Path include\wifi_credentials.h)) {
  Copy-Item include\wifi_credentials.example.h include\wifi_credentials.h
}
if (-not (Test-Path include\network_event_config.h)) {
  Copy-Item include\network_event_config.example.h include\network_event_config.h
}
```

Enter the 2.4 GHz Wi-Fi credentials locally and change
`RW007_JOIN_ENABLE` to `1` in `include/wifi_credentials.h`. In
`include/network_event_config.h`, set `NETWORK_EVENT_ENABLED` to `1`, the
laptop's private address as `NETWORK_EVENT_BACKEND_IPV4`, port `8000`, and a
stable `NETWORK_TELEMETRY_DEVICE_ID` such as `rtspark-01`. These files are
ignored by Git; never commit them. Build the opt-in telemetry profile with:

```powershell
pio run -e rt_spark_phase6_telemetry
```

This builds the image only. Flashing is a separate manual hardware action.
Telemetry is sent every 30 seconds. Board boot identity changes on restart.

For bounded audio capture, create the local CNN environment and install its
pinned Python dependencies:

```powershell
py -3.14 -m venv .venv-cnn
.\.venv-cnn\Scripts\python.exe -m pip install -r ml\requirements-cnn.txt
```

Build `rt_spark_phase6_wav_diag` and flash it manually when approved. Close
PlatformIO Monitor, start the receiver, then use the existing PC4 hold-to-capture
workflow:

```powershell
.\.venv-cnn\Scripts\python.exe tools\capture_wav.py --port COM5 --baud 921600 --label practice
```

The receiver prints the saved WAV path; use that path with the inference
command below. Change `COM5` if Windows assigned another serial port. After
capture, manually restore the telemetry-enabled firmware to resume periodic
dashboard updates.

## Build and install the Android debug app

Open the `mobile/` directory in Android Studio, allow Gradle sync, select the
`app` debug configuration, and run it on the connected phone. Or build from the
repository root:

```powershell
.\mobile\gradlew.bat :app:testDebugUnitTest :app:assembleDebug
```

With Android SDK Platform Tools available, install the debug APK over USB:

```powershell
adb install -r mobile\app\build\outputs\apk\debug\app-debug.apk
```

In the app's Settings, enter the laptop's private IPv4 address, port `8000`,
and the same configured device ID. Debug builds permit local HTTP; release
builds deny cleartext HTTP. Do not use the unauthenticated service outside a
trusted private LAN.

## Development cry-inference prototype

The RT-Spark audio capture workflow saves a bounded WAV to the laptop. With the
backend running and approved frozen artifacts present, run:

```powershell
$wav = Read-Host 'Paste the validated capture path printed by the receiver'
.\.venv-cnn\Scripts\python.exe -m ml.run_board_cry_pipeline `
  --wav $wav `
  --backend-url http://127.0.0.1:8000 `
  --device-id rtspark-01 `
  --artifacts data\ml\step2a
```

The two-second WAV must be mono, 16 kHz and PCM16. The frozen model, saved
normalization, threshold, and adjacent-two-of-three confirmation rule are
unchanged. Only scores, prediction, model version, and the WAV hash are stored
in the backend; audio remains local. The UI and API label this result as
development-only.

Cry performance on board audio is not validated. In user-reported tests, one
crying-baby sample scored `0.057491299` and was classified `NON_CRY`. On a retry,
one window scored `0.999996901` (`CRY`), but the other two were `NON_CRY`, so the
confirmation rule's final result was also `NON_CRY`. These are observations,
not an independent accuracy evaluation. **Production cry alerts remain
disabled.**

## Tests and recorded build results

Run backend and CNN tests from the repository root:

```powershell
backend\.venv\Scripts\python.exe -m pytest backend\tests -q
.\.venv-cnn\Scripts\python.exe -m unittest discover -s ml\tests_cnn -v
```

Run Android tests and build the debug APK from the root:

```powershell
.\mobile\gradlew.bat :app:testDebugUnitTest :app:assembleDebug
```

Native firmware tests and the four firmware builds:

```powershell
pio test -e native
pio run -e rt_spark
pio run -e rt_spark_phase6
pio run -e rt_spark_phase6_wav_diag
pio run -e rt_spark_phase6_telemetry
```

Most recently recorded software results: backend **44/44**, CNN **86/86**,
Android **4/4**. The native suite previously passed **222/222**; its latest
rerun in this workspace was blocked by local PlatformIO permissions before
tests executed. All four firmware builds passed:

| Environment | RAM | Flash |
|---|---:|---:|
| `rt_spark` | 36,828 B | 33,424 B |
| `rt_spark_phase6` | 63,072 B | 94,892 B |
| `rt_spark_phase6_wav_diag` | 64,736 B | 97,904 B |
| `rt_spark_phase6_telemetry` | 64,032 B | 96,676 B |

The user has reported successful telemetry, Wi-Fi recovery, reboot/boot-ID
tracking, backend persistence, and Realme 8i dashboard states. Cry-result
display and model misses were also reported; no independent cry-accuracy test
has been performed. See [docs/PROGRESS.md](docs/PROGRESS.md) for evidence and
remaining checks, and [docs/hardware-facts.md](docs/hardware-facts.md) for the
schematic-grounded board details.

## Demo video

[Watch the project demo](https://drive.google.com/file/d/1jvqo6Kyia7goxsy22BnZpYcOhxvg4w5U/view?usp=drivesdk)