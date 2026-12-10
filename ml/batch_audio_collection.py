"""Batch-play licensed local sources and capture only validated board audio."""

import argparse
import csv
from dataclasses import dataclass
from datetime import date, datetime, timezone
import hashlib
import json
import os
from pathlib import Path, PureWindowsPath
import re
import sys
import tempfile
import threading
import wave
from urllib.parse import urlsplit

import numpy as np

from ml.board_audio_collection import (
    DEFAULT_TRACKER,
    TRACKER_FIELDS,
)


BOARD_EVAL_DIR = DEFAULT_TRACKER.parent
DEFAULT_MANIFEST = BOARD_EVAL_DIR / "batch_sources.json"
DEFAULT_REPORT = BOARD_EVAL_DIR / "batch_report.json"
SOURCES_DIRECTORY = "sources"
RECORDINGS_DIRECTORY = "recordings"
SAMPLE_RATE = 16_000
SAMPLE_COUNT = 32_000
SILENCE_RMS_NORMALIZED = 0.0001
NEAR_CLIP_SAMPLE = 32_760
DEFAULT_MAX_ATTEMPTS = 3
MAX_SOURCE_RATE = 96_000
REVIEW_STATUSES = frozenset({"approved", "pending", "rejected"})
ID_PATTERN = re.compile(r"(?:cry|non_cry)_\d{3,}")
SHA256_PATTERN = re.compile(r"[0-9a-f]{64}")
MANIFEST_FIELDS = (
    "recording_id",
    "label",
    "original_source_id",
    "source_url",
    "source_title",
    "creator",
    "license",
    "source_file",
    "source_sha256",
    "excerpt_start_frame",
    "license_review_status",
    "independence_review_status",
    "label_review_status",
    "reviewed_by",
    "reviewed_on",
    "review_note",
)


class BatchCollectionError(Exception):
    """The batch manifest, tracker, or capture workflow is invalid."""


@dataclass(frozen=True)
class ManifestSource:
    recording_id: str
    label: str
    original_source_id: str
    source_url: str
    source_title: str
    creator: str
    license: str
    source_file: Path | None
    source_sha256: str
    excerpt_start_frame: int | None
    license_review_status: str
    independence_review_status: str
    label_review_status: str
    reviewed_by: str
    reviewed_on: str
    review_note: str

    @property
    def preapproved(self) -> bool:
        return (
            self.license_review_status == "approved"
            and self.independence_review_status == "approved"
            and self.label_review_status == "approved"
        )


@dataclass(frozen=True)
class ManifestValidation:
    sources: tuple[ManifestSource, ...]
    errors: tuple[str, ...]
    manifest_sha256: str

    @property
    def pending_sources(self) -> tuple[str, ...]:
        return tuple(
            source.recording_id for source in self.sources
            if not source.preapproved
            and "rejected" not in (
                source.license_review_status,
                source.independence_review_status,
                source.label_review_status,
            )
        )

    @property
    def rejected_sources(self) -> tuple[str, ...]:
        return tuple(
            source.recording_id for source in self.sources
            if "rejected" in (
                source.license_review_status,
                source.independence_review_status,
                source.label_review_status,
            )
        )

    @property
    def ready(self) -> bool:
        return (
            not self.errors
            and not self.pending_sources
            and not self.rejected_sources
            and len(self.sources) == 40
        )


def _initial_manifest_rows() -> list[dict[str, str]]:
    rows = []
    for label, prefix in (("cry", "cry"), ("non_cry", "non_cry")):
        for index in range(1, 21):
            recording_id = f"{prefix}_{index:03d}"
            rows.append({
                "recording_id": recording_id,
                "label": label,
                "original_source_id": "",
                "source_url": "",
                "source_title": "",
                "creator": "",
                "license": "",
                "source_file": f"sources/{recording_id}.wav",
                "source_sha256": "",
                "excerpt_start_frame": "",
                "license_review_status": "pending",
                "independence_review_status": "pending",
                "label_review_status": "pending",
                "reviewed_by": "",
                "reviewed_on": "",
                "review_note": "",
            })
    return rows


def initialize_manifest(path: Path = DEFAULT_MANIFEST) -> None:
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    try:
        with path.open("x", encoding="utf-8", newline="") as destination:
            json.dump(
                {"version": 1, "sources": _initial_manifest_rows()},
                destination,
                indent=2,
            )
            destination.write("\n")
    except FileExistsError as error:
        raise BatchCollectionError(
            f"refusing to overwrite source manifest: {path}"
        ) from error
    except OSError as error:
        raise BatchCollectionError(
            f"cannot initialize source manifest: {error}"
        ) from error


def _valid_http_url(value: str) -> bool:
    try:
        parsed = urlsplit(value)
    except ValueError:
        return False
    return parsed.scheme in {"http", "https"} and bool(parsed.netloc)


def _safe_source_path(value: str, board_eval_dir: Path) -> tuple[Path | None, str | None]:
    if not value:
        return None, "source_file is missing"
    relative = Path(value)
    windows_path = PureWindowsPath(value)
    if (
        relative.is_absolute()
        or windows_path.is_absolute()
        or windows_path.drive
        or ".." in relative.parts
        or ".." in windows_path.parts
    ):
        return None, "source_file must be a relative path under sources/"
    if not relative.parts or relative.parts[0].casefold() != SOURCES_DIRECTORY:
        return None, "source_file must be under sources/"
    if relative.suffix.casefold() != ".wav":
        return None, "source_file must be a WAV file"

    source_root = (board_eval_dir / SOURCES_DIRECTORY).resolve()
    try:
        resolved = (board_eval_dir / relative).resolve(strict=True)
        common = os.path.commonpath(
            (os.path.normcase(str(source_root)), os.path.normcase(str(resolved)))
        )
    except (OSError, RuntimeError, ValueError) as error:
        return None, f"source file is missing or unavailable: {error}"
    if common != os.path.normcase(str(source_root)) or not resolved.is_file():
        return None, "source_file escapes sources/ or is not a file"
    return resolved, None


