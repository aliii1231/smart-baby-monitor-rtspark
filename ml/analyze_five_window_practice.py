"""Compare five-window cry rules on local practice WAVs only."""

import argparse
from pathlib import Path
import sys

import numpy as np
import soundfile as sf

from .evaluate_board_cnn import (
    FROZEN_EPOCH,
    FROZEN_SEED,
    FROZEN_THRESHOLD,
    PCM16_SCALE,
    RECORDING_SAMPLES,
    SAMPLE_RATE,
    EvaluationError,
    _load_frozen_artifacts,
    _score_windows,
)
from .event_confirmation import confirmed_clips_three_consecutive
from .pipeline import CONFIG, log_mel


PRACTICE_AUDIO_DIR = Path("data/audio")
WINDOW_SAMPLES = CONFIG["window_samples"]
EXPERIMENTAL_HOP_SAMPLES = 4_000
WINDOW_STARTS = tuple(
    range(0, RECORDING_SAMPLES - WINDOW_SAMPLES + 1, EXPERIMENTAL_HOP_SAMPLES)
)
BASELINE_WINDOW_INDICES = (0, 2, 4)


class PracticeExperimentError(Exception):
    """Practice recordings are missing or invalid for this experiment."""


def _expected_label(path: Path) -> str:
    if path.stem.startswith("practice_cry_"):
        return "CRY"
    if path.stem.startswith("practice_noncry_"):
        return "NON_CRY"
    raise PracticeExperimentError(
        f"practice WAV name must begin with practice_cry_ or practice_noncry_: {path.name}"
    )


def _read_practice_wav(path: Path, audio_dir: Path) -> tuple[np.ndarray, str]:
    try:
        resolved_dir = Path(audio_dir).resolve(strict=True)
        resolved_path = Path(path).resolve(strict=True)
    except OSError as error:
        raise PracticeExperimentError(f"practice WAV is unavailable: {error}") from error
    if (resolved_path.parent != resolved_dir or resolved_path.name != Path(path).name or
            Path(path).suffix.casefold() != ".wav"):
        raise PracticeExperimentError("input must be a WAV directly inside the practice audio directory")
    label = _expected_label(Path(path))

    try:
        info = sf.info(str(resolved_path))
        if (info.format != "WAV" or info.subtype != "PCM_16" or info.channels != 1 or
                info.samplerate != SAMPLE_RATE or info.frames != RECORDING_SAMPLES):
            raise PracticeExperimentError(
                f"WAV must be mono 16 kHz PCM16 with exactly {RECORDING_SAMPLES} samples"
            )
        pcm, sample_rate = sf.read(str(resolved_path), dtype="int16", always_2d=True)
    except PracticeExperimentError:
        raise
    except (OSError, RuntimeError, ValueError) as error:
        raise PracticeExperimentError(f"cannot read WAV: {error}") from error
    if sample_rate != SAMPLE_RATE or pcm.shape != (RECORDING_SAMPLES, 1):
        raise PracticeExperimentError("WAV read returned incomplete or invalid audio dimensions")
    return pcm[:, 0].astype(np.float64) / PCM16_SCALE, label


