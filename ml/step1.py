"""Audit all folds, fit on 1-3, and evaluate only fold 4. Run as python -m ml.step1."""
import argparse
from collections import Counter, defaultdict
import csv
import hashlib
import json
import os
from pathlib import Path
import platform
import warnings

import numpy as np
import soundfile as sf
from sklearn.exceptions import ConvergenceWarning
from sklearn.linear_model import LogisticRegression
from sklearn.metrics import confusion_matrix, precision_recall_curve
from sklearn.preprocessing import StandardScaler
from threadpoolctl import threadpool_limits

from .pipeline import (CONFIG, assert_disjoint_sources, effective_rows, fit_mel_normalization,
                       log_mel, mfcc_statistics, mono_16k, source_overlaps,
                       split_for_fold, window_audio)


def write_json(path, value):
    path.write_text(json.dumps(value, indent=2, sort_keys=True) + "\n", encoding="utf-8")


def choose_threshold(labels, scores):
    precision, recall, thresholds = precision_recall_curve(labels, scores)
    f1 = 2 * precision[:-1] * recall[:-1] / np.maximum(precision[:-1] + recall[:-1], 1e-15)
    best = np.flatnonzero(f1 == f1.max())[-1]
    return float(thresholds[best])


def run(root, output, report_dir, audit_only=False):
    output.mkdir(parents=True, exist_ok=True)
    report_dir.mkdir(parents=True, exist_ok=True)
    metadata = root / "meta" / "esc50.csv"
    with metadata.open(newline="", encoding="utf-8") as handle:
        rows = list(csv.DictReader(handle))
    if len({row["filename"] for row in rows}) != len(rows):
        raise ValueError("Duplicate metadata filenames")
    classes = {int(row["target"]): row["category"] for row in rows}
    if set(classes) != set(range(50)) or classes[20] != "crying_baby":
        raise ValueError("Expected all ESC-50 classes and target 20=crying_baby")
    overlaps = source_overlaps(rows)
    print("src_file overlaps:", {key: len(value) for key, value in overlaps.items()}, flush=True)
    write_json(report_dir / "source_overlap.json", overlaps)
    effective, excluded = effective_rows(rows)
    excluded_names = {r["filename"] for r in excluded}
    effective_overlap = source_overlaps(effective)
    print("Effective src_file overlaps:", {k: len(v) for k, v in effective_overlap.items()}, flush=True)
    print("Excluded validation clips:", sorted(excluded_names), flush=True)

    counts = defaultdict(Counter)
    file_hashes, pcm_hashes = defaultdict(list), defaultdict(list)
    mels, records = [], []
    for index, row in enumerate(rows):
        fold, target = int(row["fold"]), int(row["target"])
        if Path(row["filename"]).name != row["filename"]:
            raise ValueError("Metadata filename must be a basename")
        path = root / "audio" / row["filename"]
        count = counts[(fold, target)]
        count["clips"] += 1
        count["excluded_clips"] += int(row["filename"] in excluded_names)
        file_hashes[hashlib.sha256(path.read_bytes()).hexdigest()].append(row["filename"])
        audio, rate = sf.read(path, dtype="float64", always_2d=True)
        pcm_digest = hashlib.sha256()
        pcm_digest.update(f"{rate}:{audio.shape}:".encode())
        pcm_digest.update(audio.astype("<f8").tobytes())
        pcm_hashes[pcm_digest.hexdigest()].append(row["filename"])
        for start, samples, status in window_audio(mono_16k(audio, rate)):
            count["candidate"] += 1
            count[status] += 1
            if status == "kept" and row["filename"] in excluded_names:
                count["excluded_kept"] += 1
            if (status == "kept" and fold != 5 and not audit_only and
                    row["filename"] not in excluded_names):
                mels.append(log_mel(samples))
                records.append(dict(filename=row["filename"], fold=fold, target=target,
                                    category=row["category"], start_sample=start))
        if (index + 1) % 200 == 0:
            print(f"Audited {index + 1}/{len(rows)} clips", flush=True)

    duplicate_groups = {"wav_sha256": [v for v in file_hashes.values() if len(v) > 1],
                        "pcm_sha256": [v for v in pcm_hashes.values() if len(v) > 1]}
    filename_split = {r["filename"]: split_for_fold(int(r["fold"])) for r in rows}
    cross_duplicates = [group for group in duplicate_groups["pcm_sha256"]
                        if len({filename_split[name] for name in group
                                if name not in excluded_names}) > 1]
    audit = dict(python=platform.python_version(), preprocessing=CONFIG,
                 metadata_sha256=hashlib.sha256(metadata.read_bytes()).hexdigest(),
                 source_overlap=overlaps, duplicate_audio_groups=duplicate_groups,
                 effective_source_overlap=effective_overlap,
                 excluded_validation_clips=sorted(excluded_names),
                 cross_split_pcm_duplicates=cross_duplicates,
                 held_out_predictions_computed=False)
    fields = ["fold", "target", "category", "clips", "candidate", "kept", "silent", "padded",
              "excluded_clips", "excluded_kept"]
    with (report_dir / "counts.csv").open("w", newline="", encoding="utf-8") as handle:
        writer = csv.DictWriter(handle, fieldnames=fields)
        writer.writeheader()
        for (fold, target), count in sorted(counts.items()):
            writer.writerow(dict(fold=fold, target=target, category=classes[target],
                                 **{k: count[k] for k in fields[3:]}))
    audit["fold_counts"] = {}
    for fold in range(1, 6):
        total = sum((c for (f, _), c in counts.items() if f == fold), Counter())
        cry = counts[(fold, 20)]
        audit["fold_counts"][fold] = dict(total, cry_clips=cry["clips"],
            noncry_clips=total["clips"] - cry["clips"], cry_kept=cry["kept"],
            noncry_kept=total["kept"] - cry["kept"],
            effective_clips=total["clips"] - total["excluded_clips"],
            effective_kept=total["kept"] - total["excluded_kept"])
        print(f"Fold {fold}: {audit['fold_counts'][fold]}", flush=True)
    print("Duplicate groups:", {k: len(v) for k, v in duplicate_groups.items()}, flush=True)
    write_json(report_dir / "audit.json", audit)
    if audit_only:
        print("Audit only: no model fitted or evaluated.")
        return
    assert_disjoint_sources(effective)
    if cross_duplicates:
        raise ValueError("Cross-split duplicate audio; see audit.json. Training stopped.")
    for fold in range(1, 6):
        if any(counts[(fold, target)]["clips"] == 0 for target in range(50)):
            raise ValueError("A fold is missing a class")

    mels = np.stack(mels)
    folds = np.array([r["fold"] for r in records])
    labels = np.array([int(r["target"] == 20) for r in records])
    train, val = folds <= 3, folds == 4
    if {r["target"] for r in records if r["fold"] <= 3} != set(range(50)):
        raise ValueError("Silence filtering removed an entire training class")
    mel_mean, mel_std = fit_mel_normalization(mels[train])
    # Conventional MFCCs are computed from unstandardized log-mel powers.
    # Their 40 summary features are standardized using training windows only.
    # The separately saved per-mel normalizer is for log-mel model inputs in Step 2.
    features = mfcc_statistics(mels)
    scaler = StandardScaler().fit(features[train])
    model = LogisticRegression(C=1.0, class_weight="balanced", solver="lbfgs",
                               max_iter=2000, random_state=42)
    with warnings.catch_warnings():
        warnings.simplefilter("error", ConvergenceWarning)
        model.fit(scaler.transform(features[train]), labels[train])
    scores = model.predict_proba(scaler.transform(features[val]))[:, 1]
    truth = labels[val]
    threshold = choose_threshold(truth, scores)
    prediction = scores >= threshold
    tn, fp, fn, tp = confusion_matrix(truth, prediction, labels=[0, 1]).ravel()
    metrics = dict(threshold=threshold, threshold_rule="max validation F1; ties higher threshold",
        confusion_matrix=[[int(tn), int(fp)], [int(fn), int(tp)]],
        matrix_labels=["noncry", "cry"], precision=float(tp / max(1, tp + fp)),
        recall=float(tp / max(1, tp + fn)), f1=float(2 * tp / max(1, 2 * tp + fp + fn)),
        false_positive_rate=float(fp / max(1, fp + tn)),
        evaluation_fold=4, held_out_evaluated=False, retained_windows=int(val.sum()),
        seed=42, iterations=int(model.n_iter_[0]))
    write_json(report_dir / "validation.json", metrics)
    val_records = [r for r in records if r["fold"] == 4]
    with (report_dir / "confusers.csv").open("w", newline="", encoding="utf-8") as handle:
        writer = csv.writer(handle)
        writer.writerow(["target", "category", "retained_windows", "false_positives", "fpr"])
        for target in sorted(set(range(50)) - {20}):
            mask = np.array([r["target"] == target for r in val_records])
            n, errors = int(mask.sum()), int(prediction[mask].sum())
            writer.writerow([target, classes[target], n, errors, errors / n if n else "NA"])
    with (output / "validation_predictions.csv").open("w", newline="", encoding="utf-8") as handle:
        writer = csv.DictWriter(handle, fieldnames=list(val_records[0]) + ["score", "prediction"])
        writer.writeheader()
        for record, score, pred in zip(val_records, scores, prediction):
            writer.writerow(dict(record, score=float(score), prediction=int(pred)))
    write_json(output / "baseline.json", dict(preprocessing=CONFIG, threshold=threshold,
        mel_mean=mel_mean.tolist(), mel_std=mel_std.tolist(),
        feature_mean=scaler.mean_.tolist(), feature_scale=scaler.scale_.tolist(),
        coefficients=model.coef_.tolist(), intercept=model.intercept_.tolist(),
        classes=model.classes_.tolist(), metadata_sha256=audit["metadata_sha256"]))
    print("Fold 4 validation:", json.dumps(metrics, indent=2), flush=True)
    print("Fold 5: integrity/count audit only; no features, predictions or threshold tuning.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--esc50-root", default=os.environ.get("ESC50_ROOT"))
    parser.add_argument("--output", type=Path, default=Path("data/ml/step1"))
    parser.add_argument("--report-dir", type=Path, default=Path("docs/ml/step1"))
    parser.add_argument("--audit-only", action="store_true")
    args = parser.parse_args()
    if not args.esc50_root:
        parser.error("Set ESC50_ROOT or supply --esc50-root")
    with threadpool_limits(limits=1):
        run(Path(args.esc50_root), args.output, args.report_dir, args.audit_only)


if __name__ == "__main__":
    main()
