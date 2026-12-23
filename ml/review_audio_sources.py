"""Listen to imported audio sources and record human label decisions only."""

import argparse
import csv
from datetime import date
import hashlib
import json
import math
import os
from pathlib import Path
import tempfile
from urllib.parse import urlsplit
import wave

import numpy as np
from scipy.signal import resample_poly

from ml.batch_audio_collection import (
    DEFAULT_MANIFEST,
    DEFAULT_TRACKER,
    BatchCollectionError,
    _play_wav_windows,
    read_source_excerpt,
    validate_manifest,
)
from ml.board_dataset_import import DatasetPreparationError, validate_readiness


class AudioReviewError(Exception):
    """Review preflight, playback, or safe manifest update failed."""


LICENSE_CATALOG = {
    "donateacry": {
        "csvs": (
            Path("sources") / "donateacry_staging" / "metadata.csv",
            Path("sources") / "donateacry_replacement_staging" / "metadata.csv",
        ),
        "source_host": "github.com",
        "source_path": "/gveres/donateacry-corpus",
        "expected_terms": (
            "open database license 1.0",
            "database contents license 1.0",
        ),
        "evidence": "Donate-a-Cry corpus README (ODbL database / DbCL contents)",
        "evidence_urls": ("https://github.com/gveres/donateacry-corpus",),
    },
    "mini_speech_commands": {
        "csv": Path("sources") / "mini_speech_commands_staging" / "metadata.csv",
        "source_host": "www.tensorflow.org",
        "source_path": "/tutorials/audio/simple_audio",
        "expected_terms": ("cc by 4.0",),
        "evidence": "Google Speech Commands release (CC BY 4.0); TensorFlow identifies the mini archive",
        "evidence_urls": (
            "https://research.google/blog/launching-the-speech-commands-dataset/",
            "https://www.tensorflow.org/tutorials/audio/simple_audio",
        ),
    },
}

METADATA_COMPARE_FIELDS = (
    "original_source_id",
    "label",
    "creator",
    "source_url",
    "license",
    "source_title",
)
PLAYBACK_SAMPLE_RATE = 48_000
PLAYBACK_TARGET_PEAK_DBFS = -9.0
PLAYBACK_MAX_BOOST_DB = 12.0


def _dataset_key(source: dict) -> str | None:
    source_id = str(source.get("original_source_id", "")).casefold()
    parsed = urlsplit(str(source.get("source_url", "")))
    host = (parsed.hostname or "").casefold()
    path = parsed.path.rstrip("/").casefold()
    if source_id.startswith("mini_speech_commands:"):
        return "mini_speech_commands"
    if host == "github.com" and path == "/gveres/donateacry-corpus":
        return "donateacry"
    if host in {"tensorflow.org", "www.tensorflow.org"} and path == "/tutorials/audio/simple_audio":
        return "mini_speech_commands"
    return None