def _source_wav_info(path: Path) -> tuple[int, int, int] | None:
    try:
        with wave.open(str(path), "rb") as source:
            channels = source.getnchannels()
            width = source.getsampwidth()
            rate = source.getframerate()
            frames = source.getnframes()
            compression = source.getcomptype()
    except (OSError, EOFError, wave.Error):
        return None
    if (
        channels not in (1, 2)
        or width != 2
        or compression != "NONE"
        or rate < 8_000
        or rate > MAX_SOURCE_RATE
        or frames <= 0
    ):
        return None
    return channels, rate, frames


def validate_manifest(
    manifest_path: Path = DEFAULT_MANIFEST,
    tracker_path: Path = DEFAULT_TRACKER,
    recording_id: str | None = None,
) -> ManifestValidation:
    manifest_path = Path(manifest_path)
    board_eval_dir = Path(tracker_path).parent.resolve()
    try:
        raw = manifest_path.read_bytes()
        document = json.loads(raw.decode("utf-8"))
    except (OSError, UnicodeDecodeError, json.JSONDecodeError) as error:
        raise BatchCollectionError(
            f"cannot read source manifest: {error}"
        ) from error

    errors: list[str] = []
    if not isinstance(document, dict) or document.get("version") != 1:
        errors.append("manifest must be an object with version=1")
    raw_sources = document.get("sources") if isinstance(document, dict) else None
    if not isinstance(raw_sources, list):
        errors.append("manifest sources must be a list")
        raw_sources = []
    single_source = recording_id is not None
    if recording_id is not None:
        selected = [
            row for row in raw_sources
            if isinstance(row, dict) and row.get("recording_id") == recording_id
        ]
        if len(selected) != 1:
            errors.append(
                f"manifest must contain exactly one source for {recording_id}"
            )
        raw_sources = selected
    elif len(raw_sources) != 40:
        errors.append(f"manifest must contain exactly 40 sources; found {len(raw_sources)}")

    sources: list[ManifestSource] = []
    seen_ids: set[str] = set()
    seen_source_ids: set[str] = set()
    seen_hashes: set[str] = set()
    seen_paths: set[str] = set()
    try:
        tracker_rows = _read_tracker(Path(tracker_path))
    except BatchCollectionError as error:
        tracker_rows = []
        errors.append(str(error))
    tracker_slots: dict[str, list[dict[str, str]]] = {}
    for tracker_row in tracker_rows:
        tracker_slots.setdefault(
            tracker_row["recording_id"].casefold(), []
        ).append(tracker_row)
    label_counts = {"cry": 0, "non_cry": 0}

    for index, row in enumerate(raw_sources, start=1):
        prefix = f"source row {index}"
        if not isinstance(row, dict):
            errors.append(f"{prefix}: expected an object")
            continue
        for field in MANIFEST_FIELDS:
            if field not in row:
                errors.append(f"{prefix}: missing field {field}")
        values = {}
        for field in MANIFEST_FIELDS:
            raw_value = row.get(field, "")
            values[field] = (
                "" if raw_value is None else str(raw_value).strip()
            )

        recording_id = values["recording_id"]
        normalized_id = recording_id.casefold()
        if not ID_PATTERN.fullmatch(recording_id):
            errors.append(f"{prefix}: invalid recording_id {recording_id!r}")
        elif normalized_id in seen_ids:
            errors.append(f"{prefix}: duplicate recording_id {recording_id}")
        else:
            seen_ids.add(normalized_id)
        if ID_PATTERN.fullmatch(recording_id):
            matching_slots = tracker_slots.get(normalized_id, [])
            if len(matching_slots) == 0:
                errors.append(
                    f"{prefix}: recording_id {recording_id} has no tracker slot"
                )
            elif len(matching_slots) > 1:
                errors.append(
                    f"{prefix}: recording_id {recording_id} is ambiguous in tracker"
                )

        label = values["label"]
        if label not in label_counts:
            errors.append(f"{prefix}: label must be cry or non_cry")
        else:
            label_counts[label] += 1
            if (
                ID_PATTERN.fullmatch(recording_id)
                and not recording_id.casefold().startswith(f"{label}_")
            ):
                errors.append(
                    f"{prefix}: label {label!r} does not match slot {recording_id}"
                )
            matching_slots = tracker_slots.get(normalized_id, [])
            if len(matching_slots) == 1 and matching_slots[0]["label"] != label:
                errors.append(
                    f"{prefix}: label {label!r} does not match tracker slot "
                    f"{recording_id}"
                )

        source_id = values["original_source_id"]
        if not source_id:
            errors.append(f"{prefix}: original_source_id is missing")
        elif source_id.casefold() in seen_source_ids:
            errors.append(f"{prefix}: duplicate original_source_id {source_id}")
        else:
            seen_source_ids.add(source_id.casefold())

        source_url = values["source_url"]
        if not _valid_http_url(source_url):
            errors.append(f"{prefix}: source_url must be an http(s) URL")
        for field in ("creator", "license"):
            if not values[field]:
                errors.append(f"{prefix}: {field} is missing")
        reference_text = " ".join(
            (values["original_source_id"], values["source_url"], values["source_file"])
        ).casefold()
        source_filename = PureWindowsPath(values["source_file"]).name
        if (
            re.fullmatch(r"[1-5]-\d{6}-[A-Z]-\d+\.wav", source_filename, re.IGNORECASE)
            or "esc50" in reference_text
            or "esc-50" in reference_text
        ):
            errors.append(f"{prefix}: ESC-50 sources are excluded from board evaluation")

        source_path, path_error = _safe_source_path(
            values["source_file"], board_eval_dir
        )
        if path_error:
            errors.append(f"{prefix}: {path_error}")
        elif source_path is not None:
            path_key = os.path.normcase(str(source_path))
            if path_key in seen_paths:
                errors.append(f"{prefix}: duplicate source_file")
            seen_paths.add(path_key)

        source_sha256 = values["source_sha256"].casefold()
        if not SHA256_PATTERN.fullmatch(source_sha256):
            errors.append(f"{prefix}: source_sha256 must be 64 hexadecimal characters")
        elif source_sha256 in seen_hashes:
            errors.append(f"{prefix}: duplicate source_sha256")
        seen_hashes.add(source_sha256)

        start_frame: int | None = None
        try:
            if isinstance(row.get("excerpt_start_frame"), bool):
                raise ValueError
            start_frame = int(values["excerpt_start_frame"])
            if start_frame < 0:
                raise ValueError
        except ValueError:
            errors.append(f"{prefix}: excerpt_start_frame must be a nonnegative integer")
            start_frame = None

        review_values = {}
        for field in (
            "license_review_status",
            "independence_review_status",
            "label_review_status",
        ):
            review_status = values[field].casefold()
            review_values[field] = review_status
            if review_status not in REVIEW_STATUSES:
                errors.append(
                    f"{prefix}: {field} must be approved, pending, or rejected"
                )
        if any(value == "approved" for value in review_values.values()):
            if not values["reviewed_by"]:
                errors.append(f"{prefix}: reviewed_by is required for an approval")
            try:
                date.fromisoformat(values["reviewed_on"])
            except ValueError:
                errors.append(f"{prefix}: reviewed_on must use YYYY-MM-DD")

        source = ManifestSource(
            recording_id=recording_id,
            label=label,
            original_source_id=source_id,
            source_url=source_url,
            source_title=values["source_title"],
            creator=values["creator"],
            license=values["license"],
            source_file=source_path,
            source_sha256=source_sha256,
            excerpt_start_frame=start_frame,
            license_review_status=review_values["license_review_status"],
            independence_review_status=review_values["independence_review_status"],
            label_review_status=review_values["label_review_status"],
            reviewed_by=values["reviewed_by"],
            reviewed_on=values["reviewed_on"],
            review_note=values["review_note"],
        )
        sources.append(source)

        if source_path is not None:
            try:
                actual_hash = hashlib.sha256(source_path.read_bytes()).hexdigest()
            except OSError as error:
                errors.append(f"{prefix}: cannot read source WAV: {error}")
                continue
            if actual_hash != source_sha256:
                errors.append(f"{prefix}: source_sha256 does not match local WAV")
            info = _source_wav_info(source_path)
            if info is None:
                errors.append(
                    f"{prefix}: source WAV must be uncompressed PCM16 mono/stereo"
                    " between 8 and 96 kHz"
                )
            elif start_frame is not None:
                _, rate, frames = info
                if start_frame + 2 * rate > frames:
                    errors.append(
                        f"{prefix}: two-second excerpt exceeds source duration"
                    )

    if not single_source and label_counts != {"cry": 20, "non_cry": 20}:
        errors.append(
            "manifest must have exactly 20 cry and 20 non_cry sources; "
            f"found cry={label_counts['cry']} non_cry={label_counts['non_cry']}"
        )
    return ManifestValidation(
        tuple(sources),
        tuple(errors),
        hashlib.sha256(raw).hexdigest(),
    )


