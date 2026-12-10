"""Interactively review audio quality of RT-Spark batch captures."""

import argparse
import csv
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import sys
import tempfile
from types import SimpleNamespace
import uuid

from ml.batch_audio_collection import (
    DEFAULT_MANIFEST,
    DEFAULT_REPORT,
    DEFAULT_TRACKER,
    BatchCollectionError,
    _play_wav_windows,
    _read_tracker,
    validate_manifest,
)
from ml.board_audio_collection import (
    TRACKER_FIELDS,
    _recording_path,
    _validate_wav,
    validate_tracker,
)
from ml.evaluate_board_cnn import load_locked_manifest
from ml.review_audio_sources import (
    AudioReviewError,
    _assert_source_unchanged,
    _create_review_playback_copy,
)


DEFAULT_HISTORY = DEFAULT_TRACKER.parent / "capture_quality_review_history.json"
CAPTURE_STATUS = "captured_pending_human_quality_review"


class CaptureReviewError(Exception):
    """Capture review preflight, playback or safe update failed."""


def _sha256(path: Path) -> str:
    try:
        return hashlib.sha256(path.read_bytes()).hexdigest()
    except OSError as error:
        raise CaptureReviewError(f"cannot read {path}: {error}") from error


def _read_json(path: Path, description: str) -> tuple[bytes, dict]:
    try:
        raw = path.read_bytes()
        document = json.loads(raw.decode("utf-8"))
    except (OSError, UnicodeDecodeError, json.JSONDecodeError) as error:
        raise CaptureReviewError(f"cannot read {description}: {error}") from error
    if not isinstance(document, dict):
        raise CaptureReviewError(f"{description} must be a JSON object")
    return raw, document


def _read_history(path: Path) -> tuple[str | None, dict]:
    if not path.exists():
        return None, {"version": 1, "events": []}
    raw, document = _read_json(path, "capture review history")
    if document.get("version") != 1 or not isinstance(document.get("events"), list):
        raise CaptureReviewError("capture review history has an unsupported format")
    return hashlib.sha256(raw).hexdigest(), document


def _write_history_atomic(path: Path, document: dict, expected_sha256: str | None) -> str:
    def current_hash() -> str | None:
        if not path.exists():
            return None
        return _sha256(path)

    if current_hash() != expected_sha256:
        raise CaptureReviewError("review history changed during review; decision not written")
    payload = (json.dumps(document, indent=2, ensure_ascii=False) + "\n").encode("utf-8")
    temporary_path: Path | None = None
    try:
        with tempfile.NamedTemporaryFile(
            mode="wb",
            prefix=f".{path.name}.",
            suffix=".tmp",
            dir=path.parent,
            delete=False,
        ) as temporary:
            temporary_path = Path(temporary.name)
            temporary.write(payload)
            temporary.flush()
            os.fsync(temporary.fileno())
        if current_hash() != expected_sha256:
            raise CaptureReviewError("review history changed during review; decision not written")
        os.replace(temporary_path, path)
    except CaptureReviewError:
        if temporary_path is not None:
            temporary_path.unlink(missing_ok=True)
        raise
    except OSError as error:
        if temporary_path is not None:
            temporary_path.unlink(missing_ok=True)
        raise CaptureReviewError(f"cannot safely update review history: {error}") from error
    return hashlib.sha256(payload).hexdigest()


def _write_tracker_atomic(
    path: Path,
    rows: list[dict[str, str]],
    expected_sha256: str,
) -> str:
    if _sha256(path) != expected_sha256:
        raise CaptureReviewError("collection tracker changed during review; decision not written")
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
            temporary.flush()
            os.fsync(temporary.fileno())
        if _sha256(path) != expected_sha256:
            raise CaptureReviewError("collection tracker changed during review; decision not written")
        os.replace(temporary_path, path)
    except CaptureReviewError:
        if temporary_path is not None:
            temporary_path.unlink(missing_ok=True)
        raise
    except (OSError, csv.Error) as error:
        if temporary_path is not None:
            temporary_path.unlink(missing_ok=True)
        raise CaptureReviewError(f"cannot safely update collection tracker: {error}") from error
    return _sha256(path)


