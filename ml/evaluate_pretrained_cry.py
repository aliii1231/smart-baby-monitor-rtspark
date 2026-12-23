"""Development-only evaluation of the standalone INT8 pretrained cry model.

Threshold candidates are explored on ESC-50 folds 1-2. The selected threshold
is frozen before fold-3 audio is prepared or scored. Fold 4 and fold 5 are not
opened. This is a development result, not a claim of strict source independence.
"""

import argparse
import csv
from datetime import datetime, timezone
import hashlib
import json
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np

from ml.pretrained_cry_inference import (
    DEFAULT_MODEL,
    PretrainedCryError,
    _load_interpreter,
    _tensor_quantization,
    _validate_model_tensors,
    cry_score_from_logits,
    dequantize_logits,
    extract_log_mel_patches,
    predict_patches,
    quantize_log_mel_patch,
    read_wav_16k_mono,
)


CANDIDATE_THRESHOLDS = (0.047, 0.05, 0.10, 0.50)
REPO_ROOT = Path(__file__).resolve().parents[1]
DEFAULT_RESAMPLER = REPO_ROOT / ".venv-cnn" / "Scripts" / "python.exe"
PREPARER_MODULE = "ml.prepare_pretrained_cry_dev_audio"


class PretrainedCryEvaluationError(ValueError):
    """Dataset, model-contract, or evaluation-report error."""


def confusion_metrics(records: list[dict], threshold: float) -> dict:
    tp = fp = tn = fn = 0
    for record in records:
        actual = int(record["target"] == 20)
        predicted = int(float(record["cry_score"]) >= threshold)
        if actual and predicted:
            tp += 1
        elif actual:
            fn += 1
        elif predicted:
            fp += 1
        else:
            tn += 1

    precision = tp / (tp + fp) if tp + fp else 0.0
    recall = tp / (tp + fn) if tp + fn else 0.0
    specificity = tn / (tn + fp) if tn + fp else 0.0
    f1 = 2 * precision * recall / (precision + recall) if precision + recall else 0.0
    total = tp + fp + tn + fn
    return {
        "threshold": float(threshold),
        "matrix_true_rows_predicted_columns_noncry_cry": [[tn, fp], [fn, tp]],
        "tn": tn, "fp": fp, "fn": fn, "tp": tp,
        "accuracy": (tp + tn) / total if total else 0.0,
        "precision": precision,
        "recall": recall,
        "specificity": specificity,
        "f1": f1,
        "count": total,
    }


def choose_exploratory_threshold(records: list[dict]) -> dict:
    if not records:
        raise PretrainedCryEvaluationError("no fold-1/2 scores for threshold selection")
    metrics = [confusion_metrics(records, threshold) for threshold in CANDIDATE_THRESHOLDS]
    chosen = max(metrics, key=lambda item: (item["f1"], item["threshold"]))
    return {
        "candidate_thresholds": list(CANDIDATE_THRESHOLDS),
        "selection_rule": "maximum fold-1/2 F1 among listed candidates; ties choose the higher threshold",
        "selected_threshold": chosen["threshold"],
        "selected_fold_1_2_metrics": chosen,
        "metrics_by_candidate": metrics,
    }


def score_distribution(records: list[dict]) -> dict:
    groups: dict[str, list[float]] = {}
    for record in records:
        groups.setdefault(record["label"], []).append(float(record["cry_score"]))
        groups.setdefault(f"category:{record['category']}", []).append(
            float(record["cry_score"])
        )
    result = {}
    quantiles = (0, 10, 25, 50, 75, 90, 100)
    for name, scores in sorted(groups.items()):
        values = np.asarray(scores, dtype=np.float64)
        result[name] = {
            "count": int(values.size),
            "mean": float(np.mean(values)),
            "std": float(np.std(values, ddof=0)),
            "min": float(np.min(values)),
            "max": float(np.max(values)),
            "percentiles": {
                str(q): float(np.percentile(values, q)) for q in quantiles
            },
        }
    return result