def _analyze_recording(path: Path, audio: np.ndarray, label: str, model,
                       mean: np.ndarray, std: np.ndarray) -> dict:
    rows = []
    mels = []
    scored_indices = []
    for index, start_sample in enumerate(WINDOW_STARTS):
        samples = np.asarray(
            audio[start_sample:start_sample + WINDOW_SAMPLES], dtype=np.float64
        )
        if samples.shape != (WINDOW_SAMPLES,):
            raise PracticeExperimentError(f"{path.name} did not yield five complete windows")
        samples = samples - samples.mean()
        rms = float(np.sqrt(np.mean(samples * samples)))
        status = "silent" if rms < CONFIG["silence_rms"] else "kept"
        row = {
            "start_sample": start_sample,
            "status": status,
            "probability": None,
            "threshold_decision": "NOT_SCORED",
        }
        if status == "kept":
            mels.append(log_mel(samples))
            scored_indices.append(index)
        rows.append(row)

    scores = _score_windows(model, mels, mean, std)
    if scores.shape != (len(scored_indices),):
        raise EvaluationError("model score count does not match retained practice windows")
    for index, score in zip(scored_indices, scores):
        probability = float(score)
        is_cry = probability >= FROZEN_THRESHOLD
        rows[index]["status"] = "scored"
        rows[index]["probability"] = probability
        rows[index]["threshold_decision"] = "CRY" if is_cry else "NON_CRY"

    baseline_records = []
    baseline_positive = []
    for index in BASELINE_WINDOW_INDICES:
        row = rows[index]
        if row["status"] == "scored":
            baseline_records.append({
                "filename": path.stem,
                "start_sample": row["start_sample"],
            })
            baseline_positive.append(row["probability"] >= FROZEN_THRESHOLD)
    # Preserve the baseline used in the historical five-window comparison.
    baseline_events = confirmed_clips_three_consecutive(
        baseline_records,
        baseline_positive,
        [{"filename": path.stem}],
    )

    positive = [
        row["status"] == "scored" and row["probability"] >= FROZEN_THRESHOLD
        for row in rows
    ]
    decisions = {
        "at_least_3_of_5": sum(positive) >= 3,
        "at_least_4_of_5": sum(positive) >= 4,
        "all_5": all(positive),
        "3_consecutive_of_5": any(
            all(positive[start:start + 3]) for start in range(3)
        ),
    }
    return {
        "wav_name": path.name,
        "expected_label": label,
        "windows": rows,
        "baseline_prediction": "CRY" if baseline_events[path.stem] else "NON_CRY",
        "candidate_predictions": {
            name: "CRY" if confirmed else "NON_CRY"
            for name, confirmed in decisions.items()
        },
    }


def analyze_practice_recordings(
    audio_dir: Path = PRACTICE_AUDIO_DIR,
    artifact_dir: Path = Path("data/ml/step2a"),
) -> dict:
    audio_dir = Path(audio_dir)
    try:
        resolved_dir = audio_dir.resolve(strict=True)
        if not resolved_dir.is_dir():
            raise PracticeExperimentError("practice audio path is not a directory")
        paths = sorted(audio_dir.glob("practice_*.wav"), key=lambda item: item.name.casefold())
    except PracticeExperimentError:
        raise
    except OSError as error:
        raise PracticeExperimentError(f"cannot access practice audio directory: {error}") from error
    if not paths:
        raise PracticeExperimentError(f"no practice_*.wav recordings found in {audio_dir}")

    recordings = []
    for path in paths:
        audio, label = _read_practice_wav(path, audio_dir)
        recordings.append((path, audio, label))

    model, mean, std = _load_frozen_artifacts(Path(artifact_dir))
    results = [
        _analyze_recording(path, audio, label, model, mean, std)
        for path, audio, label in recordings
    ]
    return {
        "notice": "INFORMAL PRACTICE ONLY - NOT INDEPENDENT EVALUATION EVIDENCE",
        "seed": FROZEN_SEED,
        "epoch": FROZEN_EPOCH,
        "threshold": FROZEN_THRESHOLD,
        "window_starts": list(WINDOW_STARTS),
        "recordings": results,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--artifacts", type=Path, default=Path("data/ml/step2a"),
                        help="verified frozen Step 2A artifact directory")
    args = parser.parse_args()

    try:
        result = analyze_practice_recordings(artifact_dir=args.artifacts)
    except (PracticeExperimentError, EvaluationError) as error:
        print(f"INFORMAL PRACTICE ONLY: analysis failed: {error}", file=sys.stderr)
        return 2

    print(result["notice"])
    print(
        f"model=seed-{result['seed']} epoch={result['epoch']} "
        f"threshold={result['threshold']:.16g} "
        f"experimental_starts={','.join(map(str, result['window_starts']))}"
    )
    for recording in result["recordings"]:
        print(
            f"\nrecording={recording['wav_name']} "
            f"expected={recording['expected_label']} "
            f"baseline_3_window={recording['baseline_prediction']}"
        )
        for index, row in enumerate(recording["windows"], start=1):
            probability = (
                "N/A" if row["probability"] is None
                else f"{row['probability']:.9f}"
            )
            print(
                f"window={index} start_sample={row['start_sample']} "
                f"status={row['status']} cry_probability={probability} "
                f"threshold_decision={row['threshold_decision']}"
            )
        for rule, prediction in recording["candidate_predictions"].items():
            print(f"experimental_rule={rule} prediction={prediction}")
    print("\nINFORMAL PRACTICE ONLY - do not use as independent evaluation evidence.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