def read_source_excerpt(source: ManifestSource) -> tuple[bytes, int, int]:
    if source.source_file is None or source.excerpt_start_frame is None:
        raise BatchCollectionError(
            f"{source.recording_id}: source excerpt is not available"
        )
    try:
        with wave.open(str(source.source_file), "rb") as audio_file:
            channels = audio_file.getnchannels()
            sample_rate = audio_file.getframerate()
            audio_file.setpos(source.excerpt_start_frame)
            pcm = audio_file.readframes(2 * sample_rate)
    except (OSError, EOFError, wave.Error) as error:
        raise BatchCollectionError(
            f"{source.recording_id}: cannot read source excerpt: {error}"
        ) from error
    expected_size = 2 * sample_rate * channels * 2
    if len(pcm) != expected_size:
        raise BatchCollectionError(
            f"{source.recording_id}: source excerpt is incomplete"
        )
    return pcm, channels, sample_rate


def _create_playback_excerpt(source: ManifestSource) -> Path:
    pcm, channels, sample_rate = read_source_excerpt(source)
    temporary_path: Path | None = None
    try:
        with tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as temporary:
            temporary_path = Path(temporary.name)
        with wave.open(str(temporary_path), "wb") as excerpt:
            excerpt.setnchannels(channels)
            excerpt.setsampwidth(2)
            excerpt.setframerate(sample_rate)
            excerpt.writeframes(pcm)
    except (OSError, wave.Error) as error:
        if temporary_path is not None:
            temporary_path.unlink(missing_ok=True)
        raise BatchCollectionError(
            f"{source.recording_id}: cannot prepare temporary playback excerpt: {error}"
        ) from error
    return temporary_path


def _play_wav_windows(path: Path | None) -> None:
    if os.name != "nt":
        raise BatchCollectionError(
            "source playback currently requires Windows and its default audio device"
        )
    import winsound

    if path is None:
        winsound.PlaySound(None, winsound.SND_PURGE)
    else:
        winsound.PlaySound(str(path), winsound.SND_FILENAME)


