"""Prepare local licensed audio sources for the RT-Spark batch collector."""

import csv
from dataclasses import dataclass
from fractions import Fraction
import hashlib
import json
import os
from pathlib import Path, PureWindowsPath
import re
import tempfile
from urllib.parse import urlsplit

import numpy as np
import soundfile as sf
from scipy.signal import resample_poly

from ml.board_audio_collection import TRACKER_FIELDS


BOARD_EVAL_DIR = Path("data") / "ml" / "board_eval"
DEFAULT_MANIFEST = BOARD_EVAL_DIR / "batch_sources.json"
DEFAULT_TRACKER = BOARD_EVAL_DIR / "collection_tracker.csv"
DEFAULT_IMPORT_REPORT = BOARD_EVAL_DIR / "dataset_import_report.json"
DEFAULT_READINESS_REPORT = BOARD_EVAL_DIR / "dataset_readiness_report.json"
CONVERTED_SOURCE_DIRECTORY = "sources/imported"
SAMPLE_RATE = 16_000
SAMPLE_COUNT = 32_000
MAX_SOURCE_RATE = 192_000
MAX_SOURCE_SECONDS = 180
SILENCE_RMS_PCM16 = 3.2768
METADATA_REQUIRED = (
    "filename",
    "original_source_id",
    "label",
    "creator",
    "source_url",
    "license",
)
AUDIO_SUFFIXES = frozenset({
    ".aif", ".aiff", ".au", ".caf", ".flac", ".mp3", ".ogg",
    ".rf64", ".wav", ".wave", ".w64",
})
ESC50_FILE = re.compile(r"^[1-5]-\d{6}-[A-Z]-\d+\.wav$", re.IGNORECASE)
ESC50_SOURCE_ID = re.compile(r"(?:^|[^a-z0-9])esc-?50(?:$|[^a-z0-9])", re.IGNORECASE)
NUMERIC_ESC50_ID = re.compile(r"^\d{6}$")
PRACTICE_ID = re.compile(r"(practice_(?:cry|non_cry)_\d+)", re.IGNORECASE)


class DatasetPreparationError(Exception):
    """Local source import or readiness validation failed."""


@dataclass(frozen=True)
class AudioFingerprint:
    pcm_sha256: str
    two_second_windows: frozenset[str]
    samples: np.ndarray | None
    sample_rate: int
    original_channels: int
    original_rate: int
    duration_seconds: float
    clipped_samples: int
    near_clip_samples: int
    first_window_rms_pcm16: float


def _inside(path: Path, root: Path) -> bool:
    try:
        return os.path.commonpath(
            (os.path.normcase(str(path)), os.path.normcase(str(root)))
        ) == os.path.normcase(str(root))
    except ValueError:
        return False


def _safe_dataset_file(root: Path, value: str) -> tuple[Path | None, str | None]:
    if not value:
        return None, "filename is missing"
    relative = Path(value)
    windows_path = PureWindowsPath(value)
    if (
        relative.is_absolute()
        or windows_path.is_absolute()
        or windows_path.drive
        or ".." in relative.parts
        or ".." in windows_path.parts
    ):
        return None, "filename must be a relative path inside the dataset directory"
    try:
        resolved = (root / relative).resolve(strict=True)
    except (OSError, RuntimeError, ValueError) as error:
        return None, f"audio file is missing or unavailable: {error}"
    if not _inside(resolved, root) or not resolved.is_file():
        return None, "audio file escapes the dataset directory or is not a file"
    return resolved, None


def _is_esc50_reference(*values: str) -> bool:
    for value in values:
        text = (value or "").strip()
        if not text:
            continue
        name = PureWindowsPath(text).name
        if ESC50_FILE.fullmatch(name) or ESC50_SOURCE_ID.search(text):
            return True
        if "esc50" in text.casefold() or "esc-50" in text.casefold():
            return True
    return False


def _is_valid_url(value: str) -> bool:
    try:
        parsed = urlsplit(value)
    except ValueError:
        return False
    return (
        parsed.scheme.casefold() in {"http", "https"}
        and bool(parsed.netloc)
        and parsed.username is None
        and parsed.password is None
    )


def _read_tracker(path: Path) -> list[dict[str, str]]:
    try:
        with path.open("r", encoding="utf-8-sig", newline="") as source:
            reader = csv.DictReader(source)
            if reader.fieldnames != list(TRACKER_FIELDS):
                raise DatasetPreparationError("collection tracker columns are invalid")
            rows = list(reader)
    except DatasetPreparationError:
        raise
    except (OSError, UnicodeDecodeError, csv.Error) as error:
        raise DatasetPreparationError(f"cannot read collection tracker: {error}") from error
    if not rows:
        raise DatasetPreparationError("collection tracker has no slots")
    return rows