def _license_check(source: dict, board_eval_dir: Path) -> dict:
    """Compare local metadata with documented source/license statements.

    This is a consistency check only. It intentionally never approves a license.
    """
    dataset_key = _dataset_key(source)
    if dataset_key is None:
        return {
            "dataset": "unrecognized",
            "status": "unverified",
            "metadata_csv": "",
            "evidence": "No matching documented dataset rule",
            "details": ["source URL or original source ID is not recognized"],
            "license_review_status": "pending",
        }

    rule = LICENSE_CATALOG[dataset_key]
    metadata_paths = [
        board_eval_dir / relative_path
        for relative_path in rule.get("csvs", (rule.get("csv"),))
        if relative_path is not None
    ]
    result = {
        "dataset": dataset_key,
        "status": "unverified",
        "metadata_csv": "; ".join(str(path) for path in metadata_paths),
        "evidence": rule["evidence"],
        "evidence_urls": rule["evidence_urls"],
        "details": [],
        "warnings": [],
        "license_review_status": str(source.get("license_review_status", "pending")),
    }
    parsed = urlsplit(str(source.get("source_url", "")))
    if (
        (parsed.hostname or "").casefold() != rule["source_host"]
        or parsed.path.rstrip("/").casefold() != rule["source_path"]
    ):
        result["details"].append("source URL does not match the known dataset reference")

    rows = []
    metadata_errors = []
    for metadata_path in metadata_paths:
        try:
            with metadata_path.open("r", encoding="utf-8-sig", newline="") as handle:
                reader = csv.DictReader(handle)
                rows.extend(
                    {str(key): (value or "").strip() for key, value in row.items()}
                    for row in reader
                    if row.get("original_source_id", "").strip().casefold()
                    == str(source.get("original_source_id", "")).strip().casefold()
                )
        except (OSError, UnicodeDecodeError, csv.Error) as error:
            metadata_errors.append(f"{metadata_path}: {error}")

    if len(rows) != 1:
        if metadata_errors:
            result["details"].append(
                "metadata CSV unavailable: " + "; ".join(metadata_errors)
            )
        result["details"].append(
            f"expected one matching metadata row; found {len(rows)}"
        )
        return result

    if metadata_errors:
        result["warnings"].append(
            "one alternate metadata CSV was unavailable, but the matching row was found"
        )

    metadata = rows[0]
    differences = [
        field for field in METADATA_COMPARE_FIELDS
        if str(source.get(field, "")).strip() != metadata.get(field, "").strip()
    ]
    if differences:
        result["details"].append(
            "manifest differs from metadata CSV fields: " + ", ".join(differences)
        )

    license_text = str(source.get("license", "")).casefold()
    missing_terms = [term for term in rule["expected_terms"] if term not in license_text]
    if missing_terms:
        result["details"].append(
            "license statement is missing expected terms: " + ", ".join(missing_terms)
        )

    if not result["details"]:
        result["status"] = "metadata_matches_documented_statement"
        result["details"].append(
            "source URL, metadata CSV row, and expected license text match; "
            "specific rights and attribution still need human review"
        )
    return result


def _read_manifest_document(path: Path) -> tuple[bytes, dict]:
    try:
        raw = path.read_bytes()
        document = json.loads(raw.decode("utf-8"))
    except (OSError, UnicodeDecodeError, json.JSONDecodeError) as error:
        raise AudioReviewError(f"cannot read source manifest: {error}") from error
    if not isinstance(document, dict) or not isinstance(document.get("sources"), list):
        raise AudioReviewError("source manifest must contain a sources list")
    return raw, document


def _dbfs(value: float) -> float:
    return 20.0 * math.log10(max(float(value), 1e-9) / 32_768.0)


def _create_review_playback_copy(source) -> tuple[Path, dict]:
    """Create a temporary device-rate, level-limited copy; never edit source WAV."""
    try:
        pcm, channels, sample_rate = read_source_excerpt(source)
    except BatchCollectionError:
        raise
    samples = np.frombuffer(pcm, dtype="<i2").reshape(-1, channels)
    samples_i32 = samples.astype(np.int32)
    source_peak = float(np.max(np.abs(samples_i32)))
    source_rms = float(np.sqrt(np.mean(samples.astype(np.float64) ** 2)))
    near_clip_count = int(np.count_nonzero(np.abs(samples_i32) >= 32_760))

    divisor = math.gcd(PLAYBACK_SAMPLE_RATE, sample_rate)
    converted = resample_poly(
        samples.astype(np.float64),
        PLAYBACK_SAMPLE_RATE // divisor,
        sample_rate // divisor,
        axis=0,
    )
    converted_peak = float(np.max(np.abs(converted))) if converted.size else 0.0
    target_peak = 32_768.0 * (10.0 ** (PLAYBACK_TARGET_PEAK_DBFS / 20.0))
    maximum_gain = 10.0 ** (PLAYBACK_MAX_BOOST_DB / 20.0)
    if converted_peak > 0.0:
        gain = min(target_peak / converted_peak, maximum_gain)
    else:
        gain = 1.0
    playback_samples = np.rint(converted * gain)
    playback_samples = np.clip(playback_samples, -32_768, 32_767).astype("<i2")
    playback_peak = float(np.max(np.abs(playback_samples.astype(np.int32))))
    gain_db = 20.0 * math.log10(gain)

    temporary_path: Path | None = None
    try:
        with tempfile.NamedTemporaryFile(suffix=".wav", delete=False) as temporary:
            temporary_path = Path(temporary.name)
        with wave.open(str(temporary_path), "wb") as output:
            output.setnchannels(channels)
            output.setsampwidth(2)
            output.setframerate(PLAYBACK_SAMPLE_RATE)
            output.writeframes(playback_samples.tobytes())
    except (OSError, wave.Error) as error:
        if temporary_path is not None:
            temporary_path.unlink(missing_ok=True)
        raise AudioReviewError(
            f"{source.recording_id}: cannot prepare playback copy: {error}"
        ) from error

    return temporary_path, {
        "source_peak_dbfs": _dbfs(source_peak),
        "source_rms_dbfs": _dbfs(source_rms),
        "source_near_clip_samples": near_clip_count,
        "playback_peak_dbfs": _dbfs(playback_peak),
        "playback_sample_rate": PLAYBACK_SAMPLE_RATE,
        "playback_gain_db": gain_db,
    }