def _preflight(
    manifest_path: Path,
    tracker_path: Path,
    batch_report_path: Path,
) -> dict:
    try:
        source_validation = validate_manifest(manifest_path, tracker_path)
        tracker_rows = _read_tracker(tracker_path)
    except (BatchCollectionError, OSError) as error:
        raise CaptureReviewError(f"source/tracker preflight failed: {error}") from error
    if source_validation.errors:
        raise CaptureReviewError(
            "source manifest preflight failed: " + "; ".join(source_validation.errors[:8])
        )
    if not source_validation.ready:
        raise CaptureReviewError("all source license, independence and label reviews must be approved first")

    manifest_sha = source_validation.manifest_sha256
    report_bytes, report = _read_json(batch_report_path, "batch report")
    report_sha = hashlib.sha256(report_bytes).hexdigest()
    if report.get("state") != "complete":
        raise CaptureReviewError("batch report is not marked complete")
    if report.get("manifest_sha256") != manifest_sha:
        raise CaptureReviewError("batch report does not match the current approved source manifest")
    results = report.get("results")
    if not isinstance(results, dict) or len(results) != 40:
        raise CaptureReviewError("batch report must contain exactly 40 captured source results")
    summary = report.get("summary", {})
    if (
        summary.get("rejected_captures") != 0
        or summary.get("remaining_recordings") != 0
        or summary.get("technical_capture_pass_pending_human_review") != 40
    ):
        raise CaptureReviewError("batch report does not show the expected 40 pending technical captures")

    tracker_bytes = tracker_path.read_bytes()
    tracker_sha = hashlib.sha256(tracker_bytes).hexdigest()
    tracker_by_id: dict[str, dict] = {}
    for row in tracker_rows:
        recording_id = row.get("recording_id", "")
        if recording_id in tracker_by_id:
            raise CaptureReviewError(f"duplicate tracker row for {recording_id}")
        tracker_by_id[recording_id] = row
    source_by_id = {source.recording_id: source for source in source_validation.sources}

    target_counts = {"cry": 0, "non_cry": 0}
    targets = []
    capture_ids = set(results)
    for recording_id, result in results.items():
        if not isinstance(result, dict) or result.get("status") != CAPTURE_STATUS:
            raise CaptureReviewError(f"{recording_id}: batch report is not pending human quality review")
        source = source_by_id.get(recording_id)
        row = tracker_by_id.get(recording_id)
        if source is None or row is None:
            raise CaptureReviewError(f"{recording_id}: missing source manifest or tracker row")
        if row.get("label") != source.label or row.get("original_source_id") != source.original_source_id:
            raise CaptureReviewError(f"{recording_id}: tracker label/source differs from approved manifest")
        if row.get("source_url") != source.source_url or row.get("creator") != source.creator or row.get("license") != source.license:
            raise CaptureReviewError(f"{recording_id}: tracker provenance differs from approved manifest")
        if row.get("filename", "").replace("\\", "/") != str(result.get("file", "")).replace("\\", "/"):
            raise CaptureReviewError(f"{recording_id}: batch report WAV path differs from tracker")
        if row.get("uniqueness_status", "").casefold() != "unique":
            raise CaptureReviewError(f"{recording_id}: technical uniqueness status is not unique")
        quality_status = row.get("audio_quality_status", "").casefold()
        if quality_status not in {"pending", "approved", "rejected"}:
            raise CaptureReviewError(f"{recording_id}: invalid audio quality status {quality_status!r}")

        attempts = result.get("attempts", [])
        successful = next(
            (attempt for attempt in reversed(attempts) if attempt.get("status") == "technical_capture_pass"),
            None,
        )
        if successful is None:
            raise CaptureReviewError(f"{recording_id}: no successful technical capture attempt in report")
        required_checks = (
            "as2f_crc_and_complete",
            "stream_sample_dimensions",
            "saved_wav_format_duration",
            "duplicate_pcm",
        )
        failed = [name for name in required_checks if successful.get("checks", {}).get(name) != "pass"]
        if failed:
            raise CaptureReviewError(f"{recording_id}: technical capture checks missing or failed: {', '.join(failed)}")

        recording_path, path_error = _recording_path(tracker_path, row.get("filename", ""))
        if path_error or recording_path is None:
            raise CaptureReviewError(f"{recording_id}: {path_error or 'recording path unavailable'}")
        pcm_sha, wav_error = _validate_wav(recording_path)
        if wav_error:
            raise CaptureReviewError(f"{recording_id}: {wav_error}")
        if pcm_sha != result.get("pcm_sha256"):
            raise CaptureReviewError(f"{recording_id}: recorded WAV PCM hash differs from batch report")

        target_counts[source.label] += 1
        targets.append({
            "recording_id": recording_id,
            "source": source,
            "tracker_row": row,
            "result": result,
            "recording_path": recording_path,
            "pcm_sha256": pcm_sha,
            "raw_sha256": hashlib.sha256(recording_path.read_bytes()).hexdigest(),
        })

    if target_counts != {"cry": 20, "non_cry": 20}:
        raise CaptureReviewError(
            f"batch report class counts must be 20/20; found cry={target_counts['cry']} "
            f"non_cry={target_counts['non_cry']}"
        )
    if len(capture_ids) != 40:
        raise CaptureReviewError("batch report source IDs are not distinct")

    return {
        "manifest_path": manifest_path,
        "manifest_sha256": manifest_sha,
        "tracker_path": tracker_path,
        "tracker_sha256": tracker_sha,
        "tracker_rows": tracker_rows,
        "tracker_by_id": tracker_by_id,
        "batch_report_path": batch_report_path,
        "batch_report_sha256": report_sha,
        "batch_report": report,
        "capture_ids": capture_ids,
        "target_counts": target_counts,
        "targets": targets,
    }


