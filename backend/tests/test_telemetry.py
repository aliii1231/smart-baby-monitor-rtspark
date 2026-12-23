import sqlite3
from datetime import datetime, timedelta, timezone

from fastapi.testclient import TestClient

from backend.db import EventDatabase
from backend.main import create_app


SNAPSHOT = {
    'schema_version': 1, 'device_id': 'board_1', 'boot_id': '0123456789abcdef0123456789abcdef',
    'sequence': 1, 'uptime_ms': 30000, 'temperature_x100': 2315,
    'humidity_x100': 4560, 'environment_age_ms': 500, 'environment_status': 0,
    'lux_x100': 8035, 'proximity_raw': 107, 'light_age_ms': 200, 'light_status': 0,
    'tilt_cdeg': 752, 'moving': False, 'motion_age_ms': 100, 'motion_status': 0,
    'wifi_state': 4, 'network_state': 3, 'audio_state': 1, 'fault_mask': 0,
}


def test_storage_duplicate_restart_and_conflict(tmp_path):
    path = tmp_path / 'db.sqlite'
    with TestClient(create_app(EventDatabase(path))) as client:
        assert client.post('/telemetry', json=SNAPSHOT).status_code == 204
        assert client.post('/telemetry', json=SNAPSHOT).status_code == 204
        assert client.post('/telemetry', json={**SNAPSHOT, 'humidity_x100': 2}).status_code == 409
        assert client.get('/status').json()['freshness_state'] == 'online'
    with TestClient(create_app(EventDatabase(path))) as client:
        assert client.get('/status').json()['telemetry']['payload'] == SNAPSHOT
    with sqlite3.connect(path) as db:
        assert db.execute('select count(*) from telemetry').fetchone()[0] == 1


def test_freshness_and_invalid_input(tmp_path):
    path = tmp_path / 'db.sqlite'
    with TestClient(create_app(EventDatabase(path))) as client:
        assert client.get('/status').json()['freshness_state'] == 'unknown'
        assert client.post('/telemetry', json={**SNAPSHOT, 'moving': 1}).status_code == 422
        assert client.post('/telemetry', content=b' ' * 1025, headers={'content-type': 'application/json'}).status_code == 413
        assert client.post('/telemetry', json=SNAPSHOT).status_code == 204
        for seconds, expected in [(100, 'stale'), (190, 'offline')]:
            stamp = (datetime.now(timezone.utc) - timedelta(seconds=seconds)).isoformat()
            with sqlite3.connect(path) as db:
                db.execute('update telemetry set received_at_utc=?', (stamp,))
            assert client.get('/status').json()['freshness_state'] == expected


def test_storage_failure_returns_503(tmp_path, monkeypatch):
    db = EventDatabase(tmp_path / 'db.sqlite')
    def fail(_payload):
        raise sqlite3.OperationalError('unavailable')
    monkeypatch.setattr(db, 'store_telemetry', fail)
    with TestClient(create_app(db)) as client:
        assert client.post('/telemetry', json=SNAPSHOT).status_code == 503


def test_reboot_and_devices_keep_separate_records(tmp_path):
    path = tmp_path / 'db.sqlite'
    with TestClient(create_app(EventDatabase(path))) as client:
        assert client.post('/telemetry', json=SNAPSHOT).status_code == 204
        reboot = {**SNAPSHOT, 'boot_id': 'f' * 32, 'sequence': 1}
        assert client.post('/telemetry', json=reboot).status_code == 204
        other = {**SNAPSHOT, 'device_id': 'board_2'}
        assert client.post('/telemetry', json=other).status_code == 204
        assert client.get('/status', params={'device_id': 'board_1'}).json()['telemetry']['payload'] == reboot
        assert client.get('/status', params={'device_id': 'board_2'}).json()['telemetry']['payload'] == other
        assert client.get('/status', params={'device_id': 'missing'}).json()['freshness_state'] == 'unknown'
    with sqlite3.connect(path) as db:
        assert db.execute('select count(*) from telemetry').fetchone()[0] == 3


def test_invalid_sensor_cannot_report_value(tmp_path):
    with TestClient(create_app(EventDatabase(tmp_path / 'db.sqlite'))) as client:
        assert client.post('/telemetry', json={**SNAPSHOT, 'environment_status': 1}).status_code == 422
        faulty = {**SNAPSHOT, 'environment_status': 1, 'temperature_x100': None, 'humidity_x100': None}
        assert client.post('/telemetry', json=faulty).status_code == 204