def _write_review_atomic(
    manifest_path: Path,
    document: dict,
    expected_sha256: str,
) -> str:
    try:
        current_bytes = manifest_path.read_bytes()
    except OSError as error:
        raise AudioReviewError(f"cannot re-read source manifest: {error}") from error
    current_sha256 = hashlib.sha256(current_bytes).hexdigest()
    if current_sha256 != expected_sha256:
        raise AudioReviewError(
            "source manifest changed during review; no review decision was written"
        )

    payload = (json.dumps(document, indent=2, ensure_ascii=False) + "\n").encode("utf-8")
    temporary_path: Path | None = None
    try:
        with tempfile.NamedTemporaryFile(
            mode="wb",
            prefix=f".{manifest_path.name}.",
            suffix=".tmp",
            dir=manifest_path.parent,
            delete=False,
        ) as temporary:
            temporary_path = Path(temporary.name)
            temporary.write(payload)
            temporary.flush()
            os.fsync(temporary.fileno())
        # Check again immediately before replace in case another process edited
        # the manifest while the temporary file was being written.
        if hashlib.sha256(manifest_path.read_bytes()).hexdigest() != expected_sha256:
            raise AudioReviewError(
                "source manifest changed during review; no review decision was written"
            )
        os.replace(temporary_path, manifest_path)
    except AudioReviewError:
        if temporary_path is not None:
            temporary_path.unlink(missing_ok=True)
        raise
    except OSError as error:
        if temporary_path is not None:
            temporary_path.unlink(missing_ok=True)
        raise AudioReviewError(f"cannot safely update source manifest: {error}") from error
    return hashlib.sha256(payload).hexdigest()


def _print_source(
    source: dict,
    license_check: dict,
    overlaps_by_id: dict[str, list[dict]],
    output_func,
) -> None:
    recording_id = source["recording_id"]
    output_func("\n" + "=" * 76)
    output_func(f"{recording_id} | current label: {source['label']}")
    output_func(f"Source ID: {source['original_source_id']}")
    output_func(f"Source title/details: {source.get('source_title', '') or '(not provided)'}")
    output_func(f"Creator / attribution: {source.get('creator', '') or '(not provided)'}")
    output_func(f"License statement: {source.get('license', '') or '(not provided)'}")
    output_func(f"Source URL: {source.get('source_url', '') or '(not provided)'}")
    output_func(f"Prepared WAV: {source.get('source_file', '')}")
    output_func(
        "Existing review history: "
        f"{source.get('review_note', '') or '(none recorded)'}"
    )
    output_func(
        "Automated license consistency: "
        f"{license_check['status']} - {license_check['evidence']}"
    )
    for detail in license_check["details"]:
        output_func(f"  License check: {detail}")
    for evidence_url in license_check.get("evidence_urls", ()):
        output_func(f"  License reference: {evidence_url}")
    output_func(
        "Review states: "
        f"license={source.get('license_review_status', 'pending')}, "
        f"independence={source.get('independence_review_status', 'pending')}, "
        f"label={source.get('label_review_status', 'pending')}"
    )
    overlaps = overlaps_by_id.get(recording_id, [])
    if overlaps:
        for item in overlaps:
            output_func("Known local overlap: " + "; ".join(item.get("reasons", [])))
    else:
        output_func("Known local overlap: no exact/source-ID match reported")
    output_func("This workflow never changes license or independence review status.")