def _ask_yes_no(prompt: str, input_func) -> bool:
    while True:
        answer = input_func(prompt).strip().casefold()
        if answer in {"y", "yes"}:
            return True
        if answer in {"n", "no"}:
            return False
        print("Enter y or n.")


def _print_capture(item: dict, playback_metrics: dict, output_func=print) -> None:
    source = item["source"]
    result = item["result"]
    metrics = result.get("attempts", [])[-1].get("metrics", {})
    output_func("\n" + "=" * 76)
    output_func(f"{source.recording_id} | expected label: {source.label}")
    output_func(f"Current audio quality status: {item['tracker_row'].get('audio_quality_status', 'pending')}")
    output_func(f"Source ID: {source.original_source_id}")
    output_func(f"Creator: {source.creator}")
    output_func(f"License: {source.license}")
    output_func(f"Source URL: {source.source_url}")
    output_func(f"Captured WAV: {item['tracker_row']['filename']}")
    output_func(
        "Capture checks: AS2F/CRC pass, format pass, duplicate PCM pass; "
        f"peak={metrics.get('peak_abs_pcm16', 'unknown')} PCM16, "
        f"RMS={metrics.get('rms_dc_removed_pcm16', 'unknown')} PCM16, "
        f"near clipping={metrics.get('near_clipping', 'unknown')}."
    )
    output_func(
        "Playback copy: 48 kHz PCM16, "
        f"gain={playback_metrics['playback_gain_db']:+.1f} dB, "
        f"peak={playback_metrics['playback_peak_dbfs']:.1f} dBFS. "
        "The original board WAV is unchanged."
    )
    output_func(
        "The intended source was played through a speaker during capture. "
        "Check that this content is audible and that unintended room/speaker "
        "artifacts do not dominate it."
    )


def _append_decision(
    history_path: Path,
    history_sha: str | None,
    history_document: dict,
    item: dict,
    decision: str,
    reviewer: str,
    criteria: dict,
    reason: str,
) -> str:
    event = {
        "event_id": uuid.uuid4().hex,
        "recording_id": item["source"].recording_id,
        "label": item["source"].label,
        "original_source_id": item["source"].original_source_id,
        "source_url": item["source"].source_url,
        "creator": item["source"].creator,
        "license": item["source"].license,
        "file": item["tracker_row"]["filename"],
        "file_sha256": item["raw_sha256"],
        "pcm_sha256": item["pcm_sha256"],
        "audio_quality_status_before": item["tracker_row"]["audio_quality_status"],
        "audio_quality_status_decision": decision,
        "reviewer": reviewer,
        "reviewed_at_utc": datetime.now(timezone.utc).isoformat(),
        "criteria": criteria,
        "reason": reason,
    }
    history_document["events"].append(event)
    return _write_history_atomic(history_path, history_document, history_sha)


