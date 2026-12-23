"""Run bounded RT-Spark WAV inference and store a development-only result."""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
import sys
from urllib.error import HTTPError, URLError
from urllib.request import Request, urlopen
from uuid import uuid4

from ml.evaluate_board_cnn import FROZEN_ARTIFACT_HASHES
from ml.predict_board_practice import (
    EvaluationError,
    PracticePredictionError,
    predict_practice_wav,
)


MODEL_VERSION = f"step2a-seed2026-epoch31-{FROZEN_ARTIFACT_HASHES['selected.pt']}"
MAX_RESPONSE_BYTES = 16_384


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with Path(path).open("rb") as source:
        for block in iter(lambda: source.read(64 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def build_result_payload(wav_path: Path, device_id: str,
                         result: dict, result_id: str | None = None) -> dict:
    scores = [row["probability"] for row in result["windows"]]
    numeric_scores = [score for score in scores if score is not None]
    if not numeric_scores:
        raise PracticePredictionError("no audio windows were accepted for inference")
    prediction = result["clip_prediction"]
    return {
        "result_id": result_id or str(uuid4()),
        "device_id": device_id,
        "model_version": MODEL_VERSION,
        "audio_sha256": sha256_file(wav_path),
        "score": max(numeric_scores),
        "threshold": result["threshold"],
        "window_scores": scores,
        "window_decisions": [row["threshold_decision"] for row in result["windows"]],
        "prediction": prediction,
        "cry_event_confirmed": bool(result["cry_event_confirmed"]),
        "development_only": True,
    }


def post_development_result(backend_url: str, payload: dict, timeout: float = 5.0) -> dict:
    body = json.dumps(payload, allow_nan=False, separators=(",", ":")).encode("utf-8")
    request = Request(
        f"{backend_url.rstrip('/')}/development/cry-results",
        data=body,
        headers={"Content-Type": "application/json", "Accept": "application/json"},
        method="POST",
    )
    try:
        with urlopen(request, timeout=timeout) as response:
            if response.status != 201:
                raise RuntimeError(f"backend returned HTTP {response.status}")
            raw = response.read(MAX_RESPONSE_BYTES + 1)
    except HTTPError as error:
        raise RuntimeError(f"backend returned HTTP {error.code}") from error
    except (URLError, TimeoutError, OSError) as error:
        raise RuntimeError(f"could not reach backend: {error}") from error
    if len(raw) > MAX_RESPONSE_BYTES:
        raise RuntimeError("backend response exceeded the size limit")
    try:
        parsed = json.loads(raw)
    except (UnicodeDecodeError, json.JSONDecodeError) as error:
        raise RuntimeError("backend returned invalid JSON") from error
    if not isinstance(parsed, dict) or not isinstance(parsed.get("result"), dict):
        raise RuntimeError("backend response did not contain a saved result")
    return parsed["result"]


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--wav", type=Path, required=True,
                        help="one two-second mono 16 kHz PCM16 RT-Spark capture")
    parser.add_argument("--backend-url", default="http://127.0.0.1:8000")
    parser.add_argument("--device-id", default="rtspark-01")
    parser.add_argument("--artifacts", type=Path, default=Path("data/ml/step2a"))
    args = parser.parse_args(argv)
    try:
        prediction = predict_practice_wav(args.wav, args.artifacts)
        payload = build_result_payload(args.wav, args.device_id, prediction)
        saved = post_development_result(args.backend_url, payload)
    except (PracticePredictionError, EvaluationError, OSError, RuntimeError, ValueError) as error:
        print(f"DEVELOPMENT ONLY: cry inference pipeline failed: {error}", file=sys.stderr)
        return 2

    print("DEVELOPMENT ONLY - not a production alert")
    print(f"result_id={saved['result_id']} device_id={saved['device_id']}")
    print(f"model_version={saved['model_version']} audio_sha256={saved['audio_sha256']}")
    for index, (score, decision) in enumerate(
            zip(saved["window_scores"], saved["window_decisions"]), start=1):
        score_text = "N/A" if score is None else f"{score:.9f}"
        print(f"window={index} score={score_text} decision={decision}")
    print(f"score={saved['score']:.9f} threshold={saved['threshold']:.16g}")
    print(f"development_prediction={saved['prediction']} cry_event_confirmed={int(saved['cry_event_confirmed'])}")
    print(f"backend_saved_at={saved['received_at_utc']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
