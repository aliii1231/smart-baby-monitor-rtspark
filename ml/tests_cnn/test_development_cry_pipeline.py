from __future__ import annotations

import hashlib
import io
import json
from pathlib import Path
import tempfile
from unittest.mock import patch
import unittest

from ml.predict_board_practice import PracticePredictionError
from ml.run_board_cry_pipeline import build_result_payload, main, post_development_result


PRACTICE_RESULT = {
    "threshold": 0.2567673921585083,
    "clip_prediction": "CRY",
    "cry_event_confirmed": True,
    "windows": [
        {"probability": 0.31, "threshold_decision": "CRY"},
        {"probability": 0.28, "threshold_decision": "CRY"},
        {"probability": None, "threshold_decision": "NOT_SCORED"},
    ],
}


class DevelopmentCryPipelineTests(unittest.TestCase):
    def test_payload_contains_scores_hash_and_development_only_model_identity(self):
        with tempfile.TemporaryDirectory() as folder:
            wav = Path(folder) / "capture.wav"
            wav.write_bytes(b"bounded wav fixture")
            payload = build_result_payload(wav, "rtspark-01", PRACTICE_RESULT,
                                           "f4e69a7e-1bd8-4f80-a0d6-3548e22b2a10")
        self.assertEqual(payload["audio_sha256"], hashlib.sha256(b"bounded wav fixture").hexdigest())
        self.assertEqual(payload["score"], 0.31)
        self.assertEqual(payload["prediction"], "CRY")
        self.assertTrue(payload["development_only"])
        self.assertIn("step2a-seed2026-epoch31-", payload["model_version"])
        self.assertEqual(payload["window_scores"], [0.31, 0.28, None])

    def test_post_sends_json_metadata_without_audio_bytes(self):
        class Response:
            status = 201
            def __enter__(self): return self
            def __exit__(self, *_args): return None
            def read(self, _size): return b'{"result":{"result_id":"saved"}}'

        with patch("ml.run_board_cry_pipeline.urlopen", return_value=Response()) as send:
            saved = post_development_result("http://localhost:8000", {"audio_sha256": "a" * 64})
        request = send.call_args.args[0]
        self.assertEqual(request.full_url, "http://localhost:8000/development/cry-results")
        self.assertEqual(request.method, "POST")
        self.assertNotIn(b"bounded wav fixture", request.data)
        self.assertEqual(json.loads(request.data)["audio_sha256"], "a" * 64)
        self.assertEqual(saved["result_id"], "saved")

    def test_missing_wav_is_reported_without_posting(self):
        with patch("ml.run_board_cry_pipeline.predict_practice_wav",
                   side_effect=PracticePredictionError("cannot read WAV: missing")), \
             patch("builtins.print") as output:
            status = main(["--wav", "missing.wav"])
        self.assertEqual(status, 2)
        self.assertTrue(output.called)

    def test_inference_failure_is_reported_without_posting(self):
        with patch("ml.run_board_cry_pipeline.predict_practice_wav",
                   side_effect=RuntimeError("inference failed")), \
             patch("builtins.print") as output:
            status = main(["--wav", "capture.wav"])
        self.assertEqual(status, 2)
        self.assertTrue(output.called)


if __name__ == "__main__":
    unittest.main()
