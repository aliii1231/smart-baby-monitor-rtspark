"""Evaluate locked, local RT-Spark WAV recordings with the frozen Step 2A CNN."""

import argparse
from dataclasses import dataclass
import hashlib
import json
import os
from pathlib import Path, PureWindowsPath
import re
import sys

import numpy as np
import soundfile as sf
import torch

from .cnn_data import normalized
from .cnn_model import CryCNN
from .event_confirmation import confirmed_clips_three_consecutive
from .pipeline import CONFIG, log_mel, window_audio


FROZEN_SEED = 2026
FROZEN_EPOCH = 31
FROZEN_THRESHOLD = 0.2567673921585083
EVENT_WINDOWS = 3
MINIMUM_PER_CLASS = 20
SAMPLE_RATE = 16_000
RECORDING_SAMPLES = 32_000
PCM16_SCALE = 32768.0
MANIFEST_VERSION = 1
MAX_MANIFEST_BYTES = 1_000_000
MAX_RECORDINGS = 1_000

FROZEN_ARTIFACT_HASHES = {
    "selected.pt": "d795d101c32b407710f8aebe5784497b4ec78c125cab74e2aa28fe9a7dbe1ebf",
    "normalization.npz": "bd3ae3a1aa8b60fb36129334b910a508dd756e29170b8744d578e1a36799b951",
    "selection.json": "cb1031d57b59ed9b63e022c6876036e36ea9fa3d75774dcc9cf0e48a8e83fd57",
    "configuration.json": "dece485e7c38b24466dced67556065890b3ba53c403bb41fd16a58a796487add",
}

_ID_PATTERN = re.compile(r"[A-Za-z0-9][A-Za-z0-9._-]{0,63}\Z")
_SHA256_PATTERN = re.compile(r"[0-9a-fA-F]{64}\Z")


class EvaluationError(Exception):
    """The locked input set or frozen model artifacts are invalid."""


@dataclass(frozen=True)
class ManifestSample:
    sample_id: str
    label: str
    path: Path
    sha256: str