def verify_documented_output_contract(model_path: Path) -> dict:
    """Check real INT8 output against the documented dequantize/softmax/sum rule."""
    interpreter = _load_interpreter(model_path)
    input_detail, output_detail = _validate_model_tensors(interpreter)
    time = np.arange(16_000, dtype=np.float32) / np.float32(16_000)
    synthetic = np.float32(0.1) * np.sin(np.float32(2 * np.pi * 440) * time)
    patch = extract_log_mel_patches(synthetic)[0]
    quantized_input = quantize_log_mel_patch(patch, input_detail)
    interpreter.set_tensor(input_detail["index"], quantized_input)
    interpreter.invoke()
    raw_logits = interpreter.get_tensor(output_detail["index"])
    if raw_logits.shape != (1, 521) or raw_logits.dtype != np.int8:
        raise PretrainedCryEvaluationError(
            f"runtime output violates documented contract: {raw_logits.shape}/{raw_logits.dtype}"
        )

    scale, zero_point = _tensor_quantization(output_detail)
    reference_logits = (
        raw_logits.reshape(-1).astype(np.float32) - np.float32(zero_point)
    ) * np.float32(scale)
    shifted = reference_logits - np.max(reference_logits)
    reference_probs = np.exp(shifted).astype(np.float32)
    reference_probs /= np.sum(reference_probs, dtype=np.float32)
    reference_score = float(np.sum(reference_probs[[19, 20]], dtype=np.float32))
    production_score = cry_score_from_logits(
        dequantize_logits(raw_logits, output_detail)
    )
    difference = abs(reference_score - production_score)
    if difference > 1e-7:
        raise PretrainedCryEvaluationError(
            f"documented output-contract check failed (absolute delta {difference})"
        )

    return {
        "status": "passed",
        "method": "synthetic 440 Hz patch; runtime INT8 output independently dequantized with (q-zero_point)*scale, float32 softmax over all 521 classes, then probabilities 19+20 summed",
        "input_shape": [int(value) for value in input_detail["shape"]],
        "input_dtype": str(np.dtype(input_detail["dtype"])),
        "input_quantization": {
            "scale": _tensor_quantization(input_detail)[0],
            "zero_point": _tensor_quantization(input_detail)[1],
        },
        "output_shape": [int(value) for value in output_detail["shape"]],
        "output_dtype": str(np.dtype(output_detail["dtype"])),
        "output_quantization": {"scale": scale, "zero_point": zero_point},
        "reference_cry_score": reference_score,
        "module_cry_score": production_score,
        "absolute_difference": difference,
    }, interpreter


