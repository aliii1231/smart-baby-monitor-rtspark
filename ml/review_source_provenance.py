"""Review dataset license and source-independence decisions for board sources."""

import argparse
import csv
from datetime import date
import hashlib
import json
import os
from pathlib import Path
import re
import tempfile

import numpy as np
import soundfile as sf
from scipy.signal import resample_poly

from ml.batch_audio_collection import (
    DEFAULT_MANIFEST,
    DEFAULT_TRACKER,
    BatchCollectionError,
    validate_manifest,
)
from ml.board_dataset_import import (
    SAMPLE_RATE,
    DatasetPreparationError,
    _fingerprint_audio,
    validate_readiness,
)
from ml.review_audio_sources import (
    LICENSE_CATALOG,
    AudioReviewError,
    _assert_source_unchanged,
    _dataset_key,
    _license_check,
    _read_manifest_document,
    _write_review_atomic,
)


class ProvenanceReviewError(Exception):
    """Provenance preflight or safe manifest update failed."""


DATASET_NAMES = {
    "donateacry": "Donate-a-Cry",
    "mini_speech_commands": "Mini Speech Commands",
}
REVIEW_FIELDS = {
    "license": "license_review_status",
    "independence": "independence_review_status",
}


def _sha256(path: Path) -> str:
    try:
        return hashlib.sha256(path.read_bytes()).hexdigest()
    except OSError as error:
        raise ProvenanceReviewError(f"cannot read {path}: {error}") from error


def _metadata_csvs(board_eval_dir: Path) -> list[Path]:
    paths = []
    for rule in LICENSE_CATALOG.values():
        relative_paths = rule.get("csvs", (rule.get("csv"),))
        paths.extend(
            board_eval_dir / relative
            for relative in relative_paths
            if relative is not None
        )
    return paths


def _read_metadata_index(board_eval_dir: Path) -> dict[str, list[dict[str, str]]]:
    rows_by_source: dict[str, list[dict[str, str]]] = {}
    for path in _metadata_csvs(board_eval_dir):
        try:
            with path.open("r", encoding="utf-8-sig", newline="") as handle:
                for row in csv.DictReader(handle):
                    clean = {
                        str(key): (value or "").strip()
                        for key, value in row.items()
                    }
                    source_id = clean.get("original_source_id", "").casefold()
                    if source_id:
                        rows_by_source.setdefault(source_id, []).append(clean)
        except (OSError, UnicodeDecodeError, csv.Error):
            # The per-source license check will report missing metadata precisely.
            continue
    return rows_by_source


def _tokens_for_source(row: dict, metadata: dict | None) -> set[str]:
    values = [str(row.get("original_source_id", ""))]
    if metadata:
        values.extend(
            str(metadata.get(field, ""))
            for field in (
                "filename",
                "original_file_1",
                "original_file_2",
            )
        )
    tokens = set()
    for value in values:
        value = value.strip().casefold().replace("\\", "/")
        if not value:
            continue
        tokens.add(value)
        tokens.add(Path(value).name)
        tokens.add(Path(value).stem)
        tokens.update(
            component for component in re.split(r"[^a-z0-9_.-]+", value)
            if component
        )
    return tokens


def _validation_id_check(
    project_root: Path,
    rows: list[dict],
    metadata_by_source: dict[str, list[dict[str, str]]],
) -> tuple[dict[str, list[str]], int, list[str]]:
    validation_path = project_root / "data" / "ml" / "step2a" / "validation_clips.json"
    try:
        clips = json.loads(validation_path.read_text(encoding="utf-8"))
    except (OSError, UnicodeDecodeError, json.JSONDecodeError) as error:
        return {}, 0, [f"saved fold-4 validation clip list unavailable: {error}"]
    if not isinstance(clips, list):
        return {}, 0, ["saved fold-4 validation clip list is not a JSON list"]

    validation_tokens: set[str] = set()
    warnings = []
    checked = 0
    for clip in clips:
        if not isinstance(clip, dict):
            warnings.append("ignored a malformed saved validation record")
            continue
        if str(clip.get("fold", "")) != "4":
            warnings.append("saved validation list contains a record outside fold 4")
            continue
        checked += 1
        for field in ("filename", "src_file", "source_id"):
            value = str(clip.get(field, "")).strip().casefold()
            if value:
                validation_tokens.add(value)
                validation_tokens.add(Path(value).name)
                validation_tokens.add(Path(value).stem)

    overlaps = {}
    for row in rows:
        source_id = str(row.get("original_source_id", "")).casefold()
        metadata_rows = metadata_by_source.get(source_id, [])
        tokens = _tokens_for_source(row, metadata_rows[0] if len(metadata_rows) == 1 else None)
        common = sorted(token for token in tokens & validation_tokens if token)
        if common:
            overlaps[str(row.get("recording_id", ""))] = common
    return overlaps, checked, warnings


