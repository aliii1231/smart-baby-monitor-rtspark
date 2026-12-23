from __future__ import annotations

import json
import sqlite3
from pathlib import Path

import pytest
from fastapi.testclient import TestClient

from backend.db import EventDatabase
from backend.main import MAX_REQUEST_BYTES, create_app


VALID_EVENT = {
    "sequence": 23,
    "timestamp_ticks": 1000,
    "type": 6,
    "value": 4,
}


def make_client(database_path: Path) -> TestClient:
    return TestClient(create_app(EventDatabase(database_path)))


def event_count(database_path: Path) -> int:
    with sqlite3.connect(database_path) as connection:
        return connection.execute("SELECT COUNT(*) FROM events").fetchone()[0]


def post_json(client: TestClient, payload: object) -> object:
    return client.post(
        "/events",
        content=json.dumps(payload),
        headers={"Content-Type": "application/json"},
    )


def test_successful_event_is_stored(tmp_path: Path) -> None:
    database_path = tmp_path / "events.sqlite3"
    with make_client(database_path) as client:
        response = post_json(client, VALID_EVENT)

    assert response.status_code == 204
    with sqlite3.connect(database_path) as connection:
        row = connection.execute(
            "SELECT sequence, timestamp_ticks, type, value FROM events"
        ).fetchone()
    assert row == (23, 1000, 6, 4)


def test_duplicate_delivery_is_idempotent(tmp_path: Path) -> None:
    database_path = tmp_path / "events.sqlite3"
    with make_client(database_path) as client:
        first_response = post_json(client, VALID_EVENT)
        duplicate_response = post_json(client, VALID_EVENT)

    assert first_response.status_code == 204
    assert duplicate_response.status_code == 204
    assert event_count(database_path) == 1


def test_reused_sequence_with_different_payload_is_stored(tmp_path: Path) -> None:
    database_path = tmp_path / "events.sqlite3"
    restarted_board_event = {**VALID_EVENT, "timestamp_ticks": 0, "value": 5}
    with make_client(database_path) as client:
        first_response = post_json(client, VALID_EVENT)
        second_response = post_json(client, restarted_board_event)

    assert first_response.status_code == 204
    assert second_response.status_code == 204
    assert event_count(database_path) == 2


@pytest.mark.parametrize(
    "payload",
    [
        {"sequence": 23, "timestamp_ticks": 1000, "type": 6},
        {**VALID_EVENT, "unexpected": 9},
        {**VALID_EVENT, "sequence": "23"},
        {**VALID_EVENT, "sequence": True},
        {**VALID_EVENT, "sequence": -1},
        {**VALID_EVENT, "timestamp_ticks": 4_294_967_296},
        {**VALID_EVENT, "type": 0},
        {**VALID_EVENT, "value": 2_147_483_648},
        [],
    ],
)
def test_invalid_payload_is_rejected_without_storage(
    tmp_path: Path, payload: object,
) -> None:
    database_path = tmp_path / "events.sqlite3"
    with make_client(database_path) as client:
        response = post_json(client, payload)

    assert response.status_code == 422
    assert event_count(database_path) == 0


def test_malformed_json_is_rejected(tmp_path: Path) -> None:
    database_path = tmp_path / "events.sqlite3"
    with make_client(database_path) as client:
        response = client.post(
            "/events",
            content=b'{"sequence":',
            headers={"Content-Type": "application/json"},
        )

    assert response.status_code == 422
    assert event_count(database_path) == 0


def test_oversized_payload_is_rejected(tmp_path: Path) -> None:
    database_path = tmp_path / "events.sqlite3"
    oversized_body = b" " * (MAX_REQUEST_BYTES + 1)
    with make_client(database_path) as client:
        response = client.post(
            "/events",
            content=oversized_body,
            headers={"Content-Type": "application/json"},
        )

    assert response.status_code == 413
    assert event_count(database_path) == 0


def test_non_json_content_type_is_rejected(tmp_path: Path) -> None:
    database_path = tmp_path / "events.sqlite3"
    with make_client(database_path) as client:
        response = client.post(
            "/events",
            content=json.dumps(VALID_EVENT),
            headers={"Content-Type": "text/plain"},
        )

    assert response.status_code == 415
    assert event_count(database_path) == 0