def _prepare_fold(
    resampler_python: Path,
    esc50_root: Path,
    output_dir: Path,
    folds: tuple[int, ...],
    excluded_source_ids: set[str] | None = None,
) -> dict:
    command = [
        str(resampler_python), "-m", PREPARER_MODULE,
        "--esc50-root", str(esc50_root),
        "--output-dir", str(output_dir),
        "--folds", *(str(fold) for fold in folds),
    ]
    if excluded_source_ids:
        command.extend(("--exclude-source-id", *sorted(excluded_source_ids)))
    try:
        subprocess.run(command, cwd=REPO_ROOT, check=True)
    except FileNotFoundError as error:
        raise PretrainedCryEvaluationError(
            f"SciPy resampler Python was not found: {resampler_python}"
        ) from error
    except subprocess.CalledProcessError as error:
        raise PretrainedCryEvaluationError(
            f"fold-{','.join(map(str, folds))} audio preparation failed (exit {error.returncode})"
        ) from error
    manifest_path = output_dir / "prepared_manifest.json"
    try:
        return json.loads(manifest_path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as error:
        raise PretrainedCryEvaluationError("prepared audio manifest is unreadable") from error


def _score_prepared(
    manifest: dict,
    prepared_dir: Path,
    interpreter,
) -> list[dict]:
    rows = []
    for source in manifest["audio_files"]:
        wav = prepared_dir / source["prepared_filename"]
        waveform = read_wav_16k_mono(wav)
        patches = extract_log_mel_patches(waveform)
        prediction = predict_patches(patches, interpreter)
        rows.append({
            **source,
            "cry_score": prediction["cry_score"],
            "patch_count": prediction["patch_count"],
            "patch_cry_scores": prediction["patch_cry_scores"],
        })
    return rows


def _sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with Path(path).open("rb") as handle:
        for block in iter(lambda: handle.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def _make_output_dir(output_dir: Path | None) -> Path:
    if output_dir is None:
        stamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ")
        output_dir = REPO_ROOT / "reports" / "pretrained_cry_dev" / f"esc50_folds1-3_{stamp}"
    output_dir = Path(output_dir)
    if output_dir.exists():
        raise PretrainedCryEvaluationError(
            f"refusing to overwrite existing result directory: {output_dir}"
        )
    output_dir.mkdir(parents=True, exist_ok=False)
    return output_dir


def _write_per_file_csv(path: Path, records: list[dict]) -> None:
    threshold_fields = {
        threshold: f"pred_at_{threshold:.3f}" for threshold in CANDIDATE_THRESHOLDS
    }
    fields = [
        "filename", "source_id", "fold", "category", "target", "label",
        "cry_score", "patch_count", *threshold_fields.values(),
    ]
    with path.open("w", newline="", encoding="utf-8") as handle:
        writer = csv.DictWriter(handle, fieldnames=fields)
        writer.writeheader()
        for record in records:
            row = {field: record.get(field, "") for field in fields}
            row["cry_score"] = f"{float(record['cry_score']):.9f}"
            for threshold, field in threshold_fields.items():
                row[field] = int(float(record["cry_score"]) >= threshold)
            writer.writerow(row)


def run_evaluation(
    esc50_root: Path,
    model_path: Path = DEFAULT_MODEL,
    output_dir: Path | None = None,
    resampler_python: Path = DEFAULT_RESAMPLER,
) -> tuple[Path, dict]:
    esc50_root = Path(esc50_root).resolve()
    if not esc50_root.is_dir():
        raise PretrainedCryEvaluationError(f"ESC-50 root does not exist: {esc50_root}")
    if not Path(resampler_python).is_file():
        raise PretrainedCryEvaluationError(
            f"SciPy resampler Python not found: {resampler_python}; pass --resampler-python"
        )

    contract, interpreter = verify_documented_output_contract(Path(model_path))
    fold12_rows: list[dict]
    fold3_rows: list[dict]
    with tempfile.TemporaryDirectory(prefix="pretrained_cry_esc50_dev_") as scratch:
        scratch_root = Path(scratch)
        fold12_dir = scratch_root / "folds_1_2"
        fold3_dir = scratch_root / "fold_3"

        fold12_manifest = _prepare_fold(
            Path(resampler_python), esc50_root, fold12_dir, (1, 2)
        )
        fold12_rows = _score_prepared(fold12_manifest, fold12_dir, interpreter)
        threshold_selection = choose_exploratory_threshold(fold12_rows)
        frozen_threshold = threshold_selection["selected_threshold"]
        fold12_source_ids = {
            row["source_id"] for row in fold12_manifest["audio_files"]
        }

        # Fold 3 is prepared only after threshold selection. Metadata source IDs
        # shared with folds 1-2 are excluded before their WAVs are opened.
        fold3_manifest = _prepare_fold(
            Path(resampler_python), esc50_root, fold3_dir, (3,),
            fold12_source_ids,
        )
        fold3_rows = _score_prepared(fold3_manifest, fold3_dir, interpreter)

    if len(fold12_rows) != 800 or len(fold3_rows) != 400 - len(
        fold3_manifest["excluded_shared_source_rows"]
    ):
        raise PretrainedCryEvaluationError(
            f"unexpected selected clip counts: folds1-2={len(fold12_rows)}, fold3={len(fold3_rows)}"
        )
    if sum(row["target"] == 20 for row in fold12_rows) != 16:
        raise PretrainedCryEvaluationError("unexpected fold-1/2 cry clip count")
    if sum(row["target"] == 20 for row in fold3_rows) != 8:
        raise PretrainedCryEvaluationError("unexpected fold-3 cry clip count")
    if fold12_source_ids & {row["source_id"] for row in fold3_rows}:
        raise PretrainedCryEvaluationError("source IDs overlap across threshold and holdout partitions")

    out_dir = _make_output_dir(output_dir)
    all_rows = fold12_rows + fold3_rows
    per_file_path = out_dir / "per_file_scores.csv"
    _write_per_file_csv(per_file_path, all_rows)

    holdout_metrics = [
        confusion_metrics(fold3_rows, threshold)
        for threshold in CANDIDATE_THRESHOLDS
    ]
    summary = {
        "evaluation": "development-only pretrained cry model; folds 1-2 used for exploratory threshold selection; fold 3 held out from threshold selection",
        "dataset": {
            "name": "ESC-50",
            "citation": "Karol J. Piczak, ESC: Dataset for Environmental Sound Classification, ACM Multimedia 2015, DOI 10.1145/2733373.2806390",
            "dataset_license": "CC BY-NC 3.0 Unported; per-recording terms and attributions are in the ESC-50 LICENSE file",
            "noncommercial_use": True,
            "folds_with_audio_opened": [1, 2, 3],
            "fold4_or_fold5_audio_opened": False,
            "fold_1_2_clips": len(fold12_rows),
            "fold_1_2_cry": sum(row["target"] == 20 for row in fold12_rows),
            "fold_1_2_noncry": sum(row["target"] != 20 for row in fold12_rows),
            "fold_3_clips": len(fold3_rows),
            "fold_3_cry": sum(row["target"] == 20 for row in fold3_rows),
            "fold_3_noncry": sum(row["target"] != 20 for row in fold3_rows),
            "fold_3_excluded_shared_source_rows": fold3_manifest["excluded_shared_source_rows"],
            "fold_3_excluded_shared_source_ids": fold3_manifest["excluded_shared_source_ids"],
            "fold_3_noncry_categories": sorted({
                row["category"] for row in fold3_rows if row["target"] != 20
            }),
            "source_overlap_limitation": "fold 3 was held out from this evaluation's threshold selection; source-level overlap with the pretrained model's AudioSet or private training/capture sources was not verified",
        },
        "model": {
            "path": str(Path(model_path)),
            "sha256": _sha256(Path(model_path)),
            "preprocessing": "unchanged ml.pretrained_cry_inference frontend; ESC-50 WAVs converted from mono 44.1 kHz to mono 16 kHz PCM16 using scipy.signal.resample_poly(up=160, down=441, Kaiser beta=5)",
            "output_contract_check": contract,
        },
        "threshold_selection": threshold_selection,
        "fold_3_holdout": {
            "selected_threshold_frozen_from_folds_1_2": frozen_threshold,
            "metrics_by_candidate": holdout_metrics,
            "score_distributions": score_distribution(fold3_rows),
            "interpretation": "threshold-held-out by ESC-50 fold; small positive count and unverified cross-dataset source independence prevent a strict unbiased/independent accuracy claim",
        },
        "fold_1_2_exploratory_score_distributions": score_distribution(fold12_rows),
        "per_file_scores_csv": per_file_path.name,
        "candidate_threshold_source": "The model card cites an INT8 best threshold near 0.047, while its narrative also mentions approximately 0.03-0.05 and approximately 0.10. Thresholds 0.047, 0.05, 0.10, and 0.50 are therefore reported as exploratory candidates, not assumed operating points.",
        "interpretation_limitations": [
            "The per-file ESC-50 cry_baby label applies to the whole 5-second clip; it does not guarantee that every model patch contains audible crying.",
            "The dataset has a 1:49 cry-to-noncry class ratio; accuracy alone is not used to judge the model.",
            "This is not RT-Spark microphone validation and does not establish deployment performance.",
        ],
    }
    (out_dir / "summary.json").write_text(
        json.dumps(summary, indent=2, sort_keys=True) + "\n", encoding="utf-8"
    )
    attribution = (
        "# Development evaluation attribution\n\n"
        "Dataset: ESC-50 by Karol J. Piczak, *ESC: Dataset for Environmental Sound Classification*, "
        "ACM Multimedia 2015, DOI: https://doi.org/10.1145/2733373.2806390.\n\n"
        "Dataset-level license: CC BY-NC 3.0 Unported. Per-recording license terms and credits "
        "are listed in the original ESC-50 LICENSE file. This report contains scores and metadata, "
        "not redistributed WAV audio.\n\n"
        "Model: chayuto/yamnet-cry-distill-int8, MIT, https://huggingface.co/chayuto/yamnet-cry-distill-int8.\n"
    )
    (out_dir / "ATTRIBUTION.md").write_text(attribution, encoding="utf-8")
    return out_dir, summary


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--esc50-root", type=Path, required=True)
    parser.add_argument("--model", type=Path, default=DEFAULT_MODEL)
    parser.add_argument("--output-dir", type=Path,
                        help="new result directory; must not already exist")
    parser.add_argument("--resampler-python", type=Path, default=DEFAULT_RESAMPLER,
                        help="SciPy-enabled Python used only for WAV conversion")
    args = parser.parse_args(argv)
    try:
        out_dir, summary = run_evaluation(
            args.esc50_root, args.model, args.output_dir, args.resampler_python
        )
    except (PretrainedCryEvaluationError, PretrainedCryError, OSError,
            RuntimeError, ValueError) as error:
        print(f"pretrained cry development evaluation failed: {error}", file=sys.stderr)
        return 2
    selected = summary["threshold_selection"]["selected_threshold"]
    holdout = summary["fold_3_holdout"]
    selected_metrics = next(
        result for result in holdout["metrics_by_candidate"]
        if result["threshold"] == selected
    )
    print(f"output_dir={out_dir}")
    print(f"per_file_scores={out_dir / 'per_file_scores.csv'}")
    print(f"fold1_2_selected_threshold={selected:.3f}")
    print(f"fold3_holdout_metrics={json.dumps(selected_metrics, sort_keys=True)}")
    print("fold3 is threshold-held-out development data, not a strict independent evaluation")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