def _esc50_audio_check(
    root: Path | None,
    rows: list[dict],
    board_eval_dir: Path,
) -> tuple[dict[str, list[str]], list[int], str]:
    if root is None:
        return {}, [], "raw ESC-50 audio unavailable; set ESC50_ROOT or --esc50-root to compare folds 1-4"
    root = Path(root).resolve()
    audio_dir = root / "audio" if (root / "audio").is_dir() else root
    if not audio_dir.is_dir():
        return {}, [], f"ESC-50 audio directory not found under {root}"

    candidate_fingerprints = {}
    for row in rows:
        relative = Path(str(row.get("source_file", "")))
        candidate_path = (board_eval_dir / relative).resolve()
        try:
            candidate_fingerprints[str(row.get("recording_id", ""))] = _fingerprint_audio(candidate_path)
        except (OSError, DatasetPreparationError, RuntimeError, ValueError) as error:
            return {}, [], f"could not fingerprint {row.get('recording_id', '')}: {error}"

    matches: dict[str, list[str]] = {}
    folds_checked = []
    # Explicitly enumerate only folds 1-4. Fold-5 names and audio are never listed or opened.
    for fold in (1, 2, 3, 4):
        fold_paths = sorted(audio_dir.glob(f"{fold}-*.wav"))
        folds_checked.append(fold)
        for path in fold_paths:
            try:
                reference = _fingerprint_audio(path)
            except (OSError, DatasetPreparationError, RuntimeError, ValueError):
                continue
            for recording_id, candidate in candidate_fingerprints.items():
                if (
                    candidate.pcm_sha256 == reference.pcm_sha256
                    or candidate.two_second_windows & reference.two_second_windows
                ):
                    matches.setdefault(recording_id, []).append(path.name)
    return matches, folds_checked, "raw ESC-50 audio comparison completed for folds 1-4 only"


