"""Run one local WAV through the frozen CNN for informal practice only."""

import argparse
from pathlib import Path
import sys

import numpy as np
import soundfile as sf

from .evaluate_board_cnn import (
    FROZEN_EPOCH,
    FROZEN_SEED,
    EVENT_WINDOWS,
    FROZEN_THRESHOLD,
    PCM16_SCALE,
    RECORDING_SAMPLES,
    SAMPLE_RATE,
    EvaluationError,
    _load_frozen_artifacts,
    _score_windows,
)
from .event_confirmation import confirmed_clips
from .pipeline import CONFIG, log_mel, window_audio


class PracticePredictionError(Exception):
    """The practice WAV is not a valid input recording."""


def _read_practice_wav(path: Path) -> np.ndarray:
    try:
        info = sf.info(str(path))
        if (info.format != "WAV" or info.subtype != "PCM_16" or info.channels != 1 or
                info.samplerate != SAMPLE_RATE or info.frames != RECORDING_SAMPLES):
            raise PracticePredictionError(
                f"WAV must be mono 16 kHz PCM16 with exactly {RECORDING_SAMPLES} samples"
            )
        pcm, sample_rate = sf.read(str(path), dtype="int16", always_2d=True)
    except PracticePredictionError:
        raise
    except (OSError, RuntimeError, ValueError) as error:
        raise PracticePredictionError(f"cannot read WAV: {error}") from error

    if sample_rate != SAMPLE_RATE or pcm.shape != (RECORDING_SAMPLES, 1):
        raise PracticePredictionError("WAV read returned incomplete or invalid audio dimensions")
    return pcm[:, 0].astype(np.float64) / PCM16_SCALE


def predict_practice_wav(path: Path, artifact_dir: Path) -> dict:
    audio = _read_practice_wav(Path(path))
    candidates = list(window_audio(audio))
    if (len(candidates) != EVENT_WINDOWS or
            [start for start, _, _ in candidates] !=
            [index * CONFIG["window_hop"] for index in range(EVENT_WINDOWS)]):
        raise PracticePredictionError("two-second WAV did not yield the three protocol windows")

    model, mean, std = _load_frozen_artifacts(Path(artifact_dir))
    mels = []
    records = []
    decisions = []
    for start_sample, window, status in candidates:
        row = {
            "start_sample": start_sample,
            "start_seconds": start_sample / SAMPLE_RATE,
            "status": status,
            "probability": None,
            "threshold_decision": "NOT_SCORED",
        }
        if status == "kept":
            mels.append(log_mel(window))
            records.append({
                "filename": Path(path).stem,
                "start_sample": start_sample,
            })
        decisions.append(row)

    scores = _score_windows(model, mels, mean, std)
    if scores.shape != (len(records),):
        raise EvaluationError("model score count does not match retained windows")

    positive = []
    score_index = 0
    for row in decisions:
        if row["status"] != "kept":
            continue
        score = float(scores[score_index])
        is_cry = score >= FROZEN_THRESHOLD
        row["status"] = "scored"
        row["probability"] = score
        row["threshold_decision"] = "CRY" if is_cry else "NON_CRY"
        positive.append(is_cry)
        score_index += 1

    clip_id = Path(path).stem
    event_counts = confirmed_clips(
        records,
        positive,
        [{"filename": clip_id}],
    )
    confirmed = event_counts[clip_id] > 0
    return {
        "notice": "INFORMAL PRACTICE ONLY - NOT PART OF THE INDEPENDENT EVALUATION SET",
        "wav_name": Path(path).name,
        "seed": FROZEN_SEED,
        "epoch": FROZEN_EPOCH,
        "threshold": FROZEN_THRESHOLD,
        "windows": decisions,
        "clip_prediction": "CRY" if confirmed else "NON_CRY",
        "cry_event_confirmed": confirmed,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--wav", type=Path, required=True,
                        help="one local mono 16 kHz PCM16 two-second WAV")
    parser.add_argument("--artifacts", type=Path, default=Path("data/ml/step2a"),
                        help="verified frozen Step 2A artifact directory")
    args = parser.parse_args()

    try:
        result = predict_practice_wav(args.wav, args.artifacts)
    except (PracticePredictionError, EvaluationError) as error:
        print(f"INFORMAL PRACTICE ONLY: prediction failed: {error}", file=sys.stderr)
        return 2

    print(result["notice"])
    print(
        f"WAV verified: mono PCM16, sample_rate={SAMPLE_RATE} Hz, "
        f"samples={RECORDING_SAMPLES}, duration={RECORDING_SAMPLES / SAMPLE_RATE:.3f} s"
    )
    print(
        f"model=seed-{result['seed']} epoch={result['epoch']} "
        f"threshold={result['threshold']:.16g} wav={result['wav_name']}"
    )
    for index, row in enumerate(result["windows"]):
        if row["probability"] is None:
            probability = "N/A"
        else:
            probability = f"{row['probability']:.9f}"
        print(
            f"window={index + 1} start_sample={row['start_sample']} "
            f"status={row['status']} cry_probability={probability} "
            f"threshold_decision={row['threshold_decision']}"
        )
    print(
        f"clip-level prediction={result['clip_prediction']} "
        f"cry_event_confirmed={int(result['cry_event_confirmed'])}"
    )
    print("INFORMAL PRACTICE ONLY - do not use as independent evaluation evidence.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
