from __future__ import annotations

import json
import sqlite3
from pathlib import Path

import pytest
from fastapi.testclient import TestClient

from backend.db import EventDatabase
from backend.main import MAX_DEVELOPMENT_RESULT_BYTES, create_app


RESULT = {
    "result_id": "f4e69a7e-1bd8-4f80-a0d6-3548e22b2a10",
    "device_id": "rtspark-01",
    "model_version": "step2a-seed2026-epoch31-d795d101c32b",
    "audio_sha256": "a" * 64,
    "score": 0.71,
    "threshold": 0.2567673921585083,
    "window_scores": [0.71, 0.44, None],
    "window_decisions": ["CRY", "CRY", "NOT_SCORED"],
    "prediction": "CRY",
    "cry_event_confirmed": True,
    "development_only": True,
}


def client_for(path: Path) -> TestClient:
    return TestClient(create_app(EventDatabase(path)))


def post_result(client: TestClient, payload: object):
    return client.post("/development/cry-results", content=json.dumps(payload),
                       headers={"Content-Type": "application/json"})


def test_development_result_is_committed_and_latest_survives_database_restart(tmp_path: Path):
    database_path = tmp_path / "events.sqlite3"
    with client_for(database_path) as client:
        response = post_result(client, RESULT)
        latest = client.get("/development/cry-results/latest?device_id=rtspark-01")
    assert response.status_code == 201
    assert response.json()["result"]["model_version"] == RESULT["model_version"]
    assert latest.status_code == 200
    assert latest.json()["result"]["prediction"] == "CRY"
    with client_for(database_path) as restarted:
        persisted = restarted.get("/development/cry-results/latest?device_id=rtspark-01")
    assert persisted.json()["result"]["audio_sha256"] == "a" * 64


def test_exact_result_retry_is_idempotent_and_conflict_rejected(tmp_path: Path):
    with client_for(tmp_path / "events.sqlite3") as client:
        assert post_result(client, RESULT).status_code == 201
        assert post_result(client, RESULT).status_code == 201
        changed = {**RESULT, "score": 0.72}
        assert post_result(client, changed).status_code == 409
    with sqlite3.connect(tmp_path / "events.sqlite3") as connection:
        assert connection.execute("SELECT COUNT(*) FROM development_cry_results").fetchone()[0] == 1


@pytest.mark.parametrize("update", [
    {"extra": 1},
    {"score": 1.01},
    {"prediction": "CRY", "cry_event_confirmed": False},
    {"development_only": False},
    {"window_scores": [0.5]},
    {"audio_sha256": "not-a-hash"},
    {"result_id": "bad-id"},
])
def test_invalid_development_result_is_rejected(tmp_path: Path, update: dict):
    with client_for(tmp_path / "events.sqlite3") as client:
        response = post_result(client, {**RESULT, **update})
    assert response.status_code == 422


def test_development_result_request_size_is_bounded(tmp_path: Path):
    with client_for(tmp_path / "events.sqlite3") as client:
        response = client.post("/development/cry-results", content=b" " * (MAX_DEVELOPMENT_RESULT_BYTES + 1),
                               headers={"Content-Type": "application/json"})
    assert response.status_code == 413


def test_database_failure_returns_retryable_error(tmp_path: Path, monkeypatch: pytest.MonkeyPatch):
    database = EventDatabase(tmp_path / "events.sqlite3")
    def fail(_payload: dict):
        raise sqlite3.OperationalError("database unavailable")
    monkeypatch.setattr(database, "store_development_cry_result", fail)
    with TestClient(create_app(database)) as client:
        response = post_result(client, RESULT)
    assert response.status_code == 503
    assert response.headers["retry-after"] == "1"