def test_event_persists_after_backend_restart(tmp_path: Path) -> None:
    database_path = tmp_path / "events.sqlite3"
    with make_client(database_path) as first_client:
        first_response = post_json(first_client, VALID_EVENT)
    with make_client(database_path) as restarted_client:
        duplicate_response = post_json(restarted_client, VALID_EVENT)

    assert first_response.status_code == 204
    assert duplicate_response.status_code == 204
    assert event_count(database_path) == 1


def test_event_history_is_chronological_and_bounded(tmp_path: Path) -> None:
    database_path = tmp_path / "events.sqlite3"
    with make_client(database_path) as client:
        for sequence in (12, 10, 11):
            response = post_json(
                client,
                {**VALID_EVENT, "sequence": sequence, "timestamp_ticks": sequence},
            )
            assert response.status_code == 204

        with sqlite3.connect(database_path) as connection:
            for sequence, received_at in (
                (10, "2026-01-01T00:00:00.000Z"),
                (11, "2026-01-01T00:00:01.000Z"),
                (12, "2026-01-01T00:00:02.000Z"),
            ):
                connection.execute(
                    "UPDATE events SET received_at_utc = ? WHERE sequence = ?",
                    (received_at, sequence),
                )

        response = client.get("/events", params={"limit": 2, "offset": 1})

    assert response.status_code == 200
    result = response.json()
    assert result["total"] == 3
    assert result["limit"] == 2
    assert result["offset"] == 1
    assert [event["sequence"] for event in result["events"]] == [11, 12]
    assert [event["acknowledged_at_utc"] for event in result["events"]] == [None, None]


def test_event_history_pagination_is_bounded(tmp_path: Path) -> None:
    database_path = tmp_path / "events.sqlite3"
    with make_client(database_path) as client:
        too_many = client.get("/events", params={"limit": 101})
        excessive_offset = client.get("/events", params={"offset": 100_001})

    assert too_many.status_code == 422
    assert excessive_offset.status_code == 422


def test_legacy_status_event_cannot_be_acknowledged(tmp_path: Path) -> None:
    database_path = tmp_path / "events.sqlite3"
    with make_client(database_path) as client:
        stored = post_json(client, VALID_EVENT)
        assert stored.status_code == 204
        event_id = client.get("/events").json()["events"][0]["id"]
        first_ack = client.post(f"/events/{event_id}/ack")

    with make_client(database_path) as restarted_client:
        history = restarted_client.get("/events").json()
        repeated_ack = restarted_client.post(f"/events/{event_id}/ack")

    assert first_ack.status_code == 409
    assert history["events"][0]["acknowledged_at_utc"] is None
    assert repeated_ack.status_code == 409


def test_acknowledgement_returns_not_found_for_unknown_event(tmp_path: Path) -> None:
    database_path = tmp_path / "events.sqlite3"
    with make_client(database_path) as client:
        response = client.post("/events/1/ack")

    assert response.status_code == 404


def test_status_returns_latest_events_without_calling_silence_offline(
    tmp_path: Path,
) -> None:
    database_path = tmp_path / "events.sqlite3"
    with make_client(database_path) as client:
        for event in (
            {"sequence": 1, "timestamp_ticks": 100, "type": 1, "value": 2},
            {"sequence": 2, "timestamp_ticks": 200, "type": 6, "value": 3},
            {"sequence": 3, "timestamp_ticks": 300, "type": 1, "value": 4},
        ):
            assert post_json(client, event).status_code == 204

        response = client.get("/status")

    assert response.status_code == 200
    status = response.json()
    assert status["device_id"] is None
    assert status["latest_event"]["sequence"] == 3
    assert status["last_seen_at"] == status["latest_event"]["received_at_utc"]
    assert status["freshness_state"] == "unknown"
    assert status["stale"] is None
    assert status["offline"] is None
    assert {entry["type"]: entry["event"]["value"]
            for entry in status["latest_events_by_type"]} == {1: 4, 6: 3}


