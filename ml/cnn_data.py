"""Step 2A data boundary: reject fold 5 before any audio I/O."""
import csv
import hashlib
import json
from pathlib import Path

import numpy as np
import soundfile as sf

from .pipeline import (assert_disjoint_sources, effective_rows, fit_mel_normalization,
                       log_mel, mono_16k, window_audio)


def require_folds(folds, training=False):
    allowed = {1, 2, 3} if training else {1, 2, 3, 4}
    if not folds or not set(folds) <= allowed:
        raise ValueError("Step 2A: fold 5 is sealed; training permits only folds 1-3")


def read_clip(root, row):
    fold = int(row["fold"])
    require_folds([fold])
    name = row["filename"]
    if Path(name).name != name or "/" in name or "\\" in name or not name.startswith(f"{fold}-"):
        raise ValueError("Invalid filename or filename/fold mismatch")
    path = Path(root) / "audio" / name
    # Reject symlinks escaping the audio directory, including aliases to fold 5.
    resolved = path.resolve()
    if resolved.parent != (Path(root) / "audio").resolve() or not resolved.name.startswith(f"{fold}-"):
        raise ValueError("Audio path escapes its approved fold")
    audio, rate = sf.read(path, dtype="float64", always_2d=True)
    return mono_16k(audio, rate)


def load_data(root, folds=(1, 2, 3, 4)):
    require_folds(folds)
    metadata = Path(root) / "meta" / "esc50.csv"
    audit = json.loads(Path("docs/ml/step1/audit.json").read_text())
    digest = hashlib.sha256(metadata.read_bytes()).hexdigest()
    if digest != audit["metadata_sha256"]:
        raise ValueError("Metadata differs from the approved Step 1 audit")
    with metadata.open(newline="", encoding="utf-8") as handle:
        rows, excluded = effective_rows(list(csv.DictReader(handle)))
    assert_disjoint_sources(rows)  # Metadata only, including sealed-fold source IDs.
    selected = [r for r in rows if int(r["fold"]) in folds]
    records, samples, mels = [], [], []
    for index, row in enumerate(selected):
        for start, audio, status in window_audio(read_clip(root, row)):
            if status == "kept":
                records.append(dict(filename=row["filename"], fold=int(row["fold"]),
                                    target=int(row["target"]), category=row["category"],
                                    start_sample=start))
                samples.append(audio.astype(np.float32))
                mels.append(log_mel(audio))
        if (index + 1) % 200 == 0:
            print(f"Loaded {index + 1}/{len(selected)} approved clips; fold 5 unopened", flush=True)
    return np.stack(samples), np.stack(mels), records, selected, digest


def training_normalization(mels, records):
    train = np.array([r["fold"] in (1, 2, 3) for r in records])
    if not train.any():
        raise ValueError("No training frames for normalization")
    return fit_mel_normalization(mels[train])


def normalized(mels, mean, std):
    return ((mels - mean[..., None]) / std[..., None]).astype(np.float32)


def augment(samples, rng, config, training=True):
    """Noise floor magnitude is measured; white spectrum/gain spread are heuristics."""
    samples = np.asarray(samples, dtype=np.float64)
    if not training or rng.random() < config["unchanged_probability"]:
        return samples.copy(), 0
    result = samples * 10 ** (rng.uniform(*config["gain_db"]) / 20)
    if rng.random() < config["noise_probability"]:
        noise = rng.normal(size=len(samples))
        noise -= noise.mean()
        noise *= (rng.uniform(*config["noise_rms_pcm16"]) / 32768) / np.sqrt(np.mean(noise**2))
        result += noise
    clipped = int(np.count_nonzero((result < -1) | (result > 32767 / 32768)))
    result = np.clip(result, -1, 32767 / 32768)
    return result - result.mean(), clipped