def _capture_summary(
    tracker_path: Path,
    tracker_rows: list[dict[str, str]],
    capture_ids: set[str],
) -> dict:
    per_class = {
        label: {"approved": 0, "pending": 0, "rejected": 0, "accepted_unique": 0}
        for label in ("cry", "non_cry")
    }
    for row in tracker_rows:
        if row.get("recording_id") not in capture_ids:
            continue
        label = row.get("label", "")
        status = row.get("audio_quality_status", "").casefold()
        if label in per_class and status in per_class[label]:
            per_class[label][status] += 1
            if status == "approved" and row.get("uniqueness_status", "").casefold() == "unique":
                per_class[label]["accepted_unique"] += 1
    try:
        tracker_validation = validate_tracker(tracker_path)
        eligible_counts = tracker_validation.eligible_counts
        tracker_errors = list(tracker_validation.errors)
    except Exception as error:
        eligible_counts = {"cry": 0, "non_cry": 0}
        tracker_errors = [f"tracker validation unavailable: {error}"]
    locked_manifest = tracker_path.parent / "locked_manifest.json"
    locked_manifest_valid = False
    locked_manifest_error = "locked_manifest.json is not present"
    if locked_manifest.is_file():
        try:
            samples, _ = load_locked_manifest(locked_manifest)
            locked_manifest_valid = True
            locked_manifest_error = ""
            locked_counts = {
                label: sum(sample.label == label for sample in samples)
                for label in ("cry", "non_cry")
            }
            if any(count < 20 for count in locked_counts.values()):
                locked_manifest_valid = False
                locked_manifest_error = f"locked manifest class counts are insufficient: {locked_counts}"
        except Exception as error:
            locked_manifest_error = str(error)
    capture_complete = all(per_class[label]["accepted_unique"] >= 20 for label in per_class)
    tracker_set_ready = (
        not tracker_errors
        and all(eligible_counts.get(label, 0) >= 20 for label in ("cry", "non_cry"))
    )
    evaluation_ready = (
        capture_complete
        and tracker_set_ready
        and locked_manifest_valid
    )
    return {
        "captured_recordings_by_class": per_class,
        "tracker_eligible_counts": eligible_counts,
        "tracker_valid": not tracker_errors,
        "tracker_validation_errors": tracker_errors,
        "capture_set_ready_for_lock": capture_complete and tracker_set_ready,
        "locked_manifest": str(locked_manifest),
        "locked_manifest_valid": locked_manifest_valid,
        "locked_manifest_error": locked_manifest_error,
        "independent_cnn_evaluation_ready": evaluation_ready,
    }