def _assert_source_unchanged(source) -> None:
    if source.source_file is None:
        raise AudioReviewError(f"{source.recording_id}: source WAV is unavailable")
    try:
        actual = hashlib.sha256(source.source_file.read_bytes()).hexdigest()
    except OSError as error:
        raise AudioReviewError(
            f"{source.recording_id}: cannot verify source WAV: {error}"
        ) from error
    if actual != source.source_sha256:
        raise AudioReviewError(
            f"{source.recording_id}: source WAV changed during review; decision not saved"
        )


def review_sources(
    manifest_path: Path = DEFAULT_MANIFEST,
    tracker_path: Path = DEFAULT_TRACKER,
    reviewer: str | None = None,
    include_reviewed: bool = False,
    label_filter: str | None = None,
    rejected_only: bool = False,
    input_func=input,
    output_func=print,
    playback_func=None,
) -> dict:
    """Play prepared source files and record explicit label-only decisions."""
    manifest_path = Path(manifest_path)
    tracker_path = Path(tracker_path)
    if reviewer is None:
        reviewer = input_func("Reviewer name or initials (recorded in manifest): ").strip()
    reviewer = reviewer.strip()
    if not reviewer:
        raise AudioReviewError("reviewer name or initials are required")
    if label_filter not in {None, "cry", "non_cry"}:
        raise AudioReviewError("label filter must be cry or non_cry")
    if len(reviewer) > 120 or any(character in reviewer for character in "\r\n"):
        raise AudioReviewError("reviewer must be at most 120 characters on one line")

    try:
        validation = validate_manifest(manifest_path, tracker_path)
    except (BatchCollectionError, OSError) as error:
        raise AudioReviewError(f"manifest preflight failed: {error}") from error
    if validation.errors:
        raise AudioReviewError(
            "manifest preflight failed: " + "; ".join(validation.errors[:8])
        )
    baseline_bytes, document = _read_manifest_document(manifest_path)
    baseline_sha256 = hashlib.sha256(baseline_bytes).hexdigest()
    if baseline_sha256 != validation.manifest_sha256:
        raise AudioReviewError("manifest changed during preflight; restart the review")

    with tempfile.TemporaryDirectory(prefix="baby-audio-review-") as temporary_dir:
        report_path = Path(temporary_dir) / "readiness.json"
        try:
            readiness = validate_readiness(
                manifest_path,
                tracker_path,
                report_path=report_path,
            )
        except (BatchCollectionError, DatasetPreparationError, OSError, ValueError) as error:
            raise AudioReviewError(f"source overlap check failed: {error}") from error

    if readiness.get("validation_errors"):
        raise AudioReviewError(
            "readiness preflight failed: "
            + "; ".join(readiness["validation_errors"][:8])
        )

    board_eval_dir = tracker_path.parent.resolve()
    overlaps_by_id: dict[str, list[dict]] = {}
    for item in readiness.get("possible_training_practice_overlaps", []):
        overlaps_by_id.setdefault(str(item.get("recording_id", "")), []).append(item)
    license_checks = {
        source.recording_id: _license_check(source.__dict__, board_eval_dir)
        for source in validation.sources
    }
    license_matches = sum(
        check["status"] == "metadata_matches_documented_statement"
        for check in license_checks.values()
    )
    targets = [
        source for source in validation.sources
        if source.source_file is not None
        and (label_filter is None or source.label == label_filter)
        and (
            source.label_review_status == "rejected"
            if rejected_only
            else (include_reviewed or source.label_review_status == "pending")
        )
    ]
    output_func(
        f"Preflight: {len(validation.sources)} sources; {len(targets)} to listen to; "
        f"{len(readiness.get('possible_training_practice_overlaps', []))} known local "
        "overlap findings. License and independence statuses will not be changed."
    )
    output_func(
        f"Offline license statement check: {license_matches}/"
        f"{len(license_checks)} metadata rows match the known dataset statements; "
        "this does not approve rights or attribution."
    )
    if readiness.get("reference_warnings"):
        warnings = readiness["reference_warnings"]
        output_func(f"Local reference scan warnings ({len(warnings)}):")
        for warning in warnings[:10]:
            output_func(f"  {warning}")
        if len(warnings) > 10:
            output_func(f"  ... {len(warnings) - 10} more warnings")
    output_func(
        "Overlap scope: manifest duplicates, tracker/source IDs, local practice/board "
        "audio and ESC-50 source markers. No ESC-50 fold files are read; this is not "
        "proof of independence from every external training set."
    )

    if playback_func is None:
        playback_func = _play_wav_windows
    counts = {
        "approved": 0,
        "rejected": 0,
        "unusable": 0,
        "pending": 0,
        "not_reviewed": 0,
    }
    quit_requested = False

    for source in targets:
        manifest_rows = [
            row for row in document["sources"]
            if row.get("recording_id") == source.recording_id
        ]
        if len(manifest_rows) != 1:
            raise AudioReviewError(
                f"manifest no longer has one row for {source.recording_id}"
            )
        _print_source(
            manifest_rows[0],
            license_checks[source.recording_id],
            overlaps_by_id,
            output_func,
        )
        current_row = manifest_rows[0]
        if current_row.get("source_sha256", "").casefold() != source.source_sha256:
            raise AudioReviewError(
                f"{source.recording_id}: source hash changed during review"
            )

        _assert_source_unchanged(source)
        try:
            excerpt_path, playback_metrics = _create_review_playback_copy(source)
        except (BatchCollectionError, AudioReviewError, OSError, RuntimeError, ValueError) as error:
            raise AudioReviewError(
                f"{source.recording_id}: cannot prepare playback audio: {error}"
            ) from error
        try:
            output_func(
                "Playback copy: "
                f"{playback_metrics['playback_sample_rate']} Hz PCM16, "
                f"gain={playback_metrics['playback_gain_db']:+.1f} dB, "
                f"peak={playback_metrics['playback_peak_dbfs']:.1f} dBFS; "
                f"original peak={playback_metrics['source_peak_dbfs']:.1f} dBFS, "
                f"RMS={playback_metrics['source_rms_dbfs']:.1f} dBFS, "
                f"near-clipped samples={playback_metrics['source_near_clip_samples']}."
            )
            while True:
                try:
                    _assert_source_unchanged(source)
                    playback_func(excerpt_path)
                    _assert_source_unchanged(source)
                except (AudioReviewError, BatchCollectionError, OSError, RuntimeError) as error:
                    if isinstance(error, AudioReviewError):
                        raise
                    raise AudioReviewError(
                        f"{source.recording_id}: playback failed: {error}"
                    ) from error
                while True:
                    answer = input_func(
                        f"After listening, approve label '{source.label}' [a], "
                        "reject label [r], mark source unusable [u], "
                        "replay [p], skip/leave pending [s], quit [q]? "
                    ).strip().casefold()
                    if answer in {"a", "r", "u", "p", "s", "q"}:
                        break
                    output_func("Enter a, r, u, p, s, or q.")
                if answer != "p":
                    break
                output_func(f"Replaying {source.recording_id}.")
        except (AudioReviewError, BatchCollectionError, OSError, RuntimeError) as error:
            if isinstance(error, AudioReviewError):
                raise
            raise AudioReviewError(
                f"{source.recording_id}: playback failed: {error}"
            ) from error
        finally:
            excerpt_path.unlink(missing_ok=True)

        if answer == "q":
            quit_requested = True
            break
        if answer == "s":
            counts["pending"] += 1
            continue

        decision = "approved" if answer == "a" else "rejected"
        unusable_reason = ""
        if answer == "u":
            while not unusable_reason:
                unusable_reason = input_func(
                    "Why is the audio itself unusable? (required): "
                ).strip()
        elif answer == "r":
            unusable_reason = input_func(
                "Optional label-rejection reason (Enter to skip): "
            ).strip()
        decision_date = date.today().isoformat()
        _assert_source_unchanged(source)
        updated_document = json.loads(json.dumps(document))
        updated_rows = [
            row for row in updated_document["sources"]
            if row.get("recording_id") == source.recording_id
        ]
        if len(updated_rows) != 1:
            raise AudioReviewError(
                f"manifest row for {source.recording_id} became ambiguous"
            )
        updated = updated_rows[0]
        updated["label_review_status"] = decision
        updated["reviewed_by"] = reviewer
        updated["reviewed_on"] = decision_date
        if answer == "u":
            note = (
                f"Label rejected and audio marked unusable by {reviewer} on "
                f"{decision_date} after listening; current label: {source.label}; "
                f"unusable reason: {unusable_reason}."
            )
        else:
            note = (
                f"Label {decision} by {reviewer} on {decision_date} after listening; "
                f"current label: {source.label}."
            )
            if unusable_reason:
                note += f" Reason: {unusable_reason}."
        note += " License and independence statuses remain unchanged."
        previous_note = str(updated.get("review_note", "")).strip()
        updated["review_note"] = f"{previous_note} | {note}" if previous_note else note
        baseline_sha256 = _write_review_atomic(
            manifest_path,
            updated_document,
            baseline_sha256,
        )
        document = updated_document
        counts[decision] += 1
        if answer == "u":
            counts["unusable"] += 1
        output_func(f"Saved label review for {source.recording_id}: {decision}.")

    counts["not_reviewed"] = max(0, len(targets) - sum(
        counts[key] for key in ("approved", "rejected", "pending")
    ))
    try:
        final_bytes = manifest_path.read_bytes()
    except OSError as error:
        raise AudioReviewError(f"cannot verify final source manifest: {error}") from error
    if hashlib.sha256(final_bytes).hexdigest() != baseline_sha256:
        raise AudioReviewError("source manifest changed during review; inspect before continuing")
    try:
        final_document = json.loads(final_bytes.decode("utf-8"))
    except (UnicodeDecodeError, json.JSONDecodeError) as error:
        raise AudioReviewError(f"final source manifest is invalid: {error}") from error
    try:
        final_validation = validate_manifest(manifest_path, tracker_path)
    except (BatchCollectionError, OSError) as error:
        raise AudioReviewError(f"final manifest validation failed: {error}") from error
    if final_validation.errors:
        raise AudioReviewError(
            "final manifest validation failed: "
            + "; ".join(final_validation.errors[:8])
        )
    if final_validation.manifest_sha256 != baseline_sha256:
        raise AudioReviewError("source manifest changed during final validation")
    remaining_pending = sum(
        bool(row.get("original_source_id"))
        and row.get("label_review_status", "pending").casefold() == "pending"
        for row in final_document["sources"]
    )
    approved_by_label = {
        label: sum(
            row.get("label") == label
            and row.get("label_review_status", "pending").casefold() == "approved"
            for row in final_document["sources"]
        )
        for label in ("cry", "non_cry")
    }
    cry_approval_gap = max(0, 20 - approved_by_label["cry"])
    output_func(
        "Review session " + ("stopped by reviewer" if quit_requested else "finished")
        + f": approved={counts['approved']}, rejected={counts['rejected']}, "
        + f"audio marked unusable={counts['unusable']}, skipped={counts['pending']}, "
        + f"label reviews still pending={remaining_pending}."
    )
    output_func("License and independence review statuses were preserved unchanged.")
    output_func(
        f"Approved labels now: cry={approved_by_label['cry']}/20, "
        f"non_cry={approved_by_label['non_cry']}/20; "
        f"cry labels still needed={cry_approval_gap}."
    )
    return {
        "state": "stopped" if quit_requested else "complete",
        "counts": counts,
        "label_reviews_pending": remaining_pending,
        "approved_labels_by_class": approved_by_label,
        "cry_approval_gap": cry_approval_gap,
        "license_statement_matches": license_matches,
        "license_statement_unverified": len(license_checks) - license_matches,
        "license_independence_statuses_changed": False,
        "readiness_overlaps": readiness.get("possible_training_practice_overlaps", []),
        "readiness_warnings": readiness.get("reference_warnings", []),
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--manifest", type=Path, default=DEFAULT_MANIFEST)
    parser.add_argument("--tracker", type=Path, default=DEFAULT_TRACKER)
    parser.add_argument(
        "--reviewer",
        help="name or initials recorded with label decisions (prompted if omitted)",
    )
    parser.add_argument(
        "--include-reviewed",
        action="store_true",
        help="play sources with an existing approved/rejected label review again",
    )
    parser.add_argument("--label", choices=("cry", "non_cry"))
    parser.add_argument(
        "--rejected-only",
        action="store_true",
        help="review rejected labels only (combine with --label to filter class)",
    )
    args = parser.parse_args(argv)
    try:
        review_sources(
            args.manifest,
            args.tracker,
            reviewer=args.reviewer,
            include_reviewed=args.include_reviewed,
            label_filter=args.label,
            rejected_only=args.rejected_only,
        )
    except AudioReviewError as error:
        parser.exit(2, f"audio review error: {error}\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