def inspect_capture_pcm(pcm: bytes) -> dict[str, int | float | str]:
    if len(pcm) != SAMPLE_COUNT * 2:
        raise BatchCollectionError(
            f"board capture must contain exactly {SAMPLE_COUNT * 2} PCM bytes"
        )
    samples = np.frombuffer(pcm, dtype="<i2").astype(np.int32)
    centered = samples.astype(np.float64) - float(np.mean(samples))
    rms = float(np.sqrt(np.mean(centered * centered)))
    peak = int(np.max(np.abs(samples)))
    near_clip_count = int(np.count_nonzero(np.abs(samples) >= NEAR_CLIP_SAMPLE))
    silent = rms < SILENCE_RMS_NORMALIZED * 32_768
    return {
        "pcm_sha256": hashlib.sha256(pcm).hexdigest(),
        "sample_count": int(samples.size),
        "dc_mean_pcm16": round(float(np.mean(samples)), 3),
        "rms_dc_removed_pcm16": round(rms, 3),
        "peak_abs_pcm16": peak,
        "near_clip_sample_count": near_clip_count,
        "near_clipping": "clear" if near_clip_count == 0 else "human_review",
        "signal_level": "silent" if silent else "above_project_silence_floor",
        "format": "mono_16k_pcm16_2s",
    }


def _pcm_sha256(path: Path) -> str:
    with wave.open(str(path), "rb") as audio_file:
        if (
            audio_file.getnchannels() != 1
            or audio_file.getsampwidth() != 2
            or audio_file.getframerate() != SAMPLE_RATE
            or audio_file.getnframes() != SAMPLE_COUNT
        ):
            raise BatchCollectionError(
                "existing WAV is not exact two-second mono 16 kHz PCM16"
            )
        pcm = audio_file.readframes(audio_file.getnframes())
    if len(pcm) != SAMPLE_COUNT * 2:
        raise BatchCollectionError("existing WAV has incomplete PCM data")
    return hashlib.sha256(pcm).hexdigest()


def existing_pcm_hashes(board_eval_dir: Path) -> tuple[set[str], list[str]]:
    roots = (
        board_eval_dir / RECORDINGS_DIRECTORY,
        board_eval_dir.parent.parent / "audio",
    )
    hashes: set[str] = set()
    warnings: list[str] = []
    seen_paths: set[str] = set()
    for root in roots:
        if not root.exists():
            continue
        resolved_root = root.resolve()
        for path in sorted(root.glob("*.wav")):
            try:
                resolved = path.resolve(strict=True)
                if os.path.commonpath(
                    (os.path.normcase(str(resolved_root)),
                     os.path.normcase(str(resolved)))
                ) != os.path.normcase(str(resolved_root)):
                    warnings.append(f"skipped WAV outside local collection directory: {path.name}")
                    continue
                path_key = os.path.normcase(str(resolved))
                if path_key in seen_paths:
                    continue
                seen_paths.add(path_key)
                hashes.add(_pcm_sha256(resolved))
            except (OSError, EOFError, wave.Error, ValueError, BatchCollectionError):
                warnings.append(f"could not fingerprint existing WAV: {path.name}")
    return hashes, warnings


def _read_tracker(path: Path) -> list[dict[str, str]]:
    try:
        with path.open("r", encoding="utf-8-sig", newline="") as source:
            reader = csv.DictReader(source)
            if reader.fieldnames != list(TRACKER_FIELDS):
                raise BatchCollectionError("collection tracker columns are invalid")
            rows = list(reader)
    except BatchCollectionError:
        raise
    except (OSError, UnicodeDecodeError, csv.Error) as error:
        raise BatchCollectionError(f"cannot read collection tracker: {error}") from error
    if not rows:
        raise BatchCollectionError("collection tracker has no rows")
    return rows


def _write_tracker_atomic(path: Path, rows: list[dict[str, str]]) -> None:
    temporary_path: Path | None = None
    try:
        with tempfile.NamedTemporaryFile(
            mode="w",
            encoding="utf-8",
            newline="",
            prefix=f".{path.name}.",
            suffix=".tmp",
            dir=path.parent,
            delete=False,
        ) as temporary:
            temporary_path = Path(temporary.name)
            writer = csv.DictWriter(temporary, fieldnames=TRACKER_FIELDS)
            writer.writeheader()
            writer.writerows(rows)
        os.replace(temporary_path, path)
    except (OSError, csv.Error) as error:
        if temporary_path is not None:
            temporary_path.unlink(missing_ok=True)
        raise BatchCollectionError(f"cannot update tracker: {error}") from error


def _save_wav_no_overwrite(pcm: bytes, destination: Path) -> None:
    if len(pcm) != SAMPLE_COUNT * 2:
        raise BatchCollectionError("refusing to save a non-exact board capture")
    destination.parent.mkdir(parents=True, exist_ok=True)
    if destination.exists():
        raise BatchCollectionError(
            f"refusing to overwrite existing recording: {destination}"
        )
    temporary_path: Path | None = None
    try:
        with tempfile.NamedTemporaryFile(
            prefix=f".{destination.stem}.",
            suffix=".tmp",
            dir=destination.parent,
            delete=False,
        ) as temporary:
            temporary_path = Path(temporary.name)
        with wave.open(str(temporary_path), "wb") as output:
            output.setnchannels(1)
            output.setsampwidth(2)
            output.setframerate(SAMPLE_RATE)
            output.writeframes(pcm)
        if destination.exists():
            raise BatchCollectionError(
                f"refusing to overwrite existing recording: {destination}"
            )
        os.rename(temporary_path, destination)
    except (OSError, wave.Error) as error:
        if temporary_path is not None:
            temporary_path.unlink(missing_ok=True)
        raise BatchCollectionError(f"cannot save board recording: {error}") from error
    except BatchCollectionError:
        if temporary_path is not None:
            temporary_path.unlink(missing_ok=True)
        raise


def _write_report_atomic(path: Path, report: dict) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary_path: Path | None = None
    try:
        with tempfile.NamedTemporaryFile(
            mode="w",
            encoding="utf-8",
            prefix=f".{path.name}.",
            suffix=".tmp",
            dir=path.parent,
            delete=False,
        ) as temporary:
            temporary_path = Path(temporary.name)
            json.dump(report, temporary, indent=2, sort_keys=True)
            temporary.write("\n")
        os.replace(temporary_path, path)
    except (OSError, TypeError, ValueError) as error:
        if temporary_path is not None:
            temporary_path.unlink(missing_ok=True)
        raise BatchCollectionError(f"cannot write batch report: {error}") from error


