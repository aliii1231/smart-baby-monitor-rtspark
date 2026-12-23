"""Local FastAPI receiver for the existing RT-Spark HTTP event format.

Run bound to 127.0.0.1 for local development. This endpoint has no client
authentication and the STM32 sender uses plain HTTP. Before making it
reachable from another device or network, add authenticated device identity,
TLS, request-rate controls, host firewall rules, and a reviewed deployment
configuration. Do not expose it to the public Internet in its current form.
"""

from __future__ import annotations

import logging
import os
import sqlite3
from datetime import datetime, timezone
from contextlib import asynccontextmanager
from typing import Annotated, Literal

from fastapi import FastAPI, HTTPException, Path, Query, Request, Response
from pydantic import BaseModel, ConfigDict, Field, ValidationError, model_validator

from backend.db import EventDatabase, default_database_path


LOGGER = logging.getLogger("rt_spark_backend")
MAX_REQUEST_BYTES = 256
UINT32_MAX = 4_294_967_295
INT32_MIN = -2_147_483_648
INT32_MAX = 2_147_483_647
EVENT_TYPES = Literal[1, 2, 3, 4, 5, 6]
EVENT_TYPE_NAMES = {
    1: "aht21_status",
    2: "icm20608_status",
    3: "ap3216c_status",
    4: "audio_state",
    5: "audio_overrun",
    6: "wifi_state",
}
MAX_EVENTS_PAGE_SIZE = 100
MAX_EVENTS_OFFSET = 100_000
MAX_DEVELOPMENT_RESULT_BYTES = 8_192


class EventPayload(BaseModel):
    """The four fields emitted by the current STM32 event sender."""

    model_config = ConfigDict(strict=True, extra="forbid")

    sequence: Annotated[int, Field(ge=0, le=UINT32_MAX)]
    timestamp_ticks: Annotated[int, Field(ge=0, le=UINT32_MAX)]
    type: EVENT_TYPES
    value: Annotated[int, Field(ge=INT32_MIN, le=INT32_MAX)]


class TelemetryPayload(BaseModel):
    model_config = ConfigDict(strict=True, extra="forbid")
    schema_version: Literal[1]
    device_id: Annotated[str, Field(min_length=1, max_length=32, pattern=r'^[A-Za-z0-9_-]+$')]
    boot_id: Annotated[str, Field(pattern=r'^[0-9a-f]{32}$')]
    sequence: Annotated[int, Field(ge=0, le=UINT32_MAX)]
    uptime_ms: Annotated[int, Field(ge=0, le=UINT32_MAX)]
    temperature_x100: Annotated[int, Field(ge=-5000, le=15000)] | None
    humidity_x100: Annotated[int, Field(ge=0, le=10000)] | None
    environment_age_ms: Annotated[int, Field(ge=0, le=UINT32_MAX)] | None
    environment_status: Annotated[int, Field(ge=0, le=255)]
    lux_x100: Annotated[int, Field(ge=0, le=UINT32_MAX)] | None
    proximity_raw: Annotated[int, Field(ge=0, le=1023)] | None
    light_age_ms: Annotated[int, Field(ge=0, le=UINT32_MAX)] | None
    light_status: Annotated[int, Field(ge=0, le=255)]
    tilt_cdeg: Annotated[int, Field(ge=0, le=18000)] | None
    moving: bool | None
    motion_age_ms: Annotated[int, Field(ge=0, le=UINT32_MAX)] | None
    motion_status: Annotated[int, Field(ge=0, le=255)]
    wifi_state: Annotated[int, Field(ge=0, le=255)]
    network_state: Annotated[int, Field(ge=0, le=255)]
    audio_state: Annotated[int, Field(ge=0, le=255)]
    fault_mask: Annotated[int, Field(ge=0, le=UINT32_MAX)]

    @model_validator(mode='after')
    def validate_reading_groups(self):
        for status, age, readings in (
            (self.environment_status, self.environment_age_ms, (self.temperature_x100, self.humidity_x100)),
            (self.light_status, self.light_age_ms, (self.lux_x100, self.proximity_raw)),
            (self.motion_status, self.motion_age_ms, (self.tilt_cdeg, self.moving)),
        ):
            if status == 0:
                if age is None or any(value is None for value in readings):
                    raise ValueError('Valid sensor requires readings and age')
            elif any(value is not None for value in readings):
                raise ValueError('Invalid sensor must not report current readings')
        return self