def _read_manifest(path: Path, tracker_rows: list[dict[str, str]]) -> dict:
    try:
        document = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, UnicodeDecodeError, json.JSONDecodeError) as error:
        raise DatasetPreparationError(f"cannot read batch manifest: {error}") from error
    if not isinstance(document, dict) or document.get("version") != 1:
        raise DatasetPreparationError("batch manifest must have version=1")
    sources = document.get("sources")
    if not isinstance(sources, list) or len(sources) != 40:
        raise DatasetPreparationError("batch manifest must have exactly 40 entries")

    tracker_slots: dict[str, list[dict[str, str]]] = {}
    for row in tracker_rows:
        tracker_slots.setdefault(row["recording_id"].casefold(), []).append(row)
    ids: set[str] = set()
    label_counts = {"cry": 0, "non_cry": 0}
    for index, row in enumerate(sources, start=1):
        if not isinstance(row, dict):
            raise DatasetPreparationError(f"manifest row {index} is not an object")
        recording_id = str(row.get("recording_id", "")).strip()
        label = str(row.get("label", "")).strip()
        if not recording_id or recording_id.casefold() in ids:
            raise DatasetPreparationError(
                f"manifest row {index} has a missing or duplicate recording ID"
            )
        ids.add(recording_id.casefold())
        if label not in label_counts:
            raise DatasetPreparationError(f"manifest row {index} has invalid label")
        label_counts[label] += 1
        slots = tracker_slots.get(recording_id.casefold(), [])
        if len(slots) != 1 or slots[0]["label"] != label:
            raise DatasetPreparationError(
                f"manifest row {index} does not match exactly one tracker slot"
            )
    if label_counts != {"cry": 20, "non_cry": 20}:
        raise DatasetPreparationError(
            "batch manifest must contain exactly 20 cry and 20 non_cry entries"
        )
    return document


def _is_blank_manifest_slot(row: dict) -> bool:
    required_empty = (
        "original_source_id",
        "source_url",
        "source_title",
        "creator",
        "license",
        "source_sha256",
        "excerpt_start_frame",
        "reviewed_by",
        "reviewed_on",
        "review_note",
    )
    return (
        all(not str(row.get(field, "")).strip() for field in required_empty)
        and row.get("source_file") == f"sources/{row.get('recording_id')}.wav"
        and all(
            str(row.get(field, "")).casefold() == "pending"
            for field in (
                "license_review_status",
                "independence_review_status",
                "label_review_status",
            )
        )
    )