def _report_template(validation: ManifestValidation) -> dict:
    return {
        "version": 1,
        "manifest_sha256": validation.manifest_sha256,
        "state": "planned",
        "updated_at_utc": datetime.now(timezone.utc).isoformat(),
        "source_verification": {
            "approved": sum(source.preapproved for source in validation.sources),
            "pending_ids": list(validation.pending_sources),
            "rejected_ids": list(validation.rejected_sources),
        },
        "results": {
            source.recording_id: {
                "label": source.label,
                "status": (
                    "rejected_source"
                    if source.recording_id in validation.rejected_sources
                    else (
                        "pending_source_verification"
                        if not source.preapproved else "remaining"
                    )
                ),
                "attempts": [],
            }
            for source in validation.sources
        },
        "summary": {},
    }


def _update_report_summary(report: dict) -> None:
    results = report["results"].values()
    results = list(results)
    statuses = [result["status"] for result in results]
    attempts = [
        attempt
        for result in results
        for attempt in result.get("attempts", [])
    ]
    captured = {"captured_pending_human_quality_review"}
    existing_pending = {"existing_pending_human_review"}
    report["summary"] = {
        "technical_capture_pass_pending_human_review": sum(
            status in captured for status in statuses
        ),
        "existing_recordings_pending_human_review": sum(
            status in existing_pending for status in statuses
        ),
        "rejected_captures": sum(
            attempt.get("status") == "rejected" for attempt in attempts
        ),
        "recordings_exhausted": statuses.count("rejected_max_attempts"),
        "pending_source_verification": statuses.count("pending_source_verification"),
        "rejected_sources": statuses.count("rejected_source"),
        "remaining_recordings": sum(
            status not in captured and status not in existing_pending
            for status in statuses
        ),
    }
    report["updated_at_utc"] = datetime.now(timezone.utc).isoformat()


def _load_or_create_report(
    path: Path,
    validation: ManifestValidation,
    resume: bool,
) -> dict:
    if path.exists():
        if not resume:
            raise BatchCollectionError(
                f"report already exists; use --resume rather than overwrite: {path}"
            )
        try:
            report = json.loads(path.read_text(encoding="utf-8"))
        except (OSError, UnicodeDecodeError, json.JSONDecodeError) as error:
            raise BatchCollectionError(f"cannot resume batch report: {error}") from error
        if report.get("manifest_sha256") != validation.manifest_sha256:
            raise BatchCollectionError(
                "manifest changed since the saved batch report; refusing resume"
            )
        expected_ids = {source.recording_id for source in validation.sources}
        if set(report.get("results", {})) != expected_ids:
            raise BatchCollectionError(
                "saved report source IDs do not match the manifest"
            )
        return report
    if resume:
        raise BatchCollectionError("--resume requested but no batch report exists")
    return _report_template(validation)


def _tracker_path_for_row(tracker_path: Path, filename: str) -> Path:
    root = tracker_path.parent.resolve()
    relative = Path(filename)
    windows_path = PureWindowsPath(filename)
    if (
        relative.is_absolute()
        or windows_path.is_absolute()
        or windows_path.drive
        or ".." in relative.parts
        or ".." in windows_path.parts
        or not relative.parts
        or relative.parts[0].casefold() != RECORDINGS_DIRECTORY
    ):
        raise BatchCollectionError("tracker has an unsafe recording path")
    resolved = (root / relative).resolve()
    if os.path.commonpath(
        (os.path.normcase(str(root)), os.path.normcase(str(resolved)))
    ) != os.path.normcase(str(root)):
        raise BatchCollectionError("tracker recording path escapes board_eval")
    return resolved


def _matching_tracker_row(
    source: ManifestSource, rows: list[dict[str, str]]
) -> dict[str, str]:
    for row in rows:
        if row["recording_id"].casefold() == source.recording_id.casefold():
            return row
    raise BatchCollectionError(
        f"collection tracker has no slot for {source.recording_id}"
    )


def _register_capture(
    source: ManifestSource,
    tracker_path: Path,
    destination: Path,
) -> None:
    rows = _read_tracker(tracker_path)
    row = _matching_tracker_row(source, rows)
    if row["filename"] or row["original_source_id"]:
        raise BatchCollectionError(
            f"refusing to replace populated tracker row {source.recording_id}"
        )
    row.update({
        "filename": f"{RECORDINGS_DIRECTORY}/{destination.name}",
        "original_source_id": source.original_source_id,
        "source_url": source.source_url,
        "creator": source.creator,
        "license": source.license,
        "label": source.label,
        "audio_quality_status": "pending",
        "uniqueness_status": "unique",
    })
    _write_tracker_atomic(tracker_path, rows)


def _receive_validated_stream(port):
    from tools import capture_wav

    try:
        return capture_wav.receive_capture(port)
    except (
        capture_wav.CaptureError,
        TimeoutError,
        capture_wav.serial.SerialException,
        OSError,
    ) as error:
        raise BatchCollectionError(f"AS2F capture failed: {error}") from error


def _serial_factory(port: str, baud: int):
    import serial

    return serial.Serial(port, baudrate=baud, timeout=0.1)


