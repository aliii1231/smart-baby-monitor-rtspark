"""Fold-4-only metrics and artifact replay. No held-out evaluation entry point."""
import argparse
import csv
import json
from pathlib import Path

import numpy as np
import torch
from sklearn.metrics import average_precision_score, confusion_matrix

from .cnn_data import require_folds
from .cnn_model import CryCNN
from .event_confirmation import confirmed_clips_three_consecutive
from .step1 import choose_threshold


def binary_metrics(truth, prediction):
    tn, fp, fn, tp = map(int, confusion_matrix(truth, prediction, labels=[0, 1]).ravel())
    return dict(confusion_matrix=[[tn, fp], [fn, tp]], precision=tp/max(1, tp+fp),
                recall=tp/max(1, tp+fn), f1=2*tp/max(1, 2*tp+fp+fn),
                false_positive_rate=fp/max(1, fp+tn), false_positives=fp, false_negatives=fn)


def evaluate(records, scores, clips, threshold=None):
    if not records or any(int(r["fold"]) != 4 for r in [*records, *clips]):
        raise ValueError("Step 2A evaluation accepts fold 4 only; fold 5 is sealed")
    scores = np.asarray(scores)
    if scores.shape != (len(records),) or not np.isfinite(scores).all():
        raise ValueError("Invalid prediction scores")
    truth = np.array([int(r["target"]) == 20 for r in records])
    threshold = choose_threshold(truth, scores) if threshold is None else threshold
    positive = scores >= threshold
    window = binary_metrics(truth, positive)
    window["average_precision"] = float(average_precision_score(truth, scores))
    # Keep the Step 2A fold-4 report on its historical protocol for replay.
    events = confirmed_clips_three_consecutive(records, positive, clips)
    clip = binary_metrics([int(r["target"]) == 20 for r in clips],
                          [events[r["filename"]] > 0 for r in clips])
    clip["total_clips"] = len(clips)
    clip["clips_without_retained_windows"] = len({r["filename"] for r in clips} -
                                                {r["filename"] for r in records})
    clip["events"] = sum(events.values())
    confusers = {}
    for category in sorted({r["category"] for r in clips if int(r["target"]) != 20}):
        mask = np.array([r["category"] == category for r in records])
        confusers[category] = dict(windows=int(mask.sum()), false_positives=int(positive[mask].sum()))
    return dict(threshold=float(threshold), window=window, clip=clip, confusers=confusers)


def predict(model, inputs, batch=64):
    model.eval()
    with torch.inference_mode():
        return np.concatenate([torch.sigmoid(model(torch.from_numpy(inputs[i:i+batch]))).numpy()
                               for i in range(0, len(inputs), batch)])


def baseline_comparison(records, clips):
    with Path("data/ml/step1/validation_predictions.csv").open(newline="") as handle:
        rows = list(csv.DictReader(handle))
    key = lambda r: (r["filename"], int(r["start_sample"]), int(r["target"]))
    if {key(r) for r in rows} != {key(r) for r in records} or len(rows) != len(records):
        raise ValueError("Baseline/CNN validation membership differs")
    mapping = {key(r): float(r["score"]) for r in rows}
    threshold = json.loads(Path("data/ml/step1/baseline.json").read_text())["threshold"]
    result = evaluate(records, [mapping[key(r)] for r in records], clips, threshold)
    if result["window"]["confusion_matrix"] != [[3231, 37], [34, 34]]:
        raise ValueError("Saved baseline does not reproduce Step 1")
    return result


def replay(directory):
    directory = Path(directory)
    state = torch.load(directory / "selected.pt", map_location="cpu", weights_only=True)
    model = CryCNN()
    model.load_state_dict(state)
    manifest = json.loads((directory / "selection.json").read_text())
    cache = np.load(directory / "validation.npz", allow_pickle=False)
    records = json.loads((directory / "validation_records.json").read_text())
    clips = json.loads((directory / "validation_clips.json").read_text())
    # Validate metadata BEFORE inference; normalization artifact is independently reloaded.
    if any(int(r["fold"]) != 4 for r in [*records, *clips]):
        raise ValueError("Fold 5 is sealed")
    norm = np.load(directory / "normalization.npz", allow_pickle=False)
    from .cnn_data import normalized
    scores = predict(model, normalized(cache["mels"], norm["mean"], norm["std"])[:, None])
    np.testing.assert_array_equal(scores, cache["scores"])
    result = evaluate(records, scores, clips, manifest["threshold"])
    if result != manifest["metrics"]:
        raise ValueError("Reloaded validation metrics differ")
    print("Artifact replay: exact validation scores and metrics reproduced", flush=True)
    return model


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--fold", type=int, default=4)
    parser.add_argument("--artifacts", type=Path, default=Path("data/ml/step2a"))
    args = parser.parse_args()
    require_folds([args.fold])
    if args.fold != 4:
        parser.error("Evaluation permits fold 4 only")
    torch.set_num_threads(2)
    replay(args.artifacts)


if __name__ == "__main__":
    main()
