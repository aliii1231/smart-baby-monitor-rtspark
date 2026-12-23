"""SQLite storage for RT-Spark application events."""

from __future__ import annotations

import os
import sqlite3
from contextlib import closing
from pathlib import Path
from typing import Any


DEFAULT_BUSY_TIMEOUT_SECONDS = 5.0
EVENT_SELECT_COLUMNS = (
    "id, sequence, timestamp_ticks, type, value, received_at_utc, "
    "acknowledged_at_utc"
)


def default_database_path() -> Path:
    """Return a per-user data path so local database files stay out of Git."""
    local_app_data = os.environ.get("LOCALAPPDATA")
    if local_app_data:
        data_directory = Path(local_app_data) / "RTSparkBabyMonitor"
    else:
        data_home = os.environ.get("XDG_DATA_HOME")
        data_directory = (Path(data_home) if data_home
                          else Path.home() / ".local" / "share")
        data_directory /= "rt_spark_backend"
    return data_directory / "events.sqlite3"


def _event_record(row: sqlite3.Row) -> dict[str, Any]:
    return {column: row[column] for column in row.keys()}


class EventDatabase:
    """Store events and make an HTTP success possible only after commit."""

    def __init__(self, path: str | Path,
                 busy_timeout_seconds: float = DEFAULT_BUSY_TIMEOUT_SECONDS):
        self.path = Path(path)
        self.busy_timeout_seconds = busy_timeout_seconds

    def _connect(self) -> sqlite3.Connection:
        connection = sqlite3.connect(
            self.path,
            timeout=self.busy_timeout_seconds,
            isolation_level="DEFERRED",
        )
        connection.row_factory = sqlite3.Row
        connection.execute(
            f"PRAGMA busy_timeout = {int(self.busy_timeout_seconds * 1000)}"
        )
        return connection

    def initialize(self) -> None:
        self.path.parent.mkdir(parents=True, exist_ok=True)
        with closing(self._connect()) as connection:
            with connection:
                connection.execute("BEGIN IMMEDIATE")
                connection.execute("""CREATE TABLE IF NOT EXISTS telemetry (
                    id INTEGER PRIMARY KEY AUTOINCREMENT,
                    device_id TEXT NOT NULL, boot_id TEXT NOT NULL,
                    sequence INTEGER NOT NULL, payload TEXT NOT NULL,
                    received_at_utc TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%fZ', 'now')),
                    UNIQUE(device_id, boot_id, sequence))""")
                connection.execute("""CREATE TABLE IF NOT EXISTS development_cry_results (
                    id INTEGER PRIMARY KEY AUTOINCREMENT,
                    result_id TEXT NOT NULL UNIQUE,
                    device_id TEXT NOT NULL,
                    model_version TEXT NOT NULL,
                    audio_sha256 TEXT NOT NULL,
                    result_json TEXT NOT NULL,
                    received_at_utc TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%fZ', 'now'))
                )""")
                connection.execute("CREATE INDEX IF NOT EXISTS idx_development_cry_latest ON development_cry_results(device_id, id DESC)")
                connection.execute(
                    """
                    CREATE TABLE IF NOT EXISTS events (
                        id INTEGER PRIMARY KEY AUTOINCREMENT,
                        sequence INTEGER NOT NULL CHECK (sequence BETWEEN 0 AND 4294967295),
                        timestamp_ticks INTEGER NOT NULL CHECK (timestamp_ticks BETWEEN 0 AND 4294967295),
                        type INTEGER NOT NULL CHECK (type BETWEEN 1 AND 6),
                        value INTEGER NOT NULL CHECK (value BETWEEN -2147483648 AND 2147483647),
                        received_at_utc TEXT NOT NULL DEFAULT (
                            strftime('%Y-%m-%dT%H:%M:%fZ', 'now')
                        ),
                        acknowledged_at_utc TEXT,
                        UNIQUE (sequence, timestamp_ticks, type, value)
                    )
                    """
                )
                existing_columns = {
                    row["name"] for row in connection.execute("PRAGMA table_info(events)")
                }
                if "acknowledged_at_utc" not in existing_columns:
                    connection.execute(
                        "ALTER TABLE events ADD COLUMN acknowledged_at_utc TEXT"
                    )
                connection.execute(
                    """
                    CREATE INDEX IF NOT EXISTS idx_events_received_at
                    ON events (received_at_utc, id)
                    """
                )
                connection.execute(
                    """
                    CREATE INDEX IF NOT EXISTS idx_events_type_received_at
                    ON events (type, received_at_utc, id)
                    """
                )

    def store_event(self, sequence: int, timestamp_ticks: int,
                    event_type: int, value: int) -> bool:
        """Insert an event, returning false when the exact payload already exists.

        The return happens after the connection context commits. A database
        exception is allowed to propagate so the HTTP layer can return 503.
        """
        with closing(self._connect()) as connection:
            with connection:
                cursor = connection.execute(
                    """
                    INSERT INTO events (sequence, timestamp_ticks, type, value)
                    VALUES (?, ?, ?, ?)
                    ON CONFLICT (sequence, timestamp_ticks, type, value) DO NOTHING
                    """,
                    (sequence, timestamp_ticks, event_type, value),
                )
                inserted = cursor.rowcount == 1
        return inserted

    def store_telemetry(self, payload: dict) -> bool:
        import json
        encoded = json.dumps(payload, sort_keys=True, separators=(',', ':'))
        with closing(self._connect()) as connection:
            with connection:
                existing = connection.execute(
                    'SELECT payload FROM telemetry WHERE device_id=? AND boot_id=? AND sequence=?',
                    (payload['device_id'], payload['boot_id'], payload['sequence']),
                ).fetchone()
                if existing:
                    if existing['payload'] != encoded:
                        raise ValueError('Conflicting telemetry sequence')
                    return False
                connection.execute('INSERT INTO telemetry(device_id,boot_id,sequence,payload) VALUES (?,?,?,?)',
                                   (payload['device_id'], payload['boot_id'], payload['sequence'], encoded))
        return True

    def latest_telemetry(self, device_id: str | None = None) -> dict | None:
        import json
        with closing(self._connect()) as connection:
            row = connection.execute(
                'SELECT payload, received_at_utc FROM telemetry WHERE (? IS NULL OR device_id=?) ORDER BY id DESC LIMIT 1',
                (device_id, device_id)).fetchone()
            if row is None:
                return None
            return {'payload': json.loads(row['payload']), 'received_at_utc': row['received_at_utc']}

    def store_development_cry_result(self, payload: dict) -> dict:
        import json
        encoded = json.dumps(payload, sort_keys=True, separators=(',', ':'))
        with closing(self._connect()) as connection:
            with connection:
                connection.execute('BEGIN IMMEDIATE')
                existing = connection.execute(
                    'SELECT result_json FROM development_cry_results WHERE result_id=?',
                    (payload['result_id'],),
                ).fetchone()
                if existing is not None:
                    if existing['result_json'] != encoded:
                        raise ValueError('Conflicting development result ID')
                else:
                    connection.execute(
                        'INSERT INTO development_cry_results(result_id,device_id,model_version,audio_sha256,result_json) VALUES (?,?,?,?,?)',
                        (payload['result_id'], payload['device_id'], payload['model_version'], payload['audio_sha256'], encoded),
                    )
        return self.get_development_cry_result(payload['result_id'])

    def get_development_cry_result(self, result_id: str) -> dict | None:
        import json
        with closing(self._connect()) as connection:
            row = connection.execute(
                'SELECT result_json, received_at_utc FROM development_cry_results WHERE result_id=?',
                (result_id,),
            ).fetchone()
            return None if row is None else {**json.loads(row['result_json']), 'received_at_utc': row['received_at_utc']}

    def latest_development_cry_result(self, device_id: str) -> dict | None:
        import json
        with closing(self._connect()) as connection:
            row = connection.execute(
                'SELECT result_json, received_at_utc FROM development_cry_results WHERE device_id=? ORDER BY id DESC LIMIT 1',
                (device_id,),
            ).fetchone()
            return None if row is None else {**json.loads(row['result_json']), 'received_at_utc': row['received_at_utc']}

    def list_events(self, limit: int, offset: int) -> tuple[int, list[dict[str, Any]]]:
        """Return a stable chronological page and its total row count."""
        with closing(self._connect()) as connection:
            with connection:
                connection.execute("BEGIN")
                total = connection.execute(
                    "SELECT COUNT(*) FROM events"
                ).fetchone()[0]
                rows = connection.execute(
                    f"""
                    SELECT {EVENT_SELECT_COLUMNS}
                    FROM events
                    ORDER BY received_at_utc ASC, id ASC
                    LIMIT ? OFFSET ?
                    """,
                    (limit, offset),
                ).fetchall()
                events = [_event_record(row) for row in rows]
        return total, events

    def status_snapshot(self) -> tuple[dict[str, Any] | None, list[dict[str, Any]]]:
        """Return the latest received event and latest record for each type."""
        with closing(self._connect()) as connection:
            with connection:
                connection.execute("BEGIN")
                latest_row = connection.execute(
                    f"""
                    SELECT {EVENT_SELECT_COLUMNS}
                    FROM events
                    ORDER BY received_at_utc DESC, id DESC
                    LIMIT 1
                    """
                ).fetchone()
                latest_by_type_rows = connection.execute(
                    f"""
                    SELECT {EVENT_SELECT_COLUMNS}
                    FROM events AS event
                    WHERE event.id = (
                        SELECT candidate.id
                        FROM events AS candidate
                        WHERE candidate.type = event.type
                        ORDER BY candidate.received_at_utc DESC, candidate.id DESC
                        LIMIT 1
                    )
                    ORDER BY event.received_at_utc DESC, event.id DESC
                    """
                ).fetchall()
                latest_event = (_event_record(latest_row)
                                if latest_row is not None else None)
                latest_by_type = [
                    _event_record(row) for row in latest_by_type_rows
                ]
        return latest_event, latest_by_type

    def get_event(self, event_id: int) -> dict[str, Any] | None:
        """Fetch a legacy status event without changing its acknowledgement."""
        with closing(self._connect()) as connection:
            row = connection.execute(
                f"SELECT {EVENT_SELECT_COLUMNS} FROM events WHERE id = ?",
                (event_id,),
            ).fetchone()
            return _event_record(row) if row is not None else None

    def acknowledge_event(self, event_id: int) -> dict[str, Any] | None:
        """Persist the first acknowledgement timestamp and return the event."""
        with closing(self._connect()) as connection:
            with connection:
                connection.execute(
                    """
                    UPDATE events
                    SET acknowledged_at_utc = COALESCE(
                        acknowledged_at_utc,
                        strftime('%Y-%m-%dT%H:%M:%fZ', 'now')
                    )
                    WHERE id = ?
                    """,
                    (event_id,),
                )
                row = connection.execute(
                    f"SELECT {EVENT_SELECT_COLUMNS} FROM events WHERE id = ?",
                    (event_id,),
                ).fetchone()
                event = _event_record(row) if row is not None else None
        return event