def _capture_with_playback(
    source: ManifestSource,
    port_name: str,
    baud: int,
    serial_factory,
    receive_stream,
    playback,
    prompt,
) -> bytes:
    playback_path = _create_playback_excerpt(source)
    playback_errors: list[Exception] = []

    def play_source() -> None:
        try:
            playback(playback_path)
        except Exception as error:
            playback_errors.append(error)

    try:
        with serial_factory(port_name, baud) as port:
            prompt(
                f"{source.recording_id}: press PC4 exactly once after audio "
                "playback starts and before playback ends. Do not press PC4 "
                "after playback finishes. The saved audio comes only from "
                "the board's AS2F stream."
            )
            playback_thread = threading.Thread(target=play_source, daemon=True)
            playback_thread.start()
            try:
                pcm = receive_stream(port)
            except KeyboardInterrupt:
                playback(None)
                raise
            finally:
                playback_thread.join(timeout=5.0)
                if playback_thread.is_alive():
                    playback(None)
                    playback_thread.join(timeout=1.0)
            if playback_errors:
                raise BatchCollectionError(
                    f"Windows source playback failed: {playback_errors[0]}"
                ) from playback_errors[0]
    finally:
        playback_path.unlink(missing_ok=True)
    if not isinstance(pcm, bytes):
        raise BatchCollectionError("AS2F receiver did not return PCM bytes")
    return pcm


def _verify_tracker_slot(
    source: ManifestSource,
    tracker_path: Path,
    rows: list[dict[str, str]],
    destination: Path,
) -> tuple[bool, str | None]:
    matching = [row for row in rows if row["recording_id"].casefold() ==
                source.recording_id.casefold()]
    if not matching:
        return False, "collection tracker has no slot for this recording_id"
    row = matching[0]
    if row["filename"]:
        try:
            existing_path = _tracker_path_for_row(tracker_path, row["filename"])
        except BatchCollectionError as error:
            return False, str(error)
        if not existing_path.is_file():
            return False, "tracker references a missing recording; manual recovery required"
        try:
            _pcm_sha256(existing_path)
        except (OSError, EOFError, wave.Error, BatchCollectionError) as error:
            return False, f"existing recording failed format recovery check: {error}"
        if (
            row["original_source_id"].casefold() == source.original_source_id.casefold()
            and row["label"] == source.label
            and existing_path == destination.resolve()
        ):
            return True, None
        return False, "tracker slot is already assigned; refusing to overwrite it"
    if row["original_source_id"]:
        return False, "tracker slot has provenance but no capture; manual recovery required"

    for other in rows:
        if (
            other["recording_id"].casefold() != source.recording_id.casefold()
            and other["original_source_id"]
            and other["original_source_id"].casefold()
            == source.original_source_id.casefold()
        ):
            return False, (
                f"source ID already appears in tracker row {other['recording_id']}"
            )
    return False, None


def _validate_capture_bytes(
    pcm: bytes,
    previous_hashes: set[str],
) -> tuple[dict[str, int | float | str], list[str]]:
    metrics = inspect_capture_pcm(pcm)
    failures = []
    if metrics["signal_level"] == "silent":
        failures.append("silent_or_below_project_signal_floor")
    if metrics["pcm_sha256"] in previous_hashes:
        failures.append("duplicate_decoded_pcm")
    return metrics, failures


def _operator_action(prompt, input_func) -> str:
    answer = input_func(prompt).strip().casefold()
    if answer in {"p", "pause"}:
        return "pause"
    if answer in {"q", "quit"}:
        return "stop"
    return "continue"


