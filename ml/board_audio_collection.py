"""Initialize and validate the local independent board-audio collection tracker."""

import argparse
import csv
from dataclasses import dataclass
import hashlib
import os
from pathlib import Path, PureWindowsPath
import sys
from urllib.parse import urlsplit

import soundfile as sf


DEFAULT_TRACKER = Path("data") / "ml" / "board_eval" / "collection_tracker.csv"
RECORDINGS_DIRECTORY = "recordings"
REQUIRED_PER_CLASS = 20
MAX_TRACKER_ROWS = 1_000
SAMPLE_RATE = 16_000
SAMPLE_COUNT = 32_000

TRACKER_FIELDS = (
    "recording_id",
    "filename",
    "original_source_id",
    "source_url",
    "creator",
    "license",
    "label",
    "audio_quality_status",
    "uniqueness_status",
)
LABELS = frozenset({"cry", "non_cry"})
QUALITY_STATUSES = frozenset({"pending", "approved", "rejected"})
UNIQUENESS_STATUSES = frozenset({"pending", "unique", "duplicate"})


@dataclass(frozen=True)
class ValidationReport:
    row_count: int
    eligible_counts: dict[str, int]
    errors: tuple[str, ...]

    @property
    def valid(self) -> bool:
        return not self.errors


class CollectionTrackerError(Exception):
    """The local collection tracker cannot be initialized or validated."""


def _initial_rows() -> list[dict[str, str]]:
    rows = []
    for label, prefix in (("cry", "cry"), ("non_cry", "non_cry")):
        for index in range(1, REQUIRED_PER_CLASS + 1):
            rows.append({
                "recording_id": f"{prefix}_{index:03d}",
                "filename": "",
                "original_source_id": "",
                "source_url": "",
                "creator": "",
                "license": "",
                "label": label,
                "audio_quality_status": "pending",
                "uniqueness_status": "pending",
            })
    return rows


def initialize_tracker(path: Path = DEFAULT_TRACKER) -> None:
    path = Path(path)
    try:
        path.parent.mkdir(parents=True, exist_ok=True)
        with path.open("x", encoding="utf-8", newline="") as destination:
            writer = csv.DictWriter(destination, fieldnames=TRACKER_FIELDS)
            writer.writeheader()
            writer.writerows(_initial_rows())
    except FileExistsError as error:
        raise CollectionTrackerError(f"refusing to overwrite tracker: {path}") from error
    except OSError as error:
        raise CollectionTrackerError(f"cannot initialize tracker: {error}") from error


def _source_url_is_valid(value: str) -> bool:
    if value.startswith("local-consent:"):
        return bool(value.removeprefix("local-consent:").strip())
    try:
        parsed = urlsplit(value)
    except ValueError:
        return False
    return parsed.scheme in {"http", "https"} and bool(parsed.netloc)


def _recording_path(tracker_path: Path, filename: str) -> tuple[Path | None, str | None]:
    if not filename:
        return None, "filename is missing"
    relative = Path(filename)
    windows_path = PureWindowsPath(filename)
    if (relative.is_absolute() or windows_path.is_absolute() or windows_path.drive or
            ".." in relative.parts or ".." in windows_path.parts):
        return None, "filename must be a relative path under the tracker directory"
    if not relative.parts or relative.parts[0].casefold() != RECORDINGS_DIRECTORY:
        return None, f"filename must be under {RECORDINGS_DIRECTORY}/"
    if relative.suffix.casefold() != ".wav":
        return None, "filename must reference a WAV file"
    if relative.stem.casefold().startswith("practice_"):
        return None, "practice recordings cannot be independent samples"

    root = tracker_path.parent.resolve()
    try:
        resolved = (root / relative).resolve(strict=True)
        common = os.path.commonpath(
            (os.path.normcase(str(root)), os.path.normcase(str(resolved)))
        )
    except (OSError, RuntimeError, ValueError) as error:
        return None, f"recording file is missing or unavailable: {error}"
    if common != os.path.normcase(str(root)) or not resolved.is_file():
        return None, "recording path escapes the tracker directory or is not a file"
    return resolved, None


def _validate_wav(path: Path) -> tuple[str | None, str | None]:
    try:
        info = sf.info(str(path))
        if (info.format != "WAV" or info.subtype != "PCM_16" or info.channels != 1 or
                info.samplerate != SAMPLE_RATE or info.frames != SAMPLE_COUNT):
            return None, (
                "WAV must be mono 16 kHz PCM16 with exactly 32000 samples"
            )
        pcm, rate = sf.read(str(path), dtype="int16", always_2d=True)
    except (OSError, RuntimeError, ValueError) as error:
        return None, f"WAV is unreadable: {error}"
    if rate != SAMPLE_RATE or pcm.shape != (SAMPLE_COUNT, 1):
        return None, "WAV read returned incomplete or invalid audio dimensions"
    digest = hashlib.sha256(
        pcm[:, 0].astype("<i2", copy=False).tobytes()
    ).hexdigest()
    return digest, None