class DevelopmentCryResultPayload(BaseModel):
    """Laptop inference output; explicitly not a production alert."""
    model_config = ConfigDict(strict=True, extra="forbid")
    result_id: Annotated[str, Field(pattern=r'^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$')]
    device_id: Annotated[str, Field(min_length=1, max_length=32, pattern=r'^[A-Za-z0-9_-]+$')]
    model_version: Annotated[str, Field(min_length=1, max_length=128)]
    audio_sha256: Annotated[str, Field(pattern=r'^[0-9a-f]{64}$')]
    score: Annotated[float, Field(ge=0.0, le=1.0, allow_inf_nan=False)]
    threshold: Annotated[float, Field(ge=0.0, le=1.0, allow_inf_nan=False)]
    window_scores: list[Annotated[float | None, Field(ge=0.0, le=1.0, allow_inf_nan=False)]] = Field(min_length=3, max_length=3)
    window_decisions: list[Literal['CRY', 'NON_CRY', 'NOT_SCORED']] = Field(min_length=3, max_length=3)
    prediction: Literal['CRY', 'NON_CRY']
    cry_event_confirmed: bool
    development_only: Literal[True]

    @model_validator(mode='after')
    def prediction_matches_confirmation(self):
        if self.cry_event_confirmed != (self.prediction == 'CRY'):
            raise ValueError('prediction must match the frozen confirmation result')
        return self


def _database_from_environment() -> EventDatabase:
    configured_path = os.environ.get("BACKEND_DATABASE_PATH")
    return EventDatabase(configured_path or default_database_path())


