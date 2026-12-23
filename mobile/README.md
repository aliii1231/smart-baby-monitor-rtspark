# RT-Spark Monitor Android app

Kotlin and Jetpack Compose dashboard for the local FastAPI backend. Open this
directory in Android Studio and run the `app` debug configuration. Debug builds
allow HTTP for a trusted classroom LAN; release builds deny cleartext traffic.
The backend currently has no authentication or encryption, so do not expose it
to public networks.

Start FastAPI on the laptop with `--host 0.0.0.0 --port 8000`, allow port 8000
only on the private network, then enter the laptop's private IPv4 address,
`8000`, and the configured device ID in the app's Settings. The dashboard reads
`GET /status` and `GET /events`. It polls every 10 seconds while the dashboard
is visible. Telemetry trend charts, notifications, and real alert handling are
not part of this app version. Cry detection is shown as unavailable.

Build and test from PowerShell at the repository root:

```powershell
cd mobile
.\gradlew.bat testDebugUnitTest assembleDebug
```