def run_batch(
    validation: ManifestValidation,
    tracker_path: Path,
    report_path: Path,
    port_name: str,
    baud: int = 921_600,
    max_attempts: int = DEFAULT_MAX_ATTEMPTS,
    resume: bool = False,
    input_func=input,
    output_func=print,
    serial_factory=None,
    receive_stream=None,
    playback=None,
) -> dict:
    if validation.errors:
        raise BatchCollectionError(
            "manifest validation errors prevent batch run: "
            + "; ".join(validation.errors[:5])
        )
    if validation.pending_sources or validation.rejected_sources:
        raise BatchCollectionError(
            "all 40 sources require human-approved license, independence, "
            "and label reviews before any playback"
        )
    if len(validation.sources) != 40:
        raise BatchCollectionError("batch requires exactly 40 approved sources")
    if not 1 <= max_attempts <= 5:
        raise BatchCollectionError("max_attempts must be between 1 and 5")

    tracker_path = Path(tracker_path)
    report_path = Path(report_path)
    board_eval_dir = tracker_path.parent.resolve()
    report = _load_or_create_report(report_path, validation, resume)
    if serial_factory is None:
        serial_factory = _serial_factory
    if receive_stream is None:
        receive_stream = _receive_validated_stream
    if playback is None:
        playback = _play_wav_windows

    rows = _read_tracker(tracker_path)
    for source in validation.sources:
        destination = board_eval_dir / RECORDINGS_DIRECTORY / (
            f"{source.recording_id}.wav"
        )
        existing, conflict = _verify_tracker_slot(
            source, tracker_path, rows, destination
        )
        if conflict:
            raise BatchCollectionError(
                f"{source.recording_id}: {conflict}"
            )
        if (
            destination.exists()
            and not existing
            and report["results"][source.recording_id]["status"] != "commit_pending"
        ):
            raise BatchCollectionError(
                f"{source.recording_id}: refusing to overwrite untracked "
                f"recording {destination}"
            )
    previous_hashes, warnings = existing_pcm_hashes(board_eval_dir)
    report["warnings"] = sorted(set(report.get("warnings", []) + warnings))
    report["state"] = "running"
    _update_report_summary(report)
    _write_report_atomic(report_path, report)

    try:
        for source in validation.sources:
            result = report["results"][source.recording_id]
            destination = board_eval_dir / RECORDINGS_DIRECTORY / (
                f"{source.recording_id}.wav"
            )
            existing, conflict = _verify_tracker_slot(
                source, tracker_path, rows, destination
            )
            if existing:
                if result["status"] == "commit_pending":
                    try:
                        recovered_hash = _pcm_sha256(destination)
                    except (OSError, EOFError, wave.Error, BatchCollectionError) as error:
                        recovered_hash = ""
                        result["note"] = f"saved WAV failed recovery validation: {error}"
                    if recovered_hash != result.get("pcm_sha256"):
                        result["status"] = "pending_manual_recovery"
                        report["state"] = "paused"
                        _update_report_summary(report)
                        _write_report_atomic(report_path, report)
                        raise BatchCollectionError(
                            f"{source.recording_id}: committed WAV does not match "
                            "the saved batch checkpoint"
                        )
                    result["status"] = "captured_pending_human_quality_review"
                    result["note"] = (
                        "recovered tracker update from a previously committed WAV; "
                        "human audio review is still required"
                    )
                else:
                    if result.get("status") == "captured_pending_human_quality_review":
                        result["note"] = (
                            "existing capture preserved; its technical capture "
                            "record remains available for human audio review"
                        )
                    elif result.get("status") == "existing_pending_human_review":
                        result["note"] = "existing file preserved; no recapture attempted"
                    else:
                        result["status"] = "existing_pending_human_review"
                        result["note"] = "existing file preserved; no recapture attempted"
                _update_report_summary(report)
                _write_report_atomic(report_path, report)
                continue
            if conflict:
                result["status"] = "pending_manual_recovery"
                result["note"] = conflict
                report["state"] = "paused"
                _update_report_summary(report)
                _write_report_atomic(report_path, report)
                raise BatchCollectionError(
                    f"{source.recording_id}: {conflict}"
                )
            if destination.exists():
                recovered = False
                if result["status"] == "commit_pending":
                    try:
                        recovered_hash = _pcm_sha256(destination)
                    except (OSError, EOFError, wave.Error, BatchCollectionError):
                        recovered_hash = ""
                    if recovered_hash == result.get("pcm_sha256"):
                        _register_capture(source, tracker_path, destination)
                        rows = _read_tracker(tracker_path)
                        result["status"] = "captured_pending_human_quality_review"
                        result["file"] = (
                            f"{RECORDINGS_DIRECTORY}/{destination.name}"
                        )
                        result["note"] = (
                            "recovered tracker update from a previously committed "
                            "WAV; human audio review is still required"
                        )
                        previous_hashes.add(recovered_hash)
                        recovered = True
                if recovered:
                    _update_report_summary(report)
                    _write_report_atomic(report_path, report)
                    continue
                result["status"] = "pending_manual_recovery"
                result["note"] = "destination exists without a matching checkpoint"
                report["state"] = "paused"
                _update_report_summary(report)
                _write_report_atomic(report_path, report)
                raise BatchCollectionError(
                    f"{source.recording_id}: refusing to overwrite {destination}"
                )
            if result["status"] in {
                "captured_pending_human_quality_review",
                "existing_pending_human_review",
                "rejected_max_attempts",
                "pending_manual_recovery",
            }:
                continue

            action = _operator_action(
                f"{source.recording_id}: Enter to start, P to pause, Q to stop: ",
                input_func,
            )
            if action != "continue":
                report["state"] = "paused" if action == "pause" else "stopped"
                _update_report_summary(report)
                _write_report_atomic(report_path, report)
                return report

            while len(result["attempts"]) < max_attempts:
                attempt_number = len(result["attempts"]) + 1
                attempt = {
                    "attempt": attempt_number,
                    "status": "in_progress",
                    "started_at_utc": datetime.now(timezone.utc).isoformat(),
                }
                result["attempts"].append(attempt)
                result["status"] = "capturing"
                _update_report_summary(report)
                _write_report_atomic(report_path, report)
                try:
                    pcm = _capture_with_playback(
                        source,
                        port_name,
                        baud,
                        serial_factory,
                        receive_stream,
                        playback,
                        output_func,
                    )
                    metrics, failures = _validate_capture_bytes(
                        pcm, previous_hashes
                    )
                except KeyboardInterrupt:
                    attempt["status"] = "interrupted"
                    attempt["finished_at_utc"] = datetime.now(
                        timezone.utc
                    ).isoformat()
                    report["state"] = "paused"
                    _update_report_summary(report)
                    _write_report_atomic(report_path, report)
                    return report
                except (BatchCollectionError, OSError, TimeoutError) as error:
                    attempt["status"] = "rejected"
                    attempt["reason"] = str(error)
                    attempt["finished_at_utc"] = datetime.now(
                        timezone.utc
                    ).isoformat()
                    result["status"] = "retry_pending"
                    _update_report_summary(report)
                    _write_report_atomic(report_path, report)
                    output_func(
                        f"{source.recording_id} attempt {attempt_number} "
                        f"rejected: {error}"
                    )
                    continue

                attempt["checks"] = {
                    "as2f_crc_and_complete": "pass",
                    "stream_sample_dimensions": "pass",
                    "signal_level": str(metrics["signal_level"]),
                    "near_clipping": str(metrics["near_clipping"]),
                    "duplicate_pcm": (
                        "fail" if "duplicate_decoded_pcm" in failures else "pass"
                    ),
                }
                attempt["metrics"] = metrics
                if failures:
                    attempt["status"] = "rejected"
                    attempt["reasons"] = failures
                    attempt["finished_at_utc"] = datetime.now(
                        timezone.utc
                    ).isoformat()
                    result["status"] = "retry_pending"
                    _update_report_summary(report)
                    _write_report_atomic(report_path, report)
                    continue

                result["status"] = "commit_pending"
                result["file"] = f"{RECORDINGS_DIRECTORY}/{destination.name}"
                result["pcm_sha256"] = metrics["pcm_sha256"]
                _update_report_summary(report)
                _write_report_atomic(report_path, report)
                try:
                    _save_wav_no_overwrite(pcm, destination)
                    if _pcm_sha256(destination) != metrics["pcm_sha256"]:
                        raise BatchCollectionError(
                            "saved WAV PCM does not match the validated board stream"
                        )
                    attempt["checks"]["saved_wav_format_duration"] = "pass"
                    _register_capture(source, tracker_path, destination)
                except (BatchCollectionError, OSError) as error:
                    result["status"] = "pending_manual_recovery"
                    result["note"] = str(error)
                    report["state"] = "paused"
                    _update_report_summary(report)
                    _write_report_atomic(report_path, report)
                    raise BatchCollectionError(
                        f"{source.recording_id}: capture saved/recovery needed: {error}"
                    ) from error
                rows = _read_tracker(tracker_path)
                previous_hashes.add(str(metrics["pcm_sha256"]))
                attempt["status"] = "technical_capture_pass"
                attempt["finished_at_utc"] = datetime.now(
                    timezone.utc
                ).isoformat()
                result["status"] = "captured_pending_human_quality_review"
                result["note"] = (
                    "AS2F and automatic checks passed; listen and approve "
                    "quality manually before independent evaluation"
                )
                _update_report_summary(report)
                _write_report_atomic(report_path, report)
                break

            if result["status"] not in {
                "captured_pending_human_quality_review",
                "existing_pending_human_review",
            }:
                result["status"] = "rejected_max_attempts"
                result["note"] = (
                    f"no valid capture after {len(result['attempts'])} bounded attempts"
                )
                _update_report_summary(report)
                _write_report_atomic(report_path, report)

        report["state"] = "complete"
        _update_report_summary(report)
        _write_report_atomic(report_path, report)
        return report
    except BatchCollectionError:
        raise
    except OSError as error:
        report["state"] = "paused"
        report["last_error"] = str(error)
        _update_report_summary(report)
        _write_report_atomic(report_path, report)
        raise BatchCollectionError(f"batch paused after I/O error: {error}") from error


