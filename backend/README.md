# RT-Spark event backend

This local FastAPI service stores the current STM32 event JSON payload in SQLite.
`POST /events` accepts `sequence`, `timestamp_ticks`, `type`, and `value`.
Event types 1 through 6 match the current firmware. Exact repeated payloads
are acknowledged with HTTP 204 and stored once. A different payload with a
reused sequence is stored separately.

## Run locally on Windows

From the repository root in PowerShell:

```powershell
py -m venv backend\.venv
backend\.venv\Scripts\python.exe -m pip install -r backend\requirements.txt
$env:BACKEND_DATABASE_PATH = Join-Path $env:LOCALAPPDATA 'RTSparkBabyMonitor\events.sqlite3'
backend\.venv\Scripts\python.exe -m uvicorn backend.main:app --host 127.0.0.1 --port 8000
```

The service creates the database directory and schema at startup. Run the
automated backend tests from the repository root with:

```powershell
backend\.venv\Scripts\python.exe -m pytest backend\tests -q
```

To verify persistence after a restart, start the service and post a test event
from a second PowerShell window:

```powershell
$event = @{ sequence = 23; timestamp_ticks = 1000; type = 6; value = 4 } | ConvertTo-Json -Compress
Invoke-WebRequest -Method Post -Uri 'http://127.0.0.1:8000/events' -ContentType 'application/json' -Body $event
```

Stop the backend with Ctrl+C, then restart it with the same
`BACKEND_DATABASE_PATH`. Post the same event again and query SQLite:

```powershell
backend\.venv\Scripts\python.exe -c "import os, sqlite3; connection = sqlite3.connect(os.environ['BACKEND_DATABASE_PATH']); print(connection.execute('SELECT sequence, timestamp_ticks, type, value FROM events').fetchall()); connection.close()"
```

The row remains in the database after the process restarts. Posting the exact
same payload after restart returns 204 without adding a duplicate row.

## Monitoring APIs

`GET /events?limit=50&offset=0` returns events ordered by server receive time,
oldest first. `limit` is between 1 and 100, and `offset` is capped at 100,000.
Each record includes its database `id`, original STM32 fields, receive time,
and acknowledgement time.

`GET /status` returns event history summaries and the most recently received
telemetry snapshot. Use `?device_id=rtspark-01` to select a device. Freshness
is unknown until a snapshot arrives; then it is online below 90 seconds,
stale from 90 seconds, and offline from 180 seconds. Freshness measures
backend receipt, not proof that the board is powered off. Add the elapsed time
since `received_at_utc` to the snapshot's sensor ages when displaying them.

`POST /events/{id}/ack` returns 409 for existing legacy status events and 404
for an unknown ID. The current firmware does not produce validated alert
events; alert creation and acknowledgement require a future integration.

For example, after reading an event's `id` from `GET /events`:

```powershell
Invoke-RestMethod -Method Post -Uri 'http://127.0.0.1:8000/events/1/ack'
```

## Telemetry integration

The opt-in `rt_spark_phase6_telemetry` build sends a snapshot every 30 seconds
to `POST /telemetry`. Set `NETWORK_EVENT_ENABLED`, laptop IPv4, port 8000, and
a unique `NETWORK_TELEMETRY_DEVICE_ID` in the ignored local
`include/network_event_config.h`; do not overwrite an existing file. The boot
ID is generated using the MCU RNG. SQLite rejects conflicting reuse of a
device/boot/sequence tuple. A duplicate does not refresh the receive time.

Temperatures are Celsius x100, humidity percent x100, ambient light lux x100,
tilt centidegrees from +Z, and proximity is a raw sensor count. Moving is
board movement, not infant movement. Sensor status 0 is valid; 255 is unknown
or stale. Other status codes are the sensor record enums. Invalid readings
are null. Age fields are milliseconds at snapshot creation. Wi-Fi, network,
audio and fault values use the enums and bitmask in `include/display_status.h`
and `include/local_controls.h`. The telemetry profile requires hardware
validation, including heap and network task stack watermark measurements.

## Safety and delivery limits

The endpoint has no authentication, and the current STM32 client uses plain
HTTP. Keep the process bound to `127.0.0.1` for local development. Before
allowing other devices to reach it, add authenticated device identity and
request authorization, TLS, request-rate limits, host firewall rules, secure
secret storage, and deployment monitoring. Do not expose this development
service directly to the public Internet.

The current payload contains no device ID or boot ID. The database treats an
exact match of all four fields as a retry of an existing event. Sequence
numbers alone cannot identify an event reliably across board restarts. A
stable device ID and a new boot ID for each startup are required for reliable
deduplication across restarts.

## Development cry inference results

The laptop runner sends frozen Step 2A CNN scores and metadata to
`POST /development/cry-results`. It never uploads WAV/PCM audio. The endpoint
is deliberately separate from `/events`; it cannot create production alert
events. Payloads are bounded to 8 KiB, validated, and committed to an additive
SQLite table. Exact retries with the same result ID are idempotent; changed
content under that ID returns 409. `GET /development/cry-results/latest?device_id=rtspark-01`
returns the latest stored development result for the selected device.

The service is unauthenticated plain HTTP and must stay on a trusted private
LAN for classroom development. Do not expose it to public networks. The stored
record includes the max accepted window probability, frozen threshold, each
window score/decision, prediction, audio SHA-256 and model version; the audio
itself stays on the laptop.