def _one_second_audio_windows(path: Path) -> set[str]:
    """Make exact one-second 16 kHz PCM hashes for short local reference clips."""
    try:
        info = sf.info(str(path))
        if (
            info.channels not in (1, 2)
            or info.samplerate < 8_000
            or info.frames < info.samplerate
        ):
            return set()
        audio, rate = sf.read(str(path), dtype="float32", always_2d=True)
    except (OSError, RuntimeError, ValueError, sf.LibsndfileError):
        return set()
    if not np.isfinite(audio).all():
        return set()
    mono = audio.astype(np.float64).mean(axis=1)
    divisor = int(np.gcd(SAMPLE_RATE, rate))
    converted = resample_poly(mono, SAMPLE_RATE // divisor, rate // divisor)
    pcm = np.rint(np.clip(converted, -1.0, 32_767 / 32_768) * 32_768).astype("<i2")
    one_second = SAMPLE_RATE
    if len(pcm) < one_second:
        return set()
    hop = max(1, SAMPLE_RATE // 2)
    last_start = len(pcm) - one_second
    starts = list(range(0, last_start + 1, hop))
    if last_start and last_start % hop:
        starts.append(last_start)
    hashes = set()
    for start in starts:
        samples = pcm[start:start + one_second]
        if float(np.sqrt(np.mean(samples.astype(np.float64) ** 2))) < 64.0:
            continue
        hashes.add(hashlib.sha256(samples.tobytes()).hexdigest())
    return hashes


def _short_local_audio_check(
    rows: list[dict],
    board_eval_dir: Path,
) -> tuple[dict[str, list[str]], int, list[str]]:
    audio_root = board_eval_dir.parent.parent / "audio"
    if not audio_root.is_dir():
        return {}, 0, [f"local audio reference directory unavailable: {audio_root}"]
    candidate_windows = {}
    for row in rows:
        recording_id = str(row.get("recording_id", ""))
        candidate_path = board_eval_dir / str(row.get("source_file", ""))
        candidate_windows[recording_id] = _one_second_audio_windows(candidate_path)

    overlaps: dict[str, list[str]] = {}
    warnings = []
    scanned = 0
    for path in sorted(audio_root.rglob("*.wav")):
        scanned += 1
        reference = _one_second_audio_windows(path)
        if not reference:
            warnings.append(f"local reference could not be checked at one-second resolution: {path.name}")
            continue
        for recording_id, windows in candidate_windows.items():
            if windows & reference:
                overlaps.setdefault(recording_id, []).append(path.name)
    return overlaps, scanned, warnings


def _preflight(
    manifest_path: Path,
    tracker_path: Path,
    esc50_root: Path | None,
) -> dict:
    try:
        validation = validate_manifest(manifest_path, tracker_path)
    except (BatchCollectionError, OSError) as error:
        raise ProvenanceReviewError(f"manifest preflight failed: {error}") from error
    if validation.errors:
        raise ProvenanceReviewError("manifest preflight failed: " + "; ".join(validation.errors[:8]))

    raw, document = _read_manifest_document(manifest_path)
    manifest_sha = hashlib.sha256(raw).hexdigest()
    if manifest_sha != validation.manifest_sha256:
        raise ProvenanceReviewError("manifest changed during preflight; restart the review")
    tracker_sha = _sha256(tracker_path)

    with tempfile.TemporaryDirectory(prefix="baby-provenance-review-") as temporary:
        try:
            readiness = validate_readiness(
                manifest_path,
                tracker_path,
                report_path=Path(temporary) / "readiness.json",
            )
        except (BatchCollectionError, DatasetPreparationError, OSError, ValueError) as error:
            raise ProvenanceReviewError(f"local source-overlap check failed: {error}") from error
    if readiness.get("validation_errors"):
        raise ProvenanceReviewError(
            "readiness preflight failed: " + "; ".join(readiness["validation_errors"][:8])
        )

    board_eval_dir = tracker_path.parent.resolve()
    project_root = board_eval_dir.parents[2]
    rows = document["sources"]
    metadata_by_source = _read_metadata_index(board_eval_dir)
    validation_overlaps, validation_count, validation_warnings = _validation_id_check(
        project_root, rows, metadata_by_source
    )
    short_audio_overlaps, short_audio_count, short_audio_warnings = _short_local_audio_check(
        rows, board_eval_dir
    )
    esc_overlaps, esc_folds_checked, esc_message = _esc50_audio_check(
        esc50_root, rows, board_eval_dir
    )
    local_overlaps: dict[str, list[str]] = {}
    for item in readiness.get("possible_training_practice_overlaps", []):
        local_overlaps.setdefault(str(item.get("recording_id", "")), []).extend(
            str(reason) for reason in item.get("reasons", [])
        )

    by_dataset: dict[str, list[dict]] = {}
    checks_by_recording = {}
    for row in rows:
        dataset = _dataset_key(row)
        if dataset is None:
            dataset = "unrecognized"
        by_dataset.setdefault(dataset, []).append(row)
        check = _license_check(row, board_eval_dir)
        source_id = str(row.get("original_source_id", "")).casefold()
        metadata_rows = metadata_by_source.get(source_id, [])
        checks_by_recording[str(row.get("recording_id", ""))] = {
            "license": check,
            "metadata_rows": metadata_rows,
            "metadata_row_count": len(metadata_rows),
            "local_overlap_reasons": sorted(set(local_overlaps.get(str(row.get("recording_id", "")), []))),
            "short_local_audio_overlaps": short_audio_overlaps.get(str(row.get("recording_id", "")), []),
            "validation_id_overlaps": validation_overlaps.get(str(row.get("recording_id", "")), []),
            "esc50_audio_overlaps": esc_overlaps.get(str(row.get("recording_id", "")), []),
        }

    # Check distinct underlying Speech Commands clips and speakers at corpus level.
    mini_clips = []
    mini_speakers = []
    for row in by_dataset.get("mini_speech_commands", []):
        source_id = str(row.get("original_source_id", "")).casefold()
        metadata_rows = metadata_by_source.get(source_id, [])
        if len(metadata_rows) != 1:
            continue
        metadata = metadata_rows[0]
        mini_clips.extend(
            metadata.get(field, "").casefold()
            for field in ("original_file_1", "original_file_2")
            if metadata.get(field, "").strip()
        )
        mini_speakers.extend(
            metadata.get(field, "").casefold()
            for field in ("speaker_id_1", "speaker_id_2")
            if metadata.get(field, "").strip()
        )
    donate_ids = [
        str(row.get("original_source_id", "")).casefold()
        for row in by_dataset.get("donateacry", [])
    ]
    donate_install_ids = [
        metadata_rows[0].get("app_installation_uuid", "").casefold()
        for row in by_dataset.get("donateacry", [])
        if len(metadata_rows := metadata_by_source.get(
            str(row.get("original_source_id", "")).casefold(), []
        )) == 1 and metadata_rows[0].get("app_installation_uuid", "").strip()
    ]

    return {
        "validation": validation,
        "document": document,
        "manifest_path": manifest_path,
        "manifest_sha256": manifest_sha,
        "tracker_sha256": tracker_sha,
        "readiness": readiness,
        "board_eval_dir": board_eval_dir,
        "rows": rows,
        "by_dataset": by_dataset,
        "checks_by_recording": checks_by_recording,
        "validation_count": validation_count,
        "short_local_audio_count": short_audio_count,
        "short_local_audio_warnings": short_audio_warnings,
        "validation_warnings": validation_warnings,
        "esc50_folds_checked": esc_folds_checked,
        "esc50_message": esc_message,
        "source_id_unique": len({str(row.get("original_source_id", "")).casefold() for row in rows}) == len(rows),
        "mini_source_clip_count": len(mini_clips),
        "mini_unique_clip_count": len(set(mini_clips)),
        "mini_speaker_count": len(mini_speakers),
        "mini_unique_speaker_count": len(set(mini_speakers)),
        "donate_source_id_count": len(donate_ids),
        "donate_unique_source_id_count": len(set(donate_ids)),
        "donate_installation_count": len(donate_install_ids),
        "donate_unique_installation_count": len(set(donate_install_ids)),
    }


def _print_audit(audit: dict, output_func=print) -> None:
    rows = audit["rows"]
    sources_by_id = {str(row.get("recording_id", "")): row for row in rows}
    output_func("Source provenance audit (evidence only; no statuses changed)")
    output_func(f"Manifest rows: {len(rows)}; unique original source IDs: {audit['source_id_unique']}")
    for dataset in ("donateacry", "mini_speech_commands"):
        group = audit["by_dataset"].get(dataset, [])
        if not group:
            continue
        checks = [audit["checks_by_recording"][str(row.get("recording_id", ""))]["license"] for row in group]
        matches = sum(check.get("status") == "metadata_matches_documented_statement" for check in checks)
        output_func(
            f"{DATASET_NAMES[dataset]}: {len(group)} sources; "
            f"metadata/license-statement consistency {matches}/{len(group)}; "
            f"license reviews pending {sum(row.get('license_review_status') == 'pending' for row in group)}; "
            f"independence reviews pending {sum(row.get('independence_review_status') == 'pending' for row in group)}."
        )
    output_func(
        "Mini Speech Commands underlying original clips: "
        f"{audit['mini_unique_clip_count']}/{audit['mini_source_clip_count']} unique; "
        f"speaker IDs: {audit['mini_unique_speaker_count']}/{audit['mini_speaker_count']} unique."
    )
    output_func(
        "Donate-a-Cry original IDs: "
        f"{audit['donate_unique_source_id_count']}/{audit['donate_source_id_count']} unique; "
        "installation IDs are provenance markers, not proof of distinct people. "
        f"Unique IDs: {audit['donate_unique_installation_count']}/{audit['donate_installation_count']}."
    )
    local_matches = sorted({
        recording_id
        for recording_id, check in audit["checks_by_recording"].items()
        if check["local_overlap_reasons"] or check["short_local_audio_overlaps"]
    })
    validation_matches = sorted({
        recording_id
        for recording_id, check in audit["checks_by_recording"].items()
        if check["validation_id_overlaps"]
    })
    esc_matches = sorted({
        recording_id
        for recording_id, check in audit["checks_by_recording"].items()
        if check["esc50_audio_overlaps"]
    })
    output_func(
        "Known local practice/board exact audio or source-ID overlaps: "
        f"{len(local_matches)} sources (including one-second checks across "
        f"{audit['short_local_audio_count']} local WAVs). Saved fold-4 validation ID overlaps: "
        f"{len(validation_matches)}/{audit['validation_count']} clips."
    )
    output_func(f"{audit['esc50_message']}; folds read: {audit['esc50_folds_checked'] or 'none'}.")
    output_func(
        "Fold 5 access: no. Raw ESC-50 training audio was not compared unless folds 1-4 "
        "were explicitly available through ESC50_ROOT/--esc50-root."
    )
    for warning in audit["readiness"].get("reference_warnings", []):
        output_func(f"Local reference warning: {warning}")
    for warning in audit["short_local_audio_warnings"]:
        output_func(f"One-second local reference warning: {warning}")
    for warning in audit["validation_warnings"]:
        output_func(f"Validation metadata warning: {warning}")
    if local_matches or validation_matches or esc_matches:
        output_func("Sources with detected overlap (approval of independence is blocked):")
        for recording_id in sorted(set(local_matches + validation_matches + esc_matches)):
            details = audit["checks_by_recording"].get(recording_id, {})
            source = sources_by_id.get(recording_id, {})
            output_func(
                f"  {recording_id} [{source.get('original_source_id', '')}]: "
                f"local={details.get('local_overlap_reasons', [])}; "
                f"one-second={details.get('short_local_audio_overlaps', [])}; "
                f"validation={details.get('validation_id_overlaps', [])}; "
                f"ESC50={details.get('esc50_audio_overlaps', [])}"
            )


def _pending_rows(audit: dict, dataset: str, kind: str, include_reviewed: bool) -> list[dict]:
    field = REVIEW_FIELDS[kind]
    return [
        row for row in audit["by_dataset"].get(dataset, [])
        if include_reviewed or str(row.get(field, "pending")).casefold() == "pending"
    ]


def _confirm_group(
    audit: dict,
    dataset: str,
    kind: str,
    group: list[dict],
    reviewer: str,
    input_func,
    output_func,
) -> tuple[dict, str, bool]:
    field = REVIEW_FIELDS[kind]
    recording_ids = [str(row.get("recording_id", "")) for row in group]
    output_func("\n" + "=" * 72)
    output_func(f"{DATASET_NAMES[dataset]} — {kind} review for {len(group)} source(s)")
    for row in group:
        recording_id = str(row.get("recording_id", ""))
        check = audit["checks_by_recording"][recording_id]
        metadata = check["license"]
        output_func(
            f"{recording_id} | source ID={row.get('original_source_id', '')} | "
            f"status={row.get(field, 'pending')} | label={row.get('label', '')} "
            f"({row.get('label_review_status', 'pending')})"
        )
        output_func(
            f"  Creator: {row.get('creator', '')}; license: {row.get('license', '')}"
        )
        output_func(
            f"  Source title: {row.get('source_title', '')}; "
            f"source URL: {row.get('source_url', '')}"
        )
        output_func(f"  Metadata statement match: {metadata.get('status')}")
        for reference in metadata.get("evidence_urls", ()):
            output_func(f"  License evidence: {reference}")
        for warning in metadata.get("warnings", ()):
            output_func(f"  Metadata warning: {warning}")
        if (
            check["local_overlap_reasons"]
            or check["short_local_audio_overlaps"]
            or check["validation_id_overlaps"]
            or check["esc50_audio_overlaps"]
        ):
            output_func(
                "  Detected overlap: "
                f"local={check['local_overlap_reasons']}; "
                f"one-second={check['short_local_audio_overlaps']}; "
                f"fold4={check['validation_id_overlaps']}; "
                f"ESC50={check['esc50_audio_overlaps']}"
            )
    if kind == "license":
        output_func("License decision scope: the dataset's documented license statement and required attribution.")
        if dataset == "donateacry":
            output_func(
                "Human review note: corpus README declares ODbL 1.0 for the database and "
                "DbCL 1.0 for contents, but individual uploaders are not identified or independently verified."
            )
        else:
            output_func(
                "Human review note: Google/TensorFlow documentation identifies Speech Commands "
                "as CC BY 4.0; preserve dataset credit, license link and change notice."
            )
    else:
        output_func(
            "Independence evidence: source IDs and original files are distinct; the local scan "
            "checks manifest, tracker, practice/board WAVs and saved fold-4 IDs."
        )
        output_func(
            f"Local audio references not fingerprintable at one-second resolution: "
            f"{len(audit['short_local_audio_warnings'])}/{audit['short_local_audio_count']}."
        )
        output_func(
            "Raw fold-1-to-4 audio status: "
            + (audit["esc50_message"] + f"; folds checked={audit['esc50_folds_checked']}" if audit["esc50_folds_checked"] else audit["esc50_message"])
        )
        output_func("No exact-match scan can prove that no other transformed or cropped overlap exists.")

    metadata_ok = all(
        audit["checks_by_recording"][recording_id]["license"].get("status")
        == "metadata_matches_documented_statement"
        for recording_id in recording_ids
    )
    overlap_ids = [
        recording_id for recording_id in recording_ids
        if any(audit["checks_by_recording"][recording_id][key] for key in (
            "local_overlap_reasons", "short_local_audio_overlaps",
            "validation_id_overlaps", "esc50_audio_overlaps"
        ))
    ]
    source_ids = [str(row.get("original_source_id", "")).casefold() for row in group]
    source_ids_unique = len(source_ids) == len(set(source_ids))
    approval_block = (
        (kind == "license" and not metadata_ok)
        or (kind == "independence" and (bool(overlap_ids) or not source_ids_unique))
    )
    if approval_block:
        output_func(
            "Approval is disabled for this group because an objective consistency or overlap check failed."
        )

    while True:
        answer = input_func(
            "Choose approve all [a], reject all [r], leave pending [s], quit [q]: "
        ).strip().casefold()
        if answer in {"a", "r", "s", "q"}:
            break
        output_func("Enter a, r, s, or q.")
    if answer == "q":
        return audit, "quit", False
    if answer == "s":
        return audit, "pending", False
    if answer == "a" and approval_block:
        output_func("No decision written; this group remains pending.")
        return audit, "pending", False

    rationale = ""
    while not rationale:
        rationale = input_func("Required rationale to record: ").strip()
        if len(rationale) > 1200 or "\n" in rationale or "\r" in rationale:
            output_func("Enter a one-line rationale of at most 1200 characters.")
            rationale = ""
    decision = "approved" if answer == "a" else "rejected"
    limited_independence_evidence = (
        not audit["esc50_folds_checked"]
        or bool(audit["short_local_audio_warnings"])
        or bool(audit["validation_warnings"])
    )
    if kind == "independence" and decision == "approved" and limited_independence_evidence:
        acknowledgement = input_func(
            "Raw ESC-50 audio and/or some local references could not be compared. "
            "Type exactly 'ACCEPT LIMITED INDEPENDENCE EVIDENCE' to approve on the "
            "available evidence: "
        ).strip()
        if acknowledgement != "ACCEPT LIMITED INDEPENDENCE EVIDENCE":
            output_func("Acknowledgment did not match; no decision written.")
            return audit, "pending", False
        rationale += (
            " [Acknowledged raw ESC-50/local reference comparison limitations.]"
        )
    expected = f"CONFIRM {dataset} {kind} {decision} {len(group)}"
    typed = input_func(f"To write this decision, type exactly '{expected}': ").strip()
    if typed != expected:
        output_func("Confirmation did not match; no decision written.")
        return audit, "pending", False

    manifest_path = audit["manifest_path"]
    document = json.loads(json.dumps(audit["document"]))
    by_id = {str(row.get("recording_id", "")): row for row in document["sources"]}
    event_date = date.today().isoformat()
    for recording_id in recording_ids:
        source_obj = next(
            (source for source in audit["validation"].sources if source.recording_id == recording_id),
            None,
        )
        if source_obj is None:
            raise ProvenanceReviewError(f"manifest source object missing for {recording_id}")
        _assert_source_unchanged(source_obj)
        row = by_id[recording_id]
        row[field] = decision
        row["reviewed_by"] = reviewer
        row["reviewed_on"] = event_date
        event = {
            "kind": kind,
            "status": decision,
            "reviewed_by": reviewer,
            "reviewed_on": event_date,
            "rationale": rationale,
            "automated_evidence": {
                "license_metadata_match": audit["checks_by_recording"][recording_id]["license"].get("status"),
                "local_overlap_reasons": audit["checks_by_recording"][recording_id]["local_overlap_reasons"],
                "one_second_local_audio_overlaps": audit["checks_by_recording"][recording_id]["short_local_audio_overlaps"],
                "saved_fold4_id_overlaps": audit["checks_by_recording"][recording_id]["validation_id_overlaps"],
                "esc50_audio_overlaps": audit["checks_by_recording"][recording_id]["esc50_audio_overlaps"],
                "esc50_folds_compared": audit["esc50_folds_checked"],
            },
        }
        history = row.setdefault("provenance_review_history", [])
        if not isinstance(history, list):
            raise ProvenanceReviewError(f"{recording_id}: provenance history is not a list")
        history.append(event)
        note = f"{kind.capitalize()} {decision} by {reviewer} on {event_date}: {rationale}"
        previous = str(row.get("review_note", "")).strip()
        row["review_note"] = f"{previous} | {note}" if previous else note

    if _sha256(audit["tracker_path"]) != audit["tracker_sha256"]:
        raise ProvenanceReviewError("capture tracker changed during review; no decision was written")
    new_sha = _write_review_atomic(manifest_path, document, audit["manifest_sha256"])
    if _sha256(audit["tracker_path"]) != audit["tracker_sha256"]:
        raise ProvenanceReviewError("capture tracker changed during review; inspect manifest and tracker")

    audit["document"] = document
    audit["manifest_sha256"] = new_sha
    audit["rows"] = document["sources"]
    for dataset_name in audit["by_dataset"]:
        audit["by_dataset"][dataset_name] = [
            row for row in document["sources"] if _dataset_key(row) == dataset_name
        ]
    return audit, decision, True


def review_source_provenance(
    manifest_path: Path = DEFAULT_MANIFEST,
    tracker_path: Path = DEFAULT_TRACKER,
    reviewer: str | None = None,
    kind: str = "both",
    dataset: str = "all",
    include_reviewed: bool = False,
    audit_only: bool = False,
    esc50_root: Path | None = None,
    input_func=input,
    output_func=print,
) -> dict:
    manifest_path = Path(manifest_path)
    tracker_path = Path(tracker_path)
    if reviewer is None:
        reviewer = input_func("Reviewer name or initials: ").strip()
    reviewer = str(reviewer).strip()
    if not reviewer or len(reviewer) > 120 or any(character in reviewer for character in "\r\n"):
        raise ProvenanceReviewError("reviewer must be a nonempty, one-line value of at most 120 characters")
    if kind not in {"both", "license", "independence"}:
        raise ProvenanceReviewError("kind must be both, license, or independence")
    if dataset != "all" and dataset not in DATASET_NAMES:
        raise ProvenanceReviewError("dataset must be all, donateacry, or mini_speech_commands")
    if esc50_root is None:
        env_root = os.environ.get("ESC50_ROOT", "").strip()
        esc50_root = Path(env_root) if env_root else None

    audit = _preflight(manifest_path, tracker_path, esc50_root)
    audit["tracker_path"] = tracker_path
    _print_audit(audit, output_func)
    if audit_only:
        return {"state": "audit_only", "decisions_written": 0, "audit": audit}

    datasets = [dataset] if dataset != "all" else [
        name for name in DATASET_NAMES if audit["by_dataset"].get(name)
    ]
    kinds = ["license", "independence"] if kind == "both" else [kind]
    saved = {"approved": 0, "rejected": 0}
    pending = 0
    quit_requested = False
    for dataset_name in datasets:
        for review_kind in kinds:
            group = _pending_rows(audit, dataset_name, review_kind, include_reviewed)
            if not group:
                output_func(f"{DATASET_NAMES[dataset_name]} {review_kind}: no eligible rows.")
                continue
            audit, decision, wrote = _confirm_group(
                audit,
                dataset_name,
                review_kind,
                group,
                reviewer,
                input_func,
                output_func,
            )
            if wrote:
                saved[decision] += len(group)
            elif decision == "pending":
                pending += len(group)
            elif decision == "quit":
                quit_requested = True
                break
        if quit_requested:
            break

    output_func(
        "Provenance review session " + ("stopped" if quit_requested else "finished")
        + f": approved rows={saved['approved']}, rejected rows={saved['rejected']}, "
        + f"left pending this session={pending}."
    )
    output_func("Label review fields and the capture tracker were not changed.")
    return {
        "state": "stopped" if quit_requested else "complete",
        "decisions_written": saved["approved"] + saved["rejected"],
        "approved_rows": saved["approved"],
        "rejected_rows": saved["rejected"],
        "left_pending_this_session": pending,
        "manifest_sha256": audit["manifest_sha256"],
        "tracker_sha256": audit["tracker_sha256"],
        "fold5_accessed": False,
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--manifest", type=Path, default=DEFAULT_MANIFEST)
    parser.add_argument("--tracker", type=Path, default=DEFAULT_TRACKER)
    parser.add_argument("--reviewer", help="name or initials recorded with each decision")
    parser.add_argument("--kind", choices=("both", "license", "independence"), default="both")
    parser.add_argument(
        "--dataset",
        choices=("all", "donateacry", "mini_speech_commands"),
        default="all",
    )
    parser.add_argument(
        "--include-reviewed",
        action="store_true",
        help="allow explicit reassessment of already approved/rejected provenance decisions",
    )
    parser.add_argument("--audit-only", action="store_true", help="show checks without prompting or writing")
    parser.add_argument(
        "--esc50-root",
        type=Path,
        help="optional ESC-50 root; only audio files matching folds 1-4 are inspected",
    )
    args = parser.parse_args(argv)
    try:
        result = review_source_provenance(
            args.manifest,
            args.tracker,
            reviewer=args.reviewer,
            kind=args.kind,
            dataset=args.dataset,
            include_reviewed=args.include_reviewed,
            audit_only=args.audit_only,
            esc50_root=args.esc50_root,
        )
        if args.audit_only:
            audit = result["audit"]
            ready = audit["readiness"]
            print(
                "Readiness now: "
                f"{ready['state']}; pending_human_reviews={ready['pending_human_reviews']}; "
                f"overlaps={len(ready['possible_training_practice_overlaps'])}; "
                f"validation_errors={len(ready['validation_errors'])}."
            )
        return 0
    except (ProvenanceReviewError, AudioReviewError, BatchCollectionError, OSError) as error:
        print(f"Source provenance review blocked: {error}", file=os.sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