def _fingerprint_audio(
    path: Path,
    include_samples: bool = False,
) -> AudioFingerprint:
    try:
        info = sf.info(str(path))
        if (
            info.channels not in (1, 2)
            or info.samplerate < 8_000
            or info.samplerate > MAX_SOURCE_RATE
            or info.frames < 2 * info.samplerate
            or info.duration > MAX_SOURCE_SECONDS
        ):
            raise DatasetPreparationError(
                "audio must be 1-2 channel, at least two seconds, "
                "8-192 kHz, and no longer than 180 seconds"
            )
        audio, rate = sf.read(str(path), dtype="float32", always_2d=True)
    except DatasetPreparationError:
        raise
    except (OSError, RuntimeError, ValueError, sf.LibsndfileError) as error:
        raise DatasetPreparationError(f"unsupported or unreadable audio: {error}") from error
    if rate != info.samplerate or audio.shape != (info.frames, info.channels):
        raise DatasetPreparationError("decoded audio dimensions do not match its header")
    if not np.isfinite(audio).all():
        raise DatasetPreparationError("audio contains non-finite samples")

    mono = audio.astype(np.float64).mean(axis=1)
    ratio = Fraction(SAMPLE_RATE, rate).limit_denominator()
    converted = resample_poly(mono, ratio.numerator, ratio.denominator)
    if converted.size < SAMPLE_COUNT:
        raise DatasetPreparationError("audio is shorter than the required two seconds")
    max_value = 32_767 / 32_768
    clipped_samples = int(np.count_nonzero((converted < -1.0) | (converted > max_value)))
    samples = np.rint(np.clip(converted, -1.0, max_value) * 32_768).astype("<i2")
    samples = np.ascontiguousarray(samples)
    pcm_sha256 = hashlib.sha256(samples.tobytes()).hexdigest()

    windows: set[str] = set()
    last_start = len(samples) - SAMPLE_COUNT
    first_window = samples[:SAMPLE_COUNT]
    centered_first = first_window.astype(np.float64) - float(np.mean(first_window))
    first_window_rms = float(np.sqrt(np.mean(centered_first * centered_first)))
    for start in range(0, last_start + 1, SAMPLE_COUNT // 2):
        window = samples[start:start + SAMPLE_COUNT]
        centered = window.astype(np.float64) - float(np.mean(window))
        if float(np.sqrt(np.mean(centered * centered))) < SILENCE_RMS_PCM16:
            continue
        windows.add(hashlib.sha256(window.tobytes()).hexdigest())
    return AudioFingerprint(
        pcm_sha256=pcm_sha256,
        two_second_windows=frozenset(windows),
        samples=samples if include_samples else None,
        sample_rate=SAMPLE_RATE,
        original_channels=info.channels,
        original_rate=rate,
        duration_seconds=info.duration,
        clipped_samples=clipped_samples,
        near_clip_samples=int(np.count_nonzero(np.abs(samples.astype(np.int32)) >= 32_760)),
        first_window_rms_pcm16=first_window_rms,
    )


def _local_audio_references(
    board_eval_dir: Path,
) -> tuple[set[str], set[str], list[str]]:
    audio_root = board_eval_dir.parent.parent / "audio"
    practice_ids: set[str] = set()
    practice_windows: set[str] = set()
    warnings: list[str] = []
    if not audio_root.is_dir():
        return practice_ids, practice_windows, warnings

    for path in sorted(audio_root.rglob("*.wav")):
        if path.stem.casefold().startswith("practice_"):
            practice_ids.add(path.stem.casefold())
        match = PRACTICE_ID.search(path.stem)
        if match:
            practice_ids.add(match.group(1).casefold())
        try:
            fingerprint = _fingerprint_audio(path)
        except DatasetPreparationError as error:
            warnings.append(
                f"local audio reference {path.name} could not be fingerprinted: {error}"
            )
            continue
        practice_windows.update(fingerprint.two_second_windows)
    return practice_ids, practice_windows, warnings


def _recording_reference_windows(
    board_eval_dir: Path,
    tracker_rows: list[dict[str, str]],
) -> tuple[set[str], list[str]]:
    windows: set[str] = set()
    warnings: list[str] = []
    recordings_root = (board_eval_dir / "recordings").resolve()
    for row in tracker_rows:
        filename = row.get("filename", "").strip()
        if not filename:
            continue
        relative = Path(filename)
        if (
            relative.is_absolute()
            or ".." in relative.parts
            or not relative.parts
            or relative.parts[0].casefold() != "recordings"
        ):
            warnings.append("tracker contains an unsafe recording path")
            continue
        try:
            path = (board_eval_dir / relative).resolve(strict=True)
        except (OSError, RuntimeError, ValueError):
            continue
        if not _inside(path, recordings_root) or not path.is_file():
            warnings.append("tracker recording escaped its local recordings directory")
            continue
        try:
            fingerprint = _fingerprint_audio(path)
        except DatasetPreparationError as error:
            warnings.append(f"existing recording {path.name} could not be fingerprinted: {error}")
            continue
        windows.update(fingerprint.two_second_windows)
    return windows, warnings


def _write_converted_source(
    source_path: Path,
    destination: Path,
    expected_pcm_sha256: str,
) -> str:
    destination.parent.mkdir(parents=True, exist_ok=True)
    if destination.exists():
        existing = _fingerprint_audio(destination)
        if existing.pcm_sha256 != expected_pcm_sha256:
            raise DatasetPreparationError(
                f"refusing to overwrite converted source {destination.name}"
            )
        return hashlib.sha256(destination.read_bytes()).hexdigest()

    fingerprint = _fingerprint_audio(source_path, include_samples=True)
    if fingerprint.pcm_sha256 != expected_pcm_sha256:
        raise DatasetPreparationError("source audio changed during import")
    if fingerprint.samples is None:
        raise DatasetPreparationError("converted PCM samples were not retained")
    temporary_path: Path | None = None
    try:
        with tempfile.NamedTemporaryFile(
            prefix=".source-",
            suffix=".wav",
            dir=destination.parent,
            delete=False,
        ) as temporary:
            temporary_path = Path(temporary.name)
        sf.write(
            str(temporary_path),
            fingerprint.samples,
            SAMPLE_RATE,
            format="WAV",
            subtype="PCM_16",
        )
        if destination.exists():
            raise DatasetPreparationError(
                f"refusing to overwrite converted source {destination.name}"
            )
        os.rename(temporary_path, destination)
    except (OSError, RuntimeError, ValueError, sf.LibsndfileError) as error:
        if temporary_path is not None:
            temporary_path.unlink(missing_ok=True)
        raise DatasetPreparationError(f"cannot write converted source: {error}") from error
    except DatasetPreparationError:
        if temporary_path is not None:
            temporary_path.unlink(missing_ok=True)
        raise
    return hashlib.sha256(destination.read_bytes()).hexdigest()


def _write_json_atomic(path: Path, document: dict) -> None:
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
            json.dump(document, temporary, indent=2)
            temporary.write("\n")
        os.replace(temporary_path, path)
    except (OSError, TypeError, ValueError) as error:
        if temporary_path is not None:
            temporary_path.unlink(missing_ok=True)
        raise DatasetPreparationError(f"cannot write local preparation file: {error}") from error


def _read_metadata(path: Path) -> tuple[list[dict[str, str]], list[str]]:
    try:
        with path.open("r", encoding="utf-8-sig", newline="") as source:
            reader = csv.DictReader(source)
            if not reader.fieldnames:
                raise DatasetPreparationError("metadata CSV has no header")
            normalized_headers = [field.strip().casefold() for field in reader.fieldnames]
            if len(set(normalized_headers)) != len(normalized_headers):
                raise DatasetPreparationError("metadata CSV has duplicate column names")
            missing_headers = sorted(set(METADATA_REQUIRED) - set(normalized_headers))
            if missing_headers:
                raise DatasetPreparationError(
                    "metadata CSV is missing required columns: "
                    + ", ".join(missing_headers)
                )
            header_map = dict(zip(normalized_headers, reader.fieldnames))
            rows = []
            for row_number, raw in enumerate(reader, start=2):
                values = {
                    field: (raw.get(header_map[field]) or "").strip()
                    for field in normalized_headers
                }
                rows.append({"_row_number": str(row_number), **values})
    except DatasetPreparationError:
        raise
    except (OSError, UnicodeDecodeError, csv.Error) as error:
        raise DatasetPreparationError(f"cannot read metadata CSV: {error}") from error
    return rows, normalized_headers


def _scan_audio_files(dataset_root: Path, excluded_root: Path) -> set[str]:
    found: set[str] = set()
    for path in dataset_root.rglob("*"):
        if path.suffix.casefold() not in AUDIO_SUFFIXES or not path.is_file():
            continue
        try:
            resolved = path.resolve(strict=True)
        except (OSError, RuntimeError, ValueError):
            continue
        if not _inside(resolved, dataset_root) or _inside(resolved, excluded_root):
            continue
        found.add(resolved.relative_to(dataset_root).as_posix().casefold())
    return found


def _manifest_current_counts(document: dict) -> tuple[dict[str, int], dict[str, int]]:
    filled = {"cry": 0, "non_cry": 0}
    blank = {"cry": 0, "non_cry": 0}
    for row in document["sources"]:
        label = row["label"]
        if str(row.get("original_source_id", "")).strip():
            filled[label] += 1
        elif _is_blank_manifest_slot(row):
            blank[label] += 1
    return filled, blank


def import_dataset(
    dataset_dir: Path,
    metadata_csv: Path,
    manifest_path: Path = DEFAULT_MANIFEST,
    tracker_path: Path = DEFAULT_TRACKER,
    report_path: Path = DEFAULT_IMPORT_REPORT,
) -> dict:
    dataset_root = Path(dataset_dir).resolve(strict=True)
    metadata_csv = Path(metadata_csv).resolve(strict=True)
    manifest_path = Path(manifest_path)
    tracker_path = Path(tracker_path)
    report_path = Path(report_path)
    if not dataset_root.is_dir():
        raise DatasetPreparationError("dataset path must be a directory")
    if not metadata_csv.is_file():
        raise DatasetPreparationError("metadata path must be a CSV file")
    if not _inside(metadata_csv, dataset_root):
        raise DatasetPreparationError("metadata CSV must be inside the dataset directory")

    tracker_rows = _read_tracker(tracker_path)
    document = _read_manifest(manifest_path, tracker_rows)
    metadata_rows, _ = _read_metadata(metadata_csv)
    board_eval_dir = tracker_path.parent.resolve()
    output_root = (board_eval_dir / CONVERTED_SOURCE_DIRECTORY).resolve()
    practice_ids, local_audio_windows, reference_warnings = _local_audio_references(
        board_eval_dir
    )
    prior_recording_windows, recording_warnings = _recording_reference_windows(
        board_eval_dir, tracker_rows
    )
    reference_warnings.extend(recording_warnings)

    tracker_sources: dict[str, list[dict[str, str]]] = {}
    for row in tracker_rows:
        source_id = row.get("original_source_id", "").strip().casefold()
        if source_id:
            tracker_sources.setdefault(source_id, []).append(row)
    manifest_sources: dict[str, dict] = {}
    for row in document["sources"]:
        source_id = str(row.get("original_source_id", "")).strip().casefold()
        if source_id:
            manifest_sources[source_id] = row

    root_audio = _scan_audio_files(dataset_root, output_root)
    listed_audio: set[str] = set()
    prepared_rows: list[dict] = []
    missing_provenance: list[dict] = []
    overlaps: list[dict] = []
    rejected: list[dict] = []
    source_audio_checks: list[dict] = []
    available_candidates: list[dict] = []
    duplicate_source_rows: dict[str, list[dict]] = {}
    duplicate_file_rows: dict[str, list[dict]] = {}

    for raw in metadata_rows:
        row_number = int(raw["_row_number"])
        filename = raw.get("filename", "")
        source_id = raw.get("original_source_id", "")
        label = raw.get("label", "").casefold()
        source_url = raw.get("source_url", "")
        row = {
            "row_number": row_number,
            "filename": filename,
            "source_id": source_id,
            "label": label,
            "creator": raw.get("creator", ""),
            "source_url": source_url,
            "license": raw.get("license", ""),
            "source_title": raw.get("source_title", ""),
            "path": None,
            "relative_path": "",
            "issues": [],
            "fingerprint": None,
            "overlap_reasons": [],
        }
        missing_fields = [
            field for field in ("original_source_id", "label", "creator", "source_url", "license")
            if not raw.get(field, "").strip()
        ]
        if missing_fields:
            missing_provenance.append({
                "row": row_number,
                "filename": filename,
                "missing_fields": missing_fields,
            })
            row["issues"].append("missing_required_metadata")
        if label not in {"cry", "non_cry"}:
            row["issues"].append("invalid_label")
        if source_url and not _is_valid_url(source_url):
            row["issues"].append("invalid_source_url")
            if not any(item["row"] == row_number for item in missing_provenance):
                missing_provenance.append({
                    "row": row_number,
                    "filename": filename,
                    "missing_fields": ["source_url (invalid)"],
                })
        resolved, path_error = _safe_dataset_file(dataset_root, filename)
        if path_error:
            row["issues"].append(path_error)
        else:
            row["path"] = resolved
            row["relative_path"] = resolved.relative_to(dataset_root).as_posix()
            listed_audio.add(row["relative_path"].casefold())
            duplicate_file_rows.setdefault(
                os.path.normcase(str(resolved)), []
            ).append(row)
        if source_id:
            duplicate_source_rows.setdefault(source_id.casefold(), []).append(row)
        prepared_rows.append(row)

    for relative_name in sorted(root_audio - listed_audio):
        rejected.append({
            "filename": relative_name,
            "reason": "missing_metadata_row",
        })

    for source_id, matches in duplicate_source_rows.items():
        if len(matches) > 1:
            for row in matches:
                row["issues"].append("duplicate_original_source_id_in_metadata")
                overlaps.append({
                    "filename": row["filename"],
                    "source_id": row["source_id"],
                    "reasons": ["duplicate_original_source_id_in_metadata"],
                })
    for matches in duplicate_file_rows.values():
        if len(matches) > 1:
            for row in matches:
                row["issues"].append("duplicate_file_reference_in_metadata")

    for row in prepared_rows:
        if row["issues"]:
            rejected.append({
                "filename": row["filename"] or f"metadata-row-{row['row_number']}",
                "reason": sorted(set(row["issues"])),
            })
            continue

        if _is_esc50_reference(row["filename"], row["source_id"], row["source_url"]):
            row["issues"].append("esc50_training_validation_source_excluded")
            overlaps.append({
                "filename": row["filename"],
                "source_id": row["source_id"],
                "reasons": ["ESC-50 source excluded without opening any fold files"],
            })
        if Path(row["filename"]).name.casefold().startswith("practice_"):
            row["issues"].append("practice_recording_not_independent")
            overlaps.append({
                "filename": row["filename"],
                "source_id": row["source_id"],
                "reasons": ["practice recording filename"],
            })
        if row["source_id"].casefold() in practice_ids:
            row["issues"].append("practice_source_id_overlap")
            overlaps.append({
                "filename": row["filename"],
                "source_id": row["source_id"],
                "reasons": ["source ID matches a known practice recording"],
            })
        if row["issues"]:
            rejected.append({
                "filename": row["filename"],
                "reason": sorted(set(row["issues"])),
            })
            continue
        current_row = manifest_sources.get(row["source_id"].casefold())
        if current_row is not None:
            if current_row["label"] != row["label"]:
                row["issues"].append("source_id_already_in_manifest_with_different_label")
                rejected.append({
                    "filename": row["filename"],
                    "reason": ["source_id_already_in_manifest_with_different_label"],
                })
                overlaps.append({
                    "filename": row["filename"],
                    "source_id": row["source_id"],
                    "reasons": ["source ID is already assigned to the opposite class"],
                })
                continue
            row["already_in_manifest"] = True
            row["existing_recording_id"] = current_row["recording_id"]
            continue
        if row["source_id"].casefold() in tracker_sources:
            row["issues"].append("source_id_already_used_in_tracker")
            overlaps.append({
                "filename": row["filename"],
                "source_id": row["source_id"],
                "reasons": ["original source ID already appears in collection tracker"],
            })
        if NUMERIC_ESC50_ID.fullmatch(row["source_id"]):
            overlaps.append({
                "filename": row["filename"],
                "source_id": row["source_id"],
                "reasons": ["numeric source ID requires manual ESC-50 overlap review"],
            })
        if row["issues"]:
            rejected.append({
                "filename": row["filename"],
                "reason": sorted(set(row["issues"])),
            })
            continue

        try:
            fingerprint = _fingerprint_audio(row["path"])
        except DatasetPreparationError as error:
            row["issues"].append(str(error))
            rejected.append({
                "filename": row["filename"],
                "reason": sorted(set(row["issues"])),
            })
            continue
        source_audio_checks.append({
            "filename": row["filename"],
            "original_channels": fingerprint.original_channels,
            "original_sample_rate": fingerprint.original_rate,
            "duration_seconds": round(fingerprint.duration_seconds, 3),
            "converted_format": "mono PCM16 WAV, 16000 Hz",
            "first_two_second_rms_pcm16": round(
                fingerprint.first_window_rms_pcm16, 3
            ),
            "signal_level": (
                "above_floor"
                if fingerprint.first_window_rms_pcm16 >= SILENCE_RMS_PCM16
                else "silent_or_below_floor"
            ),
            "near_clip_sample_count": fingerprint.near_clip_samples,
            "near_clipping": (
                "human_review"
                if fingerprint.near_clip_samples
                else "no_near_clip_detected"
            ),
            "conversion_clipped_sample_count": fingerprint.clipped_samples,
            "as2f_crc": "checked only during RT-Spark microphone capture",
        })
        if fingerprint.first_window_rms_pcm16 < SILENCE_RMS_PCM16:
            row["issues"].append("silent_first_two_seconds")
            rejected.append({
                "filename": row["filename"],
                "reason": ["silent_first_two_seconds"],
            })
            continue
        row["fingerprint"] = fingerprint
        overlap_reasons = []
        if fingerprint.two_second_windows & local_audio_windows:
            overlap_reasons.append("exact_audio_overlap_with_local_audio_reference")
        if fingerprint.two_second_windows & prior_recording_windows:
            overlap_reasons.append("exact_audio_overlap_with_existing_board_recording")
        if overlap_reasons:
            row["issues"].extend(overlap_reasons)
            row["overlap_reasons"].extend(overlap_reasons)
            overlaps.append({
                "filename": row["filename"],
                "source_id": row["source_id"],
                "reasons": overlap_reasons,
            })
        else:
            available_candidates.append(row)

    hash_groups: dict[str, list[dict]] = {}
    window_groups: dict[str, list[dict]] = {}
    for row in available_candidates:
        fingerprint = row["fingerprint"]
        hash_groups.setdefault(fingerprint.pcm_sha256, []).append(row)
        for window_hash in fingerprint.two_second_windows:
            window_groups.setdefault(window_hash, []).append(row)
    duplicate_rows: set[int] = set()
    for group in list(hash_groups.values()) + list(window_groups.values()):
        distinct_rows = {row["row_number"] for row in group}
        if len(distinct_rows) > 1:
            duplicate_rows.update(distinct_rows)
    if duplicate_rows:
        filtered = []
        for row in available_candidates:
            if row["row_number"] in duplicate_rows:
                row["issues"].append("exact_duplicate_audio_in_dataset")
                overlaps.append({
                    "filename": row["filename"],
                    "source_id": row["source_id"],
                    "reasons": ["exact duplicate decoded audio in imported dataset"],
                })
                rejected.append({
                    "filename": row["filename"],
                    "reason": ["exact_duplicate_audio_in_dataset"],
                })
            else:
                filtered.append(row)
        available_candidates = filtered

    filled_counts, _ = _manifest_current_counts(document)
    slots: dict[str, list[dict]] = {"cry": [], "non_cry": []}
    for row in document["sources"]:
        if _is_blank_manifest_slot(row):
            slots[row["label"]].append(row)

    available_by_label = {
        label: sum(row["label"] == label for row in available_candidates)
        for label in ("cry", "non_cry")
    }
    existing_by_label = {
        label: filled_counts[label]
        for label in ("cry", "non_cry")
    }
    selected_rows: list[tuple[dict, dict]] = []
    for label in ("cry", "non_cry"):
        source_candidates = [
            row for row in available_candidates if row["label"] == label
        ]
        for source_row, slot in zip(source_candidates, slots[label]):
            selected_rows.append((source_row, slot))

    added: list[dict] = []
    for source_row, slot in selected_rows:
        fingerprint: AudioFingerprint = source_row["fingerprint"]
        destination = (
            board_eval_dir
            / CONVERTED_SOURCE_DIRECTORY
            / f"{fingerprint.pcm_sha256}.wav"
        )
        try:
            source_sha256 = _write_converted_source(
                source_row["path"],
                destination,
                fingerprint.pcm_sha256,
            )
        except DatasetPreparationError as error:
            rejected.append({
                "filename": source_row["filename"],
                "reason": [str(error)],
            })
            continue

        slot.update({
            "original_source_id": source_row["source_id"],
            "source_url": source_row["source_url"],
            "source_title": source_row["source_title"],
            "creator": source_row["creator"],
            "license": source_row["license"],
            "source_file": (
                f"{CONVERTED_SOURCE_DIRECTORY}/{destination.name}"
            ),
            "source_sha256": source_sha256,
            "excerpt_start_frame": 0,
            "license_review_status": "pending",
            "independence_review_status": "pending",
            "label_review_status": "pending",
            "reviewed_by": "",
            "reviewed_on": "",
            "review_note": (
                "Imported locally; license, source independence, and label "
                "require human review."
            ),
        })
        added.append({
            "recording_id": slot["recording_id"],
            "filename": source_row["filename"],
            "source_id": source_row["source_id"],
            "converted_file": destination.relative_to(board_eval_dir).as_posix(),
            "review_status": "pending",
        })

    if added:
        _write_json_atomic(manifest_path, document)

    available_by_label = {
        label: available_by_label[label] + existing_by_label[label]
        for label in ("cry", "non_cry")
    }
    remaining = {
        label: max(0, 20 - filled_counts[label] - sum(
            item["recording_id"].startswith(f"{label}_") for item in added
        ))
        for label in ("cry", "non_cry")
    }
    rejected_paths = {str(item["filename"]).casefold() for item in rejected}
    report = {
        "version": 1,
        "state": "prepared",
        "dataset_directory_name": dataset_root.name,
        "metadata_filename": metadata_csv.name,
        "training_validation_overlap_policy": (
            "All ESC-50 references are excluded using source metadata only; "
            "no ESC-50 audio or fold files are opened."
        ),
        "source_files_scanned": len(root_audio),
        "available_sources": available_by_label,
        "accepted_files": len(added),
        "source_audio_checks": source_audio_checks,
        "already_prepared_files": sum(
            bool(row.get("already_in_manifest")) for row in prepared_rows
        ),
        "rejected_files": len(rejected_paths),
        "rejected_items": rejected,
        "missing_licensing_or_provenance": missing_provenance,
        "possible_training_practice_overlaps": overlaps,
        "unselected_valid_files": max(
            0,
            len(available_candidates) - len(added),
        ),
        "source_slots_remaining": remaining,
        "board_recordings_remaining": _board_recordings_remaining(
            tracker_rows, board_eval_dir
        ),
        "human_review_required": len(added),
        "reference_warnings": reference_warnings,
        "manifest_updated": bool(added),
    }
    _write_json_atomic(report_path, report)
    return report


def _board_recordings_remaining(
    tracker_rows: list[dict[str, str]],
    board_eval_dir: Path,
) -> dict[str, int]:
    accepted = {"cry": 0, "non_cry": 0}
    for row in tracker_rows:
        label = row.get("label", "")
        filename = row.get("filename", "").strip()
        if (
            label not in accepted
            or not filename
            or row.get("audio_quality_status", "").casefold() != "approved"
            or row.get("uniqueness_status", "").casefold() != "unique"
        ):
            continue
        relative = Path(filename)
        if relative.is_absolute() or ".." in relative.parts:
            continue
        if (board_eval_dir / relative).is_file():
            accepted[label] += 1
    return {
        label: max(0, 20 - accepted[label])
        for label in ("cry", "non_cry")
    }


def validate_readiness(
    manifest_path: Path = DEFAULT_MANIFEST,
    tracker_path: Path = DEFAULT_TRACKER,
    report_path: Path = DEFAULT_READINESS_REPORT,
) -> dict:
    from ml.batch_audio_collection import validate_manifest

    manifest_path = Path(manifest_path)
    tracker_path = Path(tracker_path)
    tracker_rows = _read_tracker(tracker_path)
    document = _read_manifest(manifest_path, tracker_rows)
    validation = validate_manifest(manifest_path, tracker_path)
    board_eval_dir = tracker_path.parent.resolve()
    practice_ids, local_audio_windows, warnings = _local_audio_references(
        board_eval_dir
    )
    recording_windows, recording_warnings = _recording_reference_windows(
        board_eval_dir, tracker_rows
    )
    warnings.extend(recording_warnings)

    overlaps: list[dict] = []
    missing_provenance: list[dict] = []
    file_counts = {"cry": 0, "non_cry": 0}
    populated_counts = {"cry": 0, "non_cry": 0}
    fingerprints_by_recording: list[tuple[str, str, AudioFingerprint]] = []
    for row in document["sources"]:
        source_id = str(row.get("original_source_id", "")).strip()
        label = row["label"]
        if not source_id:
            continue
        populated_counts[label] += 1
        missing_fields = [
            field for field in ("creator", "source_url", "license")
            if not str(row.get(field, "")).strip()
        ]
        if not _is_valid_url(str(row.get("source_url", ""))):
            missing_fields.append("source_url (invalid)")
        if missing_fields:
            missing_provenance.append({
                "recording_id": row["recording_id"],
                "missing_fields": missing_fields,
            })
        if _is_esc50_reference(
            str(row.get("source_file", "")),
            source_id,
            str(row.get("source_url", "")),
        ):
            overlaps.append({
                "recording_id": row["recording_id"],
                "source_id": source_id,
                "reasons": ["ESC-50 source excluded without opening any fold files"],
            })
        if source_id.casefold() in practice_ids:
            overlaps.append({
                "recording_id": row["recording_id"],
                "source_id": source_id,
                "reasons": ["source ID matches a known practice recording"],
            })
        tracker_source_ids = [
            tracker_row
            for tracker_row in tracker_rows
            if tracker_row.get("original_source_id", "").strip().casefold()
            == source_id.casefold()
            and tracker_row.get("recording_id", "").casefold()
            != row["recording_id"].casefold()
        ]
        if tracker_source_ids:
            overlaps.append({
                "recording_id": row["recording_id"],
                "source_id": source_id,
                "reasons": ["source ID is used by another tracker recording"],
            })
        source_file = str(row.get("source_file", ""))
        relative = Path(source_file)
        if (
            relative.parts
            and not relative.is_absolute()
            and ".." not in relative.parts
            and (board_eval_dir / relative).is_file()
        ):
            try:
                fingerprint = _fingerprint_audio(board_eval_dir / relative)
            except DatasetPreparationError:
                fingerprint = None
            if fingerprint is not None:
                file_counts[label] += 1
                fingerprints_by_recording.append((
                    row["recording_id"],
                    source_id,
                    fingerprint,
                ))
                reasons = []
                if fingerprint.two_second_windows & local_audio_windows:
                    reasons.append("exact_audio_overlap_with_local_audio_reference")
                if fingerprint.two_second_windows & recording_windows:
                    reasons.append("exact_audio_overlap_with_existing_board_recording")
                if reasons:
                    overlaps.append({
                        "recording_id": row["recording_id"],
                        "source_id": source_id,
                        "reasons": reasons,
                    })

    exact_pcm_groups: dict[str, list[tuple[str, str, AudioFingerprint]]] = {}
    exact_window_groups: dict[str, list[tuple[str, str, AudioFingerprint]]] = {}
    for item in fingerprints_by_recording:
        exact_pcm_groups.setdefault(item[2].pcm_sha256, []).append(item)
        for window_hash in item[2].two_second_windows:
            exact_window_groups.setdefault(window_hash, []).append(item)
    duplicate_recordings: set[str] = set()
    for group in list(exact_pcm_groups.values()) + list(exact_window_groups.values()):
        recording_ids = {item[0] for item in group}
        if len(recording_ids) > 1:
            duplicate_recordings.update(recording_ids)
    for recording_id in sorted(duplicate_recordings):
        overlaps.append({
            "recording_id": recording_id,
            "reasons": ["exact decoded audio overlaps another manifest source"],
        })

    if overlaps:
        overlaps = list({
            (item["recording_id"], tuple(item["reasons"])): item
            for item in overlaps
        }.values())
    source_remaining = {
        label: max(0, 20 - file_counts[label])
        for label in ("cry", "non_cry")
    }
    pending_review = sum(
        bool(row.get("original_source_id"))
        and any(
            row.get(field, "").casefold() != "approved"
            for field in (
                "license_review_status",
                "independence_review_status",
                "label_review_status",
            )
        )
        for row in document["sources"]
    )
    report = {
        "version": 1,
        "state": "ready" if validation.ready and not overlaps else "blocked",
        "ready_for_capture": bool(validation.ready and not overlaps),
        "manifest_entries": len(document["sources"]),
        "available_sources": file_counts,
        "populated_source_metadata": populated_counts,
        "accepted_board_recordings_remaining": _board_recordings_remaining(
            tracker_rows, board_eval_dir
        ),
        "remaining_source_requirements": source_remaining,
        "accepted_files": None,
        "rejected_files": None,
        "missing_licensing_or_provenance": missing_provenance,
        "possible_training_practice_overlaps": overlaps,
        "pending_human_reviews": pending_review,
        "validation_errors": list(validation.errors),
        "review_rejections": list(validation.rejected_sources),
        "reference_warnings": warnings,
        "fold5_accessed": False,
        "cnn_inference_run": False,
    }
    try:
        prior_import = json.loads(
            (board_eval_dir / "dataset_import_report.json").read_text(
                encoding="utf-8"
            )
        )
        report["accepted_files"] = prior_import.get("accepted_files", 0)
        report["rejected_files"] = prior_import.get("rejected_files", 0)
    except (OSError, UnicodeDecodeError, json.JSONDecodeError):
        report["accepted_files"] = 0
        report["rejected_files"] = 0
    _write_json_atomic(Path(report_path), report)
    return report
