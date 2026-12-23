"""Fixed three-seed Step 2A experiment. Fold 5 is deliberately inaccessible."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import time

import numpy as np
import torch
from sklearn.metrics import average_precision_score
from threadpoolctl import threadpool_limits

from .cnn_data import augment, load_data, normalized, require_folds, training_normalization
from .cnn_model import CryCNN, seed_everything
from .evaluate_cnn import baseline_comparison, evaluate, predict, replay
from .pipeline import CONFIG, log_mel
from .step1 import write_json

CONFIG_PATH = Path("ml/configs/cnn_step2a.json")


def fit_epoch(model, optimizer, samples, labels, mean, std, rng, config):
    model.train()
    loss_fn = torch.nn.BCEWithLogitsLoss(pos_weight=torch.tensor(config["positive_weight"]))
    order = rng.permutation(len(samples))
    total, saturation = 0.0, 0
    for start in range(0, len(order), config["batch_size"]):
        indices = order[start:start + config["batch_size"]]
        features = []
        for index in indices:
            audio, clipped = augment(samples[index], rng, config)
            features.append(log_mel(audio))
            saturation += clipped
        inputs = torch.from_numpy(normalized(np.stack(features), mean, std)[:, None])
        truth = torch.from_numpy(labels[indices].astype(np.float32))
        optimizer.zero_grad(set_to_none=True)
        logits = model(inputs)
        if logits.shape != truth.shape:
            raise RuntimeError("Invalid output shape")
        loss = loss_fn(logits, truth)
        if not torch.isfinite(loss):
            raise RuntimeError("Nonfinite loss")
        loss.backward()
        if any(p.grad is None or not torch.isfinite(p.grad).all() for p in model.parameters()):
            raise RuntimeError("Missing or nonfinite gradient")
        torch.nn.utils.clip_grad_norm_(model.parameters(), config["gradient_clip"], error_if_nonfinite=True)
        optimizer.step()
        total += loss.item() * len(indices)
    return total / len(samples), saturation


def optimizer_for(model, config):
    return torch.optim.AdamW(model.parameters(), lr=config["learning_rate"],
                            weight_decay=config["weight_decay"])


def smoke(root, output, config):
    # Separate loader invocation: not even validation audio is loaded by this run.
    samples, mels, records, _, _ = load_data(root, (1, 2, 3))
    labels = np.array([int(r["target"] == 20) for r in records])
    mean, std = training_normalization(mels, records)
    indices = np.r_[np.flatnonzero(labels)[:32], np.flatnonzero(labels == 0)[:32]]
    seed_everything(42, config["torch_threads"])
    model = CryCNN()
    loss, saturation = fit_epoch(model, optimizer_for(model, config), samples[indices], labels[indices],
                                mean, std, np.random.default_rng(42), config)
    path = output / "smoke.pt"
    torch.save(model.state_dict(), path)
    restored = CryCNN()
    restored.load_state_dict(torch.load(path, weights_only=True))
    inputs = normalized(mels[indices], mean, std)[:, None]
    np.testing.assert_array_equal(predict(model, inputs), predict(restored, inputs))
    path.unlink()  # Exact known file owned by this smoke run; no formal weights retained.
    print(f"SMOKE PASS: windows=64 loss={loss:.8f} finite gradients/output; checkpoint replay PASS; weights deleted", flush=True)
    write_json(output / "smoke_result.json", dict(loss=loss, windows=64, finite_gradients=True,
               checkpoint_reproduced=True, weights_deleted=True, folds=[1, 2, 3], saturation=saturation))


def formal(root, output, config):
    if not (output / "smoke_result.json").exists() or (output / "smoke.pt").exists():
        raise RuntimeError("Require passed smoke run with discarded weights")
    if any((output / f"seed_{seed}.pt").exists() for seed in config["seeds"]):
        raise RuntimeError("Formal artifacts already exist; refusing an unapproved repeat experiment")
    started = time.perf_counter()
    samples, mels, records, clips, metadata_hash = load_data(root)
    folds = np.array([r["fold"] for r in records])
    labels = np.array([int(r["target"] == 20) for r in records])
    train, val = folds <= 3, folds == 4
    if (int(train.sum()), int(labels[train].sum()), int(val.sum()), int(labels[val].sum())) != (9850, 214, 3336, 68):
        raise ValueError("Effective split counts differ from Step 1")
    if {r["target"] for r in records if r["fold"] <= 3} != set(range(50)):
        raise ValueError("Training must use all 49 noncry classes")
    val_records = [r for r in records if r["fold"] == 4]
    val_clips = [r for r in clips if int(r["fold"]) == 4]
    baseline = baseline_comparison(val_records, val_clips)
    mean, std = training_normalization(mels, records)
    original = json.loads(Path("data/ml/step1/baseline.json").read_text())
    np.testing.assert_allclose(mean, original["mel_mean"], rtol=0, atol=1e-10)
    np.testing.assert_allclose(std, original["mel_std"], rtol=0, atol=1e-10)
    np.savez(output / "normalization.npz", mean=mean, std=std)
    write_json(output / "configuration.json", dict(training=config, preprocessing=CONFIG,
               metadata_sha256=metadata_hash, python=platform.python_version(), torch=torch.__version__,
               parameter_count=sum(p.numel() for p in CryCNN().parameters())))
    write_json(output / "validation_records.json", val_records)
    write_json(output / "validation_clips.json", val_clips)
    inputs = normalized(mels[val], mean, std)[:, None]
    train_samples, train_labels = samples[train], labels[train]
    del samples
    results = []
    for seed in config["seeds"]:
        seed_everything(seed, config["torch_threads"])
        rng = np.random.default_rng(seed)
        model = CryCNN()
        optimizer = optimizer_for(model, config)
        best_ap, patience_reference, stale, best_epoch = -1., -1., 0, 0
        history = []
        seed_start = time.perf_counter()
        path = output / f"seed_{seed}.pt"
        for epoch in range(1, config["max_epochs"] + 1):
            tick = time.perf_counter()
            loss, saturation = fit_epoch(model, optimizer, train_samples, train_labels, mean, std, rng, config)
            scores = predict(model, inputs)
            ap = float(average_precision_score(labels[val], scores))
            if ap > best_ap:
                best_ap, best_epoch = ap, epoch
                torch.save(model.state_dict(), path)
            if ap >= patience_reference + config["min_delta"]:
                patience_reference, stale = ap, 0
            else:
                stale += 1
            entry = dict(epoch=epoch, loss=loss, validation_ap=ap, seconds=time.perf_counter()-tick,
                         saturated_samples=saturation, stale_epochs=stale)
            history.append(entry)
            write_json(output / f"history_{seed}.json", history)
            print(f"seed={seed} epoch={epoch} loss={loss:.6f} val_AP={ap:.6f} best={best_epoch} stale={stale} seconds={entry['seconds']:.2f}", flush=True)
            if stale >= config["patience"]:
                break
        model.load_state_dict(torch.load(path, weights_only=True))
        scores = predict(model, inputs)
        metrics = evaluate(val_records, scores, val_clips)
        result = dict(seed=seed, epochs=len(history), best_epoch=best_epoch,
                      training_seconds=time.perf_counter()-seed_start, metrics=metrics)
        results.append(result)
        np.save(output / f"scores_{seed}.npy", scores)
        write_json(output / f"result_{seed}.json", result)
        print("TRAINING SUMMARY " + json.dumps(result), flush=True)
    selected = sorted(results, key=lambda r: (-r["metrics"]["window"]["f1"],
                      r["metrics"]["window"]["false_positive_rate"],
                      -r["metrics"]["window"]["recall"], r["seed"]))[0]
    (output / "selected.pt").write_bytes((output / f"seed_{selected['seed']}.pt").read_bytes())
    write_json(output / "selection.json", dict(seed=selected["seed"], threshold=selected["metrics"]["threshold"],
               metrics=selected["metrics"], best_epoch=selected["best_epoch"]))
    np.savez(output / "validation.npz", mels=mels[val], scores=np.load(output / f"scores_{selected['seed']}.npy"))
    aggregates = {}
    for level in ("window", "clip"):
        aggregates[level] = {}
        for metric in ("precision", "recall", "f1", "false_positive_rate") + (("average_precision",) if level == "window" else ()):
            values = [r["metrics"][level][metric] for r in results]
            aggregates[level][metric] = dict(mean=float(np.mean(values)), sample_std=float(np.std(values, ddof=1)))
    write_json(output / "results.json", dict(seeds=results, aggregate=aggregates, baseline=baseline,
               selected_seed=selected["seed"], total_seconds=time.perf_counter()-started))
    replay(output)
    print("AGGREGATES " + json.dumps(aggregates), flush=True)
    print(f"SELECTED seed={selected['seed']} threshold={selected['metrics']['threshold']}", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--esc50-root", default=os.environ.get("ESC50_ROOT"))
    parser.add_argument("--train-folds", type=int, nargs="+", default=[1, 2, 3])
    parser.add_argument("--validation-fold", type=int, default=4)
    parser.add_argument("--smoke", action="store_true")
    parser.add_argument("--output", type=Path, default=Path("data/ml/step2a"))
    args = parser.parse_args()
    require_folds(args.train_folds, training=True)
    require_folds([args.validation_fold])
    if args.train_folds != [1, 2, 3] or args.validation_fold != 4:
        parser.error("Protocol fixed: train folds 1-3 and validation fold 4")
    if not args.esc50_root:
        parser.error("Set ESC50_ROOT or --esc50-root")
    config = json.loads(CONFIG_PATH.read_text())
    args.output.mkdir(parents=True, exist_ok=True)
    with threadpool_limits(limits=config["blas_threads"]):
        (smoke if args.smoke else formal)(Path(args.esc50_root), args.output, config)


if __name__ == "__main__":
    main()