def _sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as source:
        for chunk in iter(lambda: source.read(64 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def load_locked_manifest(manifest_path: Path) -> tuple[list[ManifestSample], str]:
    try:
        resolved_manifest = Path(manifest_path).resolve(strict=True)
        if resolved_manifest.stat().st_size > MAX_MANIFEST_BYTES:
            raise EvaluationError("manifest exceeds the size limit")
        manifest_bytes = resolved_manifest.read_bytes()
        manifest = json.loads(manifest_bytes.decode("utf-8"))
    except EvaluationError:
        raise
    except (OSError, UnicodeDecodeError, json.JSONDecodeError) as error:
        raise EvaluationError(f"cannot read manifest: {error}") from error

    if not isinstance(manifest, dict):
        raise EvaluationError("manifest root must be an object")
    if (type(manifest.get("version")) is not int or
            manifest.get("version") != MANIFEST_VERSION or
            manifest.get("locked") is not True):
        raise EvaluationError("manifest must have version 1 and locked=true")
    raw_samples = manifest.get("samples")
    if not isinstance(raw_samples, list) or not raw_samples:
        raise EvaluationError("manifest samples must be a non-empty list")
    if len(raw_samples) > MAX_RECORDINGS:
        raise EvaluationError(f"manifest exceeds {MAX_RECORDINGS} recordings")

    root = resolved_manifest.parent
    samples = []
    seen_ids = set()
    seen_paths = set()
    class_counts = {"cry": 0, "non_cry": 0}
    for index, raw in enumerate(raw_samples):
        if not isinstance(raw, dict):
            raise EvaluationError(f"sample entry {index} must be an object")
        sample_id = raw.get("id")
        label = raw.get("label")
        relative_name = raw.get("file")
        expected_hash = raw.get("sha256")
        if not isinstance(sample_id, str) or not _ID_PATTERN.fullmatch(sample_id):
            raise EvaluationError(f"sample entry {index} has an invalid id")
        if sample_id.casefold() in seen_ids:
            raise EvaluationError(f"duplicate sample id: {sample_id}")
        seen_ids.add(sample_id.casefold())
        if not isinstance(label, str) or label not in class_counts:
            raise EvaluationError(f"sample {sample_id} label must be cry or non_cry")
        if not isinstance(relative_name, str) or not relative_name:
            raise EvaluationError(f"sample {sample_id} has no relative WAV path")
        relative_path = Path(relative_name)
        windows_path = PureWindowsPath(relative_name)
        if (relative_path.is_absolute() or windows_path.is_absolute() or
                windows_path.drive or ".." in relative_path.parts or
                ".." in windows_path.parts):
            raise EvaluationError(f"sample {sample_id} path must stay under the manifest directory")
        if relative_path.suffix.casefold() != ".wav":
            raise EvaluationError(f"sample {sample_id} must reference a WAV file")
        try:
            resolved_path = (root / relative_path).resolve(strict=True)
            common = os.path.commonpath(
                (os.path.normcase(str(root)), os.path.normcase(str(resolved_path)))
            )
        except (OSError, ValueError) as error:
            raise EvaluationError(f"sample {sample_id} path is unavailable: {error}") from error
        if common != os.path.normcase(str(root)) or not resolved_path.is_file():
            raise EvaluationError(f"sample {sample_id} path escapes the manifest directory")
        path_key = os.path.normcase(str(resolved_path))
        if path_key in seen_paths:
            raise EvaluationError(f"duplicate WAV path for sample {sample_id}")
        seen_paths.add(path_key)
        if not isinstance(expected_hash, str) or not _SHA256_PATTERN.fullmatch(expected_hash):
            raise EvaluationError(f"sample {sample_id} has an invalid SHA-256")
        try:
            actual_hash = _sha256_file(resolved_path)
        except OSError as error:
            raise EvaluationError(f"cannot hash sample {sample_id}: {error}") from error
        if actual_hash != expected_hash.lower():
            raise EvaluationError(f"sample {sample_id} SHA-256 does not match the locked manifest")
        class_counts[label] += 1
        samples.append(ManifestSample(sample_id, label, resolved_path, actual_hash))

    for label, count in class_counts.items():
        if count < MINIMUM_PER_CLASS:
            raise EvaluationError(
                f"manifest requires at least {MINIMUM_PER_CLASS} {label} recordings; found {count}"
            )
    return samples, hashlib.sha256(manifest_bytes).hexdigest()


def _read_recording(sample: ManifestSample) -> tuple[np.ndarray, str]:
    try:
        if _sha256_file(sample.path) != sample.sha256:
            raise EvaluationError(f"sample {sample.sample_id} changed after manifest validation")
        info = sf.info(str(sample.path))
        if (info.format != "WAV" or info.subtype != "PCM_16" or info.channels != 1 or
                info.samplerate != SAMPLE_RATE or info.frames != RECORDING_SAMPLES):
            raise EvaluationError(
                f"sample {sample.sample_id} must be mono 16 kHz PCM16 with exactly "
                f"{RECORDING_SAMPLES} samples"
            )
        pcm, rate = sf.read(str(sample.path), dtype="int16", always_2d=True)
        if _sha256_file(sample.path) != sample.sha256:
            raise EvaluationError(f"sample {sample.sample_id} changed while being read")
    except EvaluationError:
        raise
    except (OSError, RuntimeError, ValueError) as error:
        raise EvaluationError(f"sample {sample.sample_id} is not a readable complete WAV: {error}") from error
    if rate != SAMPLE_RATE or pcm.shape != (RECORDING_SAMPLES, 1):
        raise EvaluationError(f"sample {sample.sample_id} is incomplete or has invalid dimensions")
    pcm_hash = hashlib.sha256(pcm[:, 0].astype("<i2", copy=False).tobytes()).hexdigest()
    return pcm[:, 0].astype(np.float64) / PCM16_SCALE, pcm_hash


def _load_frozen_artifacts(artifact_dir: Path) -> tuple[CryCNN, np.ndarray, np.ndarray]:
    artifact_dir = Path(artifact_dir)
    try:
        hash_manifest = json.loads((artifact_dir / "sha256.json").read_text(encoding="utf-8"))
    except (OSError, UnicodeDecodeError, json.JSONDecodeError) as error:
        raise EvaluationError(f"cannot read frozen artifact hash manifest: {error}") from error
    if not isinstance(hash_manifest, dict):
        raise EvaluationError("frozen artifact hash manifest must be an object")
    for name, expected_hash in FROZEN_ARTIFACT_HASHES.items():
        if str(hash_manifest.get(name, "")).lower() != expected_hash:
            raise EvaluationError(f"artifact hash manifest does not pin {name}")
        try:
            actual_hash = _sha256_file(artifact_dir / name)
        except OSError as error:
            raise EvaluationError(f"cannot read frozen artifact {name}: {error}") from error
        if actual_hash != expected_hash:
            raise EvaluationError(f"frozen artifact hash mismatch: {name}")

    try:
        selection = json.loads((artifact_dir / "selection.json").read_text(encoding="utf-8"))
        configuration = json.loads((artifact_dir / "configuration.json").read_text(encoding="utf-8"))
    except (OSError, UnicodeDecodeError, json.JSONDecodeError) as error:
        raise EvaluationError(f"cannot read frozen artifact metadata: {error}") from error
    if not isinstance(selection, dict) or not isinstance(configuration, dict):
        raise EvaluationError("frozen artifact metadata must contain JSON objects")
    training = configuration.get("training")
    if not isinstance(training, dict):
        raise EvaluationError("frozen training configuration is invalid")
    if (selection.get("seed") != FROZEN_SEED or selection.get("best_epoch") != FROZEN_EPOCH or
            selection.get("threshold") != FROZEN_THRESHOLD):
        raise EvaluationError("artifacts are not the frozen seed-2026 epoch-31 selection")
    if (configuration.get("preprocessing") != CONFIG or
            configuration.get("parameter_count") != 11705 or
            FROZEN_SEED not in training.get("seeds", []) or
            training.get("event_windows") != EVENT_WINDOWS):
        raise EvaluationError("frozen artifact configuration does not match the protocol")

    try:
        with np.load(artifact_dir / "normalization.npz", allow_pickle=False) as normalization:
            mean = np.array(normalization["mean"], dtype=np.float32, copy=True)
            std = np.array(normalization["std"], dtype=np.float32, copy=True)
        if mean.shape != (40,) or std.shape != (40,) or not np.isfinite(mean).all() or \
                not np.isfinite(std).all() or np.any(std <= 0):
            raise EvaluationError("frozen normalization arrays are invalid")
        model = CryCNN()
        state = torch.load(artifact_dir / "selected.pt", map_location="cpu", weights_only=True)
        model.load_state_dict(state, strict=True)
    except EvaluationError:
        raise
    except (OSError, KeyError, ValueError, RuntimeError, TypeError) as error:
        raise EvaluationError(f"cannot load frozen model artifacts: {error}") from error
    model.eval()
    return model, mean, std


def _score_windows(model: CryCNN, mels: list[np.ndarray],
                   mean: np.ndarray, std: np.ndarray) -> np.ndarray:
    if not mels:
        return np.empty(0, dtype=np.float64)
    from threadpoolctl import threadpool_limits

    torch.set_num_threads(2)
    model.eval()
    features = np.stack(mels).astype(np.float32, copy=False)
    inputs = normalized(features, mean, std)[:, None]
    outputs = []
    with threadpool_limits(limits=1), torch.inference_mode():
        for start in range(0, len(inputs), 64):
            logits = model(torch.from_numpy(inputs[start:start + 64]))
            outputs.extend(torch.sigmoid(logits).cpu().numpy().tolist())
    scores = np.asarray(outputs, dtype=np.float64)
    if scores.shape != (len(mels),) or not np.isfinite(scores).all():
        raise EvaluationError("model returned invalid window scores")
    return scores


def _binary_metrics(truth: list[bool], predictions: list[bool]) -> dict:
    if len(truth) != len(predictions):
        raise EvaluationError("prediction and label counts differ")
    true_positive = sum(actual and predicted for actual, predicted in zip(truth, predictions))
    false_positive = sum(not actual and predicted for actual, predicted in zip(truth, predictions))
    false_negative = sum(actual and not predicted for actual, predicted in zip(truth, predictions))
    true_negative = sum(not actual and not predicted for actual, predicted in zip(truth, predictions))
    return {
        "confusion_matrix": [[true_negative, false_positive], [false_negative, true_positive]],
        "precision": true_positive / (true_positive + false_positive)
        if true_positive + false_positive else 0.0,
        "recall": true_positive / (true_positive + false_negative)
        if true_positive + false_negative else 0.0,
    }


def evaluate_manifest(manifest_path: Path, artifact_dir: Path) -> dict:
    samples, manifest_hash = load_locked_manifest(manifest_path)
    recordings = []
    seen_pcm_hashes = set()
    for sample in samples:
        audio, pcm_hash = _read_recording(sample)
        if pcm_hash in seen_pcm_hashes:
            raise EvaluationError(f"duplicate decoded PCM recording: {sample.sample_id}")
        seen_pcm_hashes.add(pcm_hash)
        recordings.append((sample, audio))

    model, mean, std = _load_frozen_artifacts(artifact_dir)
    mel_features = []
    retained_windows = []
    window_rows = []
    for sample, audio in recordings:
        candidate_count = 0
        for start_sample, window, status in window_audio(audio):
            candidate_count += 1
            row = {
                "sample_id": sample.sample_id,
                "label": sample.label,
                "start_sample": start_sample,
                "status": status,
                "score": None,
                "predicted_cry": None,
            }
            if status == "kept":
                mel_features.append(log_mel(window))
                retained_windows.append({
                    "filename": sample.sample_id,
                    "start_sample": start_sample,
                    "label": sample.label,
                })
                row["status"] = "scored"
            window_rows.append(row)
        if candidate_count != EVENT_WINDOWS:
            raise EvaluationError(f"sample {sample.sample_id} did not yield exactly three windows")

    scores = _score_windows(model, mel_features, mean, std)
    if len(scores) != len(retained_windows):
        raise EvaluationError("model score count does not match retained windows")
    window_truth = []
    window_predictions = []
    score_index = 0
    for row in window_rows:
        if row["status"] != "scored":
            continue
        score = float(scores[score_index])
        predicted = score >= FROZEN_THRESHOLD
        row["score"] = score
        row["predicted_cry"] = predicted
        window_truth.append(row["label"] == "cry")
        window_predictions.append(predicted)
        score_index += 1

    clip_records = [{"filename": sample.sample_id, "label": sample.label} for sample, _ in recordings]
    # The frozen independent-evaluation report retains the historical rule.
    event_counts = confirmed_clips_three_consecutive(
        retained_windows,
        window_predictions,
        clip_records,
    )
    event_decisions = [
        {
            "sample_id": sample.sample_id,
            "label": sample.label,
            "event": event_counts[sample.sample_id] > 0,
        }
        for sample, _ in recordings
    ]
    clip_truth = [entry["label"] == "cry" for entry in event_decisions]
    clip_predictions = [entry["event"] for entry in event_decisions]
    window_metrics = _binary_metrics(window_truth, window_predictions)
    window_metrics["scored_windows"] = len(window_truth)
    window_metrics["discarded_silence_windows"] = len(window_rows) - len(window_truth)
    clip_metrics = _binary_metrics(clip_truth, clip_predictions)
    clip_metrics["recordings"] = len(event_decisions)

    return {
        "protocol": "rt_spark_board_cnn_v1",
        "seed": FROZEN_SEED,
        "best_epoch": FROZEN_EPOCH,
        "threshold": FROZEN_THRESHOLD,
        "manifest_sha256": manifest_hash,
        "checkpoint_sha256": FROZEN_ARTIFACT_HASHES["selected.pt"],
        "normalization_sha256": FROZEN_ARTIFACT_HASHES["normalization.npz"],
        "class_counts": {
            "cry": sum(sample.label == "cry" for sample, _ in recordings),
            "non_cry": sum(sample.label == "non_cry" for sample, _ in recordings),
        },
        "window_metrics": window_metrics,
        "event_metrics": clip_metrics,
        "window_predictions": window_rows,
        "event_decisions": event_decisions,
    }


def write_report(report: dict, output_path: Path) -> None:
    output_path = Path(output_path)
    output_path.parent.mkdir(parents=True, exist_ok=True)
    try:
        with output_path.open("x", encoding="utf-8", newline="\n") as destination:
            json.dump(report, destination, indent=2, sort_keys=True, allow_nan=False)
            destination.write("\n")
    except FileExistsError as error:
        raise EvaluationError(f"refusing to overwrite report: {output_path}") from error
    except OSError as error:
        raise EvaluationError(f"cannot write report: {error}") from error


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--manifest", type=Path, required=True,
                        help="locked local JSON manifest")
    parser.add_argument("--artifacts", type=Path, default=Path("data/ml/step2a"),
                        help="verified frozen Step 2A artifact directory")
    parser.add_argument("--output", type=Path, required=True,
                        help="new local JSON report path; existing files are not overwritten")
    args = parser.parse_args()
    try:
        report = evaluate_manifest(args.manifest, args.artifacts)
        write_report(report, args.output)
    except EvaluationError as error:
        print(f"Evaluation rejected: {error}", file=sys.stderr)
        return 2
    print(
        f"Evaluation saved: recordings={report['event_metrics']['recordings']} "
        f"windows={report['window_metrics']['scored_windows']} "
        f"event_confusion={report['event_metrics']['confusion_matrix']}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