def _print_dry_run(validation: ManifestValidation) -> None:
    report = _report_template(validation)
    _update_report_summary(report)
    report["state"] = "dry_run"
    report["manifest_ready"] = validation.ready
    report["validation_errors"] = list(validation.errors)
    print(json.dumps(report, indent=2, sort_keys=True))


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--init-manifest", action="store_true")
    mode.add_argument("--dry-run", action="store_true")
    mode.add_argument("--calibrate", metavar="RECORDING_ID")
    mode.add_argument("--run", action="store_true")
    mode.add_argument("--import-dataset", metavar="DATASET_DIR")
    mode.add_argument("--validate-readiness", action="store_true")
    parser.add_argument("--manifest", type=Path, default=DEFAULT_MANIFEST)
    parser.add_argument("--tracker", type=Path, default=DEFAULT_TRACKER)
    parser.add_argument("--report", type=Path, default=DEFAULT_REPORT)
    parser.add_argument("--metadata", type=Path)
    parser.add_argument("--port", help="RT-Spark USART1 virtual COM port")
    parser.add_argument("--baud", type=int, default=921_600)
    parser.add_argument("--max-attempts", type=int, default=DEFAULT_MAX_ATTEMPTS)
    parser.add_argument("--resume", action="store_true")
    args = parser.parse_args(argv)

    try:
        if args.import_dataset is not None:
            if args.metadata is None:
                raise BatchCollectionError(
                    "--metadata is required with --import-dataset"
                )
            from ml.board_dataset_import import import_dataset

            report = import_dataset(
                Path(args.import_dataset),
                args.metadata,
                args.manifest,
                args.tracker,
            )
            print(json.dumps(report, indent=2, sort_keys=True))
            return 0

        if args.validate_readiness:
            from ml.board_dataset_import import validate_readiness

            report = validate_readiness(
                args.manifest,
                args.tracker,
            )
            print(json.dumps(report, indent=2, sort_keys=True))
            return 0 if report["ready_for_capture"] else 1

        if args.init_manifest:
            initialize_manifest(args.manifest)
            print(f"Created blank local manifest: {args.manifest}")
            print("No sources were downloaded or approved.")
            return 0

        if args.dry_run:
            validation = validate_manifest(args.manifest, args.tracker)
            _print_dry_run(validation)
            return 0 if not validation.errors else 1
        if args.calibrate is not None:
            validation = validate_manifest(
                args.manifest,
                args.tracker,
                recording_id=args.calibrate,
            )
            if validation.errors or not validation.sources:
                raise BatchCollectionError(
                    "calibration source is invalid: "
                    + "; ".join(validation.errors[:5])
                )
            source = validation.sources[0]
            if not source.preapproved:
                raise BatchCollectionError(
                    "calibration playback is blocked until license, independence, "
                    "and label reviews are human-approved"
                )
            excerpt = _create_playback_excerpt(source)
            try:
                _play_wav_windows(excerpt)
            finally:
                excerpt.unlink(missing_ok=True)
            answer = input(
                "Was the source audible from the intended physical speaker, "
                "with the board mic exposed and setup unchanged? [y/N] "
            ).strip().casefold()
            if answer != "y":
                print("Calibration not confirmed; no recording was made.")
                return 1
            print("Playback calibration acknowledged; this is not hardware audio validation.")
            return 0
        validation = validate_manifest(args.manifest, args.tracker)
        if validation.errors:
            raise BatchCollectionError(
                "manifest validation errors: " + "; ".join(validation.errors[:8])
            )
        if not args.run:
            raise BatchCollectionError("select a batch mode")
        if not args.port:
            raise BatchCollectionError("--port is required for --run")
        if not validation.ready:
            raise BatchCollectionError(
                "batch blocked: all 40 sources must be human-preapproved; "
                f"pending={len(validation.pending_sources)} "
                f"rejected={len(validation.rejected_sources)}"
            )
        setup = input(
            "Confirm default speaker is connected, board microphone is exposed, "
            "speaker level is comfortable, and PC4 is reachable [y/N]: "
        ).strip().casefold()
        if setup != "y":
            print("Batch not started; calibration/setup was not confirmed.")
            return 1
        report = run_batch(
            validation,
            args.tracker,
            args.report,
            args.port,
            args.baud,
            args.max_attempts,
            args.resume,
        )
        print(json.dumps(report["summary"], indent=2, sort_keys=True))
        print(f"Batch state={report['state']} report={args.report}")
        return 0
    except (BatchCollectionError, OSError) as error:
        print(f"Batch collection blocked: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