def create_app(database: EventDatabase | None = None) -> FastAPI:
    event_database = database or _database_from_environment()

    @asynccontextmanager
    async def lifespan(_app: FastAPI):
        event_database.initialize()
        yield

    app = FastAPI(
        title="RT-Spark event backend",
        version="1.0.0",
        lifespan=lifespan,
    )

    @app.post('/telemetry', status_code=204, response_class=Response)
    async def receive_telemetry(request: Request) -> Response:
        if request.headers.get('content-type', '').split(';', 1)[0].strip().lower() != 'application/json':
            raise HTTPException(status_code=415, detail='Content-Type must be application/json')
        data = bytearray()
        async for part in request.stream():
            if len(data) + len(part) > 1024:
                raise HTTPException(status_code=413, detail='Request body is too large')
            data.extend(part)
        try:
            payload = TelemetryPayload.model_validate_json(bytes(data), strict=True)
        except ValidationError:
            raise HTTPException(status_code=422, detail='Invalid telemetry payload') from None
        try:
            event_database.store_telemetry(payload.model_dump())
        except ValueError:
            raise HTTPException(status_code=409, detail='Conflicting telemetry sequence') from None
        except sqlite3.Error:
            LOGGER.exception('Could not commit telemetry')
            raise HTTPException(status_code=503, detail='Telemetry storage unavailable', headers={'Retry-After': '1'}) from None
        return Response(status_code=204)

    @app.post('/development/cry-results', status_code=201)
    async def receive_development_cry_result(request: Request) -> dict:
        if request.headers.get('content-type', '').split(';', 1)[0].strip().lower() != 'application/json':
            raise HTTPException(status_code=415, detail='Content-Type must be application/json')
        data = bytearray()
        async for part in request.stream():
            if len(data) + len(part) > MAX_DEVELOPMENT_RESULT_BYTES:
                raise HTTPException(status_code=413, detail='Request body is too large')
            data.extend(part)
        try:
            payload = DevelopmentCryResultPayload.model_validate_json(bytes(data), strict=True)
        except ValidationError:
            raise HTTPException(status_code=422, detail='Invalid development cry result') from None
        try:
            saved = event_database.store_development_cry_result(payload.model_dump())
        except ValueError:
            raise HTTPException(status_code=409, detail='Conflicting development result ID') from None
        except sqlite3.Error:
            LOGGER.exception('Could not commit development cry result')
            raise HTTPException(status_code=503, detail='Development result storage unavailable', headers={'Retry-After': '1'}) from None
        return {'result': saved}

    @app.get('/development/cry-results/latest')
    def get_latest_development_cry_result(
        device_id: Annotated[str, Query(min_length=1, max_length=32, pattern=r'^[A-Za-z0-9_-]+$')],
    ) -> dict:
        try:
            result = event_database.latest_development_cry_result(device_id)
        except sqlite3.Error:
            LOGGER.exception('Could not read development cry result')
            raise HTTPException(status_code=503, detail='Development result storage unavailable', headers={'Retry-After': '1'}) from None
        return {'result': result}

    @app.post("/events", status_code=204, response_class=Response)
    async def receive_event(request: Request) -> Response:
        content_type = request.headers.get("content-type", "")
        if content_type.split(";", maxsplit=1)[0].strip().lower() != "application/json":
            raise HTTPException(status_code=415, detail="Content-Type must be application/json")

        content_length = request.headers.get("content-length")
        advertised_length: int | None = None
        if content_length is not None:
            try:
                advertised_length = int(content_length)
            except ValueError as error:
                raise HTTPException(status_code=400, detail="Invalid Content-Length") from error
            if advertised_length < 0:
                raise HTTPException(status_code=400, detail="Invalid Content-Length")
            if advertised_length > MAX_REQUEST_BYTES:
                raise HTTPException(status_code=413, detail="Request body is too large")

        body_parts: list[bytes] = []
        body_length = 0
        async for body_part in request.stream():
            body_length += len(body_part)
            if body_length > MAX_REQUEST_BYTES:
                raise HTTPException(status_code=413, detail="Request body is too large")
            body_parts.append(body_part)

        if advertised_length is not None and advertised_length != body_length:
            raise HTTPException(status_code=400, detail="Content-Length does not match request body")

        try:
            event = EventPayload.model_validate_json(b"".join(body_parts), strict=True)
        except ValidationError as error:
            raise HTTPException(status_code=422, detail="Invalid event payload") from error

        try:
            event_database.store_event(
                sequence=event.sequence,
                timestamp_ticks=event.timestamp_ticks,
                event_type=event.type,
                value=event.value,
            )
        except sqlite3.Error:
            LOGGER.exception("Could not commit an incoming event")
            raise HTTPException(
                status_code=503,
                detail="Event storage is temporarily unavailable",
                headers={"Retry-After": "1"},
            ) from None

        return Response(status_code=204)

    @app.get("/events")
    def list_events(
        limit: Annotated[int, Query(ge=1, le=MAX_EVENTS_PAGE_SIZE)] = 50,
        offset: Annotated[int, Query(ge=0, le=MAX_EVENTS_OFFSET)] = 0,
    ) -> dict:
        try:
            total, events = event_database.list_events(limit, offset)
        except sqlite3.Error:
            LOGGER.exception("Could not read event history")
            raise HTTPException(
                status_code=503,
                detail="Event storage is temporarily unavailable",
                headers={"Retry-After": "1"},
            ) from None

        return {
            "events": events,
            "total": total,
            "limit": limit,
            "offset": offset,
        }

    @app.get("/status")
    def get_status(device_id: str | None = None) -> dict:
        try:
            latest_event, latest_events_by_type = event_database.status_snapshot()
            telemetry = event_database.latest_telemetry(device_id)
        except sqlite3.Error:
            LOGGER.exception("Could not read the latest device status")
            raise HTTPException(
                status_code=503,
                detail="Event storage is temporarily unavailable",
                headers={"Retry-After": "1"},
            ) from None

        age = None if telemetry is None else max(0.0, (datetime.now(timezone.utc) - datetime.fromisoformat(telemetry['received_at_utc'].replace('Z', '+00:00'))).total_seconds())
        freshness = 'unknown' if age is None else 'online' if age < 90 else 'stale' if age < 180 else 'offline'
        return {
            "device_id": telemetry['payload']['device_id'] if telemetry else None,
            "telemetry": telemetry,
            "latest_event": latest_event,
            "latest_events_by_type": [
                {
                    "type": event["type"],
                    "name": EVENT_TYPE_NAMES[event["type"]],
                    "event": event,
                }
                for event in latest_events_by_type
            ],
            "last_seen_at": (
                telemetry['received_at_utc'] if telemetry else latest_event["received_at_utc"] if latest_event is not None else None
            ),
            "freshness_state": freshness,
            "stale": None if age is None else freshness == 'stale',
            "offline": None if age is None else freshness == 'offline',
            "freshness_reason": (
                "Telemetry receive time" if telemetry else "No periodic telemetry received."
            ),
        }

    @app.post("/events/{event_id}/ack")
    def acknowledge_event(event_id: Annotated[int, Path(gt=0)]) -> dict:
        try:
            event = event_database.get_event(event_id)
        except sqlite3.Error:
            LOGGER.exception("Could not acknowledge an event")
            raise HTTPException(
                status_code=503,
                detail="Event storage is temporarily unavailable",
                headers={"Retry-After": "1"},
            ) from None

        if event is None:
            raise HTTPException(status_code=404, detail="Event not found")
        # Existing event types are status changes, not validated alerts.
        raise HTTPException(status_code=409, detail="Event is not an alert")

    return app


app = create_app()
