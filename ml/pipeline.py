"""Deterministic audio preprocessing; no board or network access."""
from itertools import combinations
from math import gcd

import numpy as np
from scipy.fft import dct, rfft
from scipy.signal import resample_poly, windows

CONFIG = dict(sample_rate=16000, window_samples=16000, window_hop=8000,
              silence_rms=0.0001, n_fft=512, stft_hop=160, win_length=400,
              n_mels=40, fmin=80, fmax=7600, n_mfcc=20,
              mel_scale="HTK", mel_norm="none", center=False,
              log_power_floor=1e-10, hann="periodic")

# User-approved metadata-only exclusions. Fold 5 remains intact.
VALIDATION_EXCLUDED_SOURCES = frozenset({"209698", "234879"})


def effective_rows(rows):
    excluded = [r for r in rows if int(r["fold"]) == 4 and
                str(r["src_file"]) in VALIDATION_EXCLUDED_SOURCES]
    names = {r["filename"] for r in excluded}
    return [r for r in rows if r["filename"] not in names], excluded


def split_for_fold(fold):
    if fold in (1, 2, 3):
        return "train"
    if fold == 4:
        return "validation"
    if fold == 5:
        return "held_out"
    raise ValueError(f"Invalid fold: {fold}")


def source_overlaps(rows):
    groups = {name: set() for name in ("train", "validation", "held_out")}
    for row in rows:
        groups[split_for_fold(int(row["fold"]))].add(str(row["src_file"]))
    return {f"{a}/{b}": sorted(groups[a] & groups[b])
            for a, b in combinations(groups, 2)}


def assert_disjoint_sources(rows):
    overlaps = source_overlaps(rows)
    if any(overlaps.values()):
        raise ValueError(f"Source recording leakage: {overlaps}")
    return overlaps


def mono_16k(audio, sample_rate):
    audio = np.asarray(audio, dtype=np.float64)
    if audio.ndim == 2:
        audio = audio.mean(axis=1)
    if audio.ndim != 1 or not np.isfinite(audio).all() or sample_rate <= 0:
        raise ValueError("Invalid audio shape, samples, or sample rate")
    divisor = gcd(sample_rate, CONFIG["sample_rate"])
    return resample_poly(audio, CONFIG["sample_rate"] // divisor,
                         sample_rate // divisor) if sample_rate != 16000 else audio


def window_audio(audio):
    """Full windows plus one incomplete candidate if the last grid point is partial.

    A 5 s clip yields 9 full windows, with no artificial trailing padded window.
    An off-grid ending produces one rejected partial candidate; never zero-pad it.
    """
    length, hop = CONFIG["window_samples"], CONFIG["window_hop"]
    full = max(0, (len(audio) - length) // hop + 1)
    partial = int(len(audio) < length or (len(audio) - length) % hop != 0)
    for index in range(full + partial):
        start = index * hop
        if index == full:
            yield start, None, "padded"
            continue
        samples = np.asarray(audio[start:start + length], dtype=np.float64)
        samples = samples - samples.mean()
        rms = np.sqrt(np.mean(samples * samples))
        yield start, samples, "silent" if rms < CONFIG["silence_rms"] else "kept"


def mel_filters():
    mel = lambda hz: 2595 * np.log10(1 + np.asarray(hz) / 700)
    points = 700 * (10 ** (np.linspace(mel(80), mel(7600), 42) / 2595) - 1)
    frequencies = np.fft.rfftfreq(512, 1 / 16000)
    lower = (frequencies[None, :] - points[:-2, None]) / np.diff(points)[:-1, None]
    upper = (points[2:, None] - frequencies[None, :]) / np.diff(points)[1:, None]
    return np.maximum(0, np.minimum(lower, upper))


MEL_FILTERS = mel_filters()
HANN = np.pad(windows.hann(400, sym=False), (56, 56))


def log_mel(samples):
    if len(samples) != 16000:
        raise ValueError("Expected exactly 16000 samples")
    frames = np.lib.stride_tricks.sliding_window_view(samples, 512)[::160]
    power = np.abs(rfft(frames * HANN, axis=1)) ** 2
    return (10 * np.log10(np.maximum(MEL_FILTERS @ power.T, 1e-10))).astype(np.float32)


def fit_mel_normalization(train_mels):
    # Only call with folds 1-3. Equal weight for each frame of each retained window.
    mean = train_mels.mean(axis=(0, 2), dtype=np.float64)
    variance = np.mean(train_mels.astype(np.float64) ** 2, axis=(0, 2)) - mean ** 2
    return mean, np.sqrt(np.maximum(variance, 1e-12))


def mfcc_statistics(mels):
    """20 orthonormal DCT-II coefficients, time mean and population std."""
    coefficients = dct(mels, type=2, axis=1, norm="ortho")[:, :20, :]
    return np.concatenate((coefficients.mean(axis=2), coefficients.std(axis=2)), axis=1)