def validate_tracker(path: Path = DEFAULT_TRACKER) -> ValidationReport:
    path = Path(path)
    errors = []
    try:
        with path.open("r", encoding="utf-8-sig", newline="") as source:
            reader = csv.DictReader(source)
            if reader.fieldnames != list(TRACKER_FIELDS):
                raise CollectionTrackerError(
                    "tracker columns do not match the required collection schema"
                )
            rows = list(reader)
    except CollectionTrackerError:
        raise
    except (OSError, UnicodeDecodeError, csv.Error) as error:
        raise CollectionTrackerError(f"cannot read tracker: {error}") from error

    if not rows:
        raise CollectionTrackerError("tracker contains no recording slots")
    if len(rows) > MAX_TRACKER_ROWS:
        raise CollectionTrackerError(f"tracker exceeds {MAX_TRACKER_ROWS} rows")

    eligible_counts = {"cry": 0, "non_cry": 0}
    seen_recording_ids = set()
    seen_source_ids = {}
    seen_filenames = set()
    seen_pcm = {}

    for row_number, row in enumerate(rows, start=2):
        prefix = f"row {row_number}"
        if None in row:
            errors.append(f"{prefix}: too many CSV fields")
            continue
        values = {key: (row.get(key) or "").strip() for key in TRACKER_FIELDS}
        row_errors_before = len(errors)

        recording_id = values["recording_id"]
        normalized_id = recording_id.casefold()
        if not recording_id:
            errors.append(f"{prefix}: recording ID is missing")
        elif normalized_id in seen_recording_ids:
            errors.append(f"{prefix}: duplicate recording ID {recording_id}")
        else:
            seen_recording_ids.add(normalized_id)
        if normalized_id.startswith("practice_"):
            errors.append(f"{prefix}: practice recordings cannot be independent samples")

        label = values["label"]
        if label not in LABELS:
            errors.append(f"{prefix}: invalid label {label!r}; expected cry or non_cry")

        source_id = values["original_source_id"]
        source_url = values["source_url"]
        creator = values["creator"]
        license_name = values["license"]
        for field_name, field_value in (
            ("original source ID", source_id),
            ("source URL", source_url),
            ("creator", creator),
            ("license", license_name),
        ):
            if not field_value:
                errors.append(f"{prefix}: missing provenance field {field_name}")
        if source_url and not _source_url_is_valid(source_url):
            errors.append(
                f"{prefix}: source URL must be http(s) or local-consent:<reference>"
            )
        if source_id:
            normalized_source_id = source_id.casefold()
            if normalized_source_id in seen_source_ids:
                errors.append(
                    f"{prefix}: duplicate source ID {source_id} "
                    f"(first used by {seen_source_ids[normalized_source_id]})"
                )
            else:
                seen_source_ids[normalized_source_id] = recording_id or prefix

        quality_status = values["audio_quality_status"].casefold()
        uniqueness_status = values["uniqueness_status"].casefold()
        if quality_status not in QUALITY_STATUSES:
            errors.append(f"{prefix}: invalid audio quality status {quality_status!r}")
        if uniqueness_status not in UNIQUENESS_STATUSES:
            errors.append(f"{prefix}: invalid uniqueness status {uniqueness_status!r}")
        if quality_status == "approved" and uniqueness_status != "unique":
            errors.append(f"{prefix}: approved recording must have uniqueness status 'unique'")

        filename_key = values["filename"].casefold()
        if filename_key and filename_key in seen_filenames:
            errors.append(f"{prefix}: duplicate filename {values['filename']}")
        elif filename_key:
            seen_filenames.add(filename_key)

        resolved_path, path_error = _recording_path(path, values["filename"])
        pcm_hash = None
        if path_error:
            errors.append(f"{prefix}: {path_error}")
        else:
            pcm_hash, wav_error = _validate_wav(resolved_path)
            if wav_error:
                errors.append(f"{prefix}: {wav_error}")
            elif pcm_hash in seen_pcm:
                errors.append(
                    f"{prefix}: duplicate decoded audio also used by "
                    f"{seen_pcm[pcm_hash]}"
                )
            else:
                seen_pcm[pcm_hash] = recording_id or prefix

        if (len(errors) == row_errors_before and label in LABELS and
                quality_status == "approved" and uniqueness_status == "unique"):
            eligible_counts[label] += 1

    for label, count in eligible_counts.items():
        if count < REQUIRED_PER_CLASS:
            errors.append(
                f"only {count} eligible {label} recordings; "
                f"at least {REQUIRED_PER_CLASS} are required"
            )
    return ValidationReport(len(rows), eligible_counts, tuple(errors))


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--init", action="store_true",
                      help="create 20 cry and 20 non-cry blank slots")
    mode.add_argument("--validate", action="store_true",
                      help="validate the local tracker and its WAV files")
    args = parser.parse_args()

    try:
        if args.init:
            initialize_tracker()
            print(f"Created local collection tracker: {DEFAULT_TRACKER}")
            print("No recordings were collected or modified.")
            return 0

        report = validate_tracker()
    except CollectionTrackerError as error:
        print(f"Collection tracker error: {error}", file=sys.stderr)
        return 2

    print(
        f"Tracker rows={report.row_count} eligible_cry={report.eligible_counts['cry']} "
        f"eligible_non_cry={report.eligible_counts['non_cry']}"
    )
    if report.valid:
        print("Tracker validation passed. This does not authorize CNN evaluation.")
        return 0

    print(f"Tracker validation failed with {len(report.errors)} issue(s):")
    for message in report.errors[:25]:
        print(f"- {message}")
    if len(report.errors) > 25:
        print(f"- ... {len(report.errors) - 25} additional issue(s)")
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