def test_old_event_does_not_make_device_stale_or_offline(tmp_path: Path) -> None:
    database_path = tmp_path / "events.sqlite3"
    with make_client(database_path) as client:
        assert post_json(client, VALID_EVENT).status_code == 204
        with sqlite3.connect(database_path) as connection:
            connection.execute(
                "UPDATE events SET received_at_utc = ? WHERE sequence = ?",
                ("2000-01-01T00:00:00.000Z", VALID_EVENT["sequence"]),
            )

        response = client.get("/status")

    assert response.status_code == 200
    status = response.json()
    assert status["last_seen_at"] == "2000-01-01T00:00:00.000Z"
    assert status["freshness_state"] == "unknown"
    assert status["stale"] is None
    assert status["offline"] is None


def test_empty_status_reports_no_last_seen_and_unknown_freshness(
    tmp_path: Path,
) -> None:
    database_path = tmp_path / "events.sqlite3"
    with make_client(database_path) as client:
        response = client.get("/status")

    assert response.status_code == 200
    status = response.json()
    assert status["latest_event"] is None
    assert status["latest_events_by_type"] == []
    assert status["last_seen_at"] is None
    assert status["freshness_state"] == "unknown"
    assert status["stale"] is None
    assert status["offline"] is None


def test_startup_migrates_milestone_one_database_without_losing_event(
    tmp_path: Path,
) -> None:
    database_path = tmp_path / "events.sqlite3"
    with sqlite3.connect(database_path) as connection:
        connection.execute(
            """
            CREATE TABLE events (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                sequence INTEGER NOT NULL,
                timestamp_ticks INTEGER NOT NULL,
                type INTEGER NOT NULL,
                value INTEGER NOT NULL,
                received_at_utc TEXT NOT NULL
            )
            """
        )
        connection.execute(
            """
            INSERT INTO events (sequence, timestamp_ticks, type, value, received_at_utc)
            VALUES (?, ?, ?, ?, ?)
            """,
            (23, 1000, 6, 4, "2026-12-22T01:56:24.859Z"),
        )

    with make_client(database_path) as client:
        response = client.get("/events")

    assert response.status_code == 200
    events = response.json()["events"]
    assert len(events) == 1
    assert events[0]["sequence"] == 23
    assert events[0]["acknowledged_at_utc"] is None


@pytest.mark.parametrize(
    ("method_name", "request_method", "path"),
    [
        ("list_events", "get", "/events"),
        ("status_snapshot", "get", "/status"),
        ("get_event", "post", "/events/1/ack"),
    ],
)
def test_monitoring_api_database_failures_return_retryable_errors(
    tmp_path: Path,
    monkeypatch: pytest.MonkeyPatch,
    method_name: str,
    request_method: str,
    path: str,
) -> None:
    database = EventDatabase(tmp_path / "events.sqlite3")
    if method_name == "get_event":
        database.initialize()
        database.store_event(
            sequence=VALID_EVENT["sequence"],
            timestamp_ticks=VALID_EVENT["timestamp_ticks"],
            event_type=VALID_EVENT["type"],
            value=VALID_EVENT["value"],
        )

    def fail_database_operation(*_args: object, **_kwargs: object) -> None:
        raise sqlite3.OperationalError("database is unavailable")

    monkeypatch.setattr(database, method_name, fail_database_operation)
    with TestClient(create_app(database)) as client:
        response = getattr(client, request_method)(path)

    assert response.status_code == 503
    assert response.headers["retry-after"] == "1"


def test_database_failure_returns_retryable_error(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch,
) -> None:
    database = EventDatabase(tmp_path / "events.sqlite3")

    def fail_to_store(**_event_fields: int) -> bool:
        raise sqlite3.OperationalError("database is unavailable")

    monkeypatch.setattr(database, "store_event", fail_to_store)
    with TestClient(create_app(database)) as client:
        response = post_json(client, VALID_EVENT)

    assert response.status_code == 503
    assert response.headers["retry-after"] == "1"
    assert response.json() == {"detail": "Event storage is temporarily unavailable"}