def review_captures(
    manifest_path: Path = DEFAULT_MANIFEST,
    tracker_path: Path = DEFAULT_TRACKER,
    batch_report_path: Path = DEFAULT_REPORT,
    history_path: Path = DEFAULT_HISTORY,
    reviewer: str | None = None,
    include_reviewed: bool = False,
    audit_only: bool = False,
    input_func=input,
    output_func=print,
    playback_func=None,
) -> dict:
    manifest_path = Path(manifest_path)
    tracker_path = Path(tracker_path)
    batch_report_path = Path(batch_report_path)
    history_path = Path(history_path)
    if reviewer is None and not audit_only:
        reviewer = input_func("Reviewer name or initials: ").strip()
    reviewer = (reviewer or "").strip()
    if not audit_only and (
        not reviewer
        or len(reviewer) > 120
        or any(character in reviewer for character in "\r\n")
    ):
        raise CaptureReviewError("reviewer must be a nonempty, one-line value of at most 120 characters")

    preflight = _preflight(manifest_path, tracker_path, batch_report_path)
    history_sha, history_document = _read_history(history_path)
    targets = [
        item for item in preflight["targets"]
        if include_reviewed or item["tracker_row"]["audio_quality_status"].casefold() == "pending"
    ]
    output_func(
        f"Preflight passed: batch complete; {len(preflight['capture_ids'])} captured WAVs "
        f"({preflight['target_counts']['cry']} cry, {preflight['target_counts']['non_cry']} non-cry); "
        f"{len(targets)} to review. cry_001 and non-batch tracker entries are preserved."
    )
    if audit_only:
        current_summary = _capture_summary(
            tracker_path,
            preflight["tracker_rows"],
            preflight["capture_ids"],
        )
        output_func(json.dumps(current_summary, indent=2))
        return {"state": "audit_only", "review_targets": [x["recording_id"] for x in targets], **current_summary}

    if playback_func is None:
        playback_func = _play_wav_windows
    if not history_path.parent.is_dir():
        raise CaptureReviewError(f"review history directory is missing: {history_path.parent}")

    counts = {"approved": 0, "rejected": 0, "pending": 0}
    quit_requested = False
    tracker_rows = [dict(row) for row in preflight["tracker_rows"]]
    tracker_sha = preflight["tracker_sha256"]
    report_sha = preflight["batch_report_sha256"]
    manifest_sha = preflight["manifest_sha256"]

    for item in targets:
        source = item["source"]
        adapter = SimpleNamespace(
            recording_id=source.recording_id,
            source_file=item["recording_path"],
            source_sha256=item["raw_sha256"],
            excerpt_start_frame=0,
        )
        try:
            playback_path, playback_metrics = _create_review_playback_copy(adapter)
        except (BatchCollectionError, AudioReviewError, OSError, RuntimeError, ValueError) as error:
            raise CaptureReviewError(f"{source.recording_id}: cannot prepare playback: {error}") from error
        try:
            _print_capture(item, playback_metrics, output_func)
            criteria = None
            while True:
                if _sha256(batch_report_path) != report_sha:
                    raise CaptureReviewError("batch report changed during review; stopping safely")
                if _sha256(manifest_path) != manifest_sha:
                    raise CaptureReviewError("source manifest changed during review; stopping safely")
                _assert_source_unchanged(adapter)
                playback_func(playback_path)
                _assert_source_unchanged(adapter)
                label_matches = _ask_yes_no(
                    f"Did the audible content match the expected '{source.label}' label? [y/n]: ",
                    input_func,
                )
                audible = _ask_yes_no(
                    "Was the expected sound clearly audible (not mostly silence)? [y/n]: ",
                    input_func,
                )
                severe_distortion = _ask_yes_no(
                    "Was severe distortion, crackling or clipping audible? [y/n]: ",
                    input_func,
                )
                playback_contamination = _ask_yes_no(
                    "Did unintended playback/room noise or another sound dominate? [y/n]: ",
                    input_func,
                )
                criteria = {
                    "label_matches_audible_content": label_matches,
                    "expected_content_audible": audible,
                    "severe_distortion_heard": severe_distortion,
                    "unintended_playback_contamination_dominates": playback_contamination,
                }
                passed = label_matches and audible and not severe_distortion and not playback_contamination
                if passed:
                    prompt = "All checks are affirmative. Approve [a], reject [r], replay [p], skip [s], quit [q]: "
                    valid_actions = {"a", "r", "p", "s", "q"}
                else:
                    prompt = "At least one check needs attention. Reject [r], replay [p], skip [s], quit [q]: "
                    valid_actions = {"r", "p", "s", "q"}
                while True:
                    action = input_func(prompt).strip().casefold()
                    if action in valid_actions:
                        break
                    output_func("Choose one of the listed actions.")
                if action == "p":
                    output_func(f"Replaying {source.recording_id}.")
                    continue
                break
        except (AudioReviewError, BatchCollectionError, OSError, RuntimeError) as error:
            if isinstance(error, CaptureReviewError):
                raise
            raise CaptureReviewError(f"{source.recording_id}: playback/review stopped: {error}") from error
        finally:
            playback_path.unlink(missing_ok=True)

        if action == "q":
            quit_requested = True
            break
        if action == "s":
            counts["pending"] += 1
            continue

        decision = "approved" if action == "a" else "rejected"
        reason = ""
        if decision == "rejected":
            while not reason:
                reason = input_func("Required rejection reason: ").strip()
        current = next(
            (row for row in tracker_rows if row.get("recording_id") == source.recording_id),
            None,
        )
        if current is None:
            raise CaptureReviewError(f"tracker row disappeared for {source.recording_id}")
        current["audio_quality_status"] = decision

        history_document["events"].append({
            "event_id": uuid.uuid4().hex,
            "recording_id": source.recording_id,
            "label": source.label,
            "original_source_id": source.original_source_id,
            "source_url": source.source_url,
            "creator": source.creator,
            "license": source.license,
            "file": item["tracker_row"]["filename"],
            "file_sha256": item["raw_sha256"],
            "pcm_sha256": item["pcm_sha256"],
            "reviewer": reviewer,
            "reviewed_at_utc": datetime.now(timezone.utc).isoformat(),
            "criteria": criteria,
            "decision": decision,
            "reason": reason,
        })
        history_sha = _write_history_atomic(history_path, history_document, history_sha)
        try:
            if _sha256(batch_report_path) != report_sha or _sha256(manifest_path) != manifest_sha:
                raise CaptureReviewError("batch report or source manifest changed; tracker decision not written")
            tracker_sha = _write_tracker_atomic(tracker_path, tracker_rows, tracker_sha)
        except CaptureReviewError as error:
            raise CaptureReviewError(
                f"{source.recording_id}: decision is preserved in review history, "
                f"but tracker update did not complete: {error}"
            ) from error
        current["audio_quality_status"] = decision
        item["tracker_row"]["audio_quality_status"] = decision
        counts[decision] += 1
        output_func(f"Saved {decision} quality review for {source.recording_id}.")

    # Verify that all mutations were limited to quality statuses and that the
    # capture report, source manifest and source WAVs stayed fixed.
    if _sha256(batch_report_path) != report_sha or _sha256(manifest_path) != manifest_sha:
        raise CaptureReviewError("batch report or source manifest changed during final checks")
    final_rows = _read_tracker(tracker_path)
    for item in preflight["targets"]:
        _assert_source_unchanged(SimpleNamespace(
            recording_id=item["recording_id"],
            source_file=item["recording_path"],
            source_sha256=item["raw_sha256"],
        ))
    summary = _capture_summary(tracker_path, final_rows, preflight["capture_ids"])
    output_func(
        "Review session " + ("stopped by reviewer" if quit_requested else "finished")
        + f": approved={counts['approved']}, rejected={counts['rejected']}, "
        + f"left pending this session={counts['pending']}."
    )
    output_func(
        "Accepted captured WAVs: "
        f"cry={summary['captured_recordings_by_class']['cry']['accepted_unique']}/20, "
        f"non_cry={summary['captured_recordings_by_class']['non_cry']['accepted_unique']}/20."
    )
    output_func(
        f"Tracker validation: {'passed' if summary['tracker_valid'] else 'blocked'}; "
        f"eligible={summary['tracker_eligible_counts']}."
    )
    if summary["tracker_validation_errors"]:
        for error in summary["tracker_validation_errors"][:8]:
            output_func(f"  Tracker issue: {error}")
    output_func(
        "Independent CNN evaluation ready: "
        + ("yes" if summary["independent_cnn_evaluation_ready"] else "no")
        + ". This review command does not create a locked manifest or run evaluation."
    )
    if not summary["locked_manifest_valid"]:
        output_func(f"  Locked-manifest status: {summary['locked_manifest_error']}")
    return {
        "state": "stopped" if quit_requested else "complete",
        "review_counts": counts,
        **summary,
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--manifest", type=Path, default=DEFAULT_MANIFEST)
    parser.add_argument("--tracker", type=Path, default=DEFAULT_TRACKER)
    parser.add_argument("--batch-report", type=Path, default=DEFAULT_REPORT)
    parser.add_argument("--history", type=Path, default=DEFAULT_HISTORY)
    parser.add_argument("--reviewer", help="name or initials recorded for each review")
    parser.add_argument("--include-reviewed", action="store_true", help="replay and reassess previously approved/rejected batch captures")
    parser.add_argument("--audit-only", action="store_true", help="check report/tracker/WAVs without playback or writes")
    args = parser.parse_args(argv)
    try:
        review_captures(
            args.manifest,
            args.tracker,
            args.batch_report,
            args.history,
            reviewer=args.reviewer,
            include_reviewed=args.include_reviewed,
            audit_only=args.audit_only,
        )
        return 0
    except (CaptureReviewError, AudioReviewError, BatchCollectionError, OSError) as error:
        print(f"Board capture review blocked: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
