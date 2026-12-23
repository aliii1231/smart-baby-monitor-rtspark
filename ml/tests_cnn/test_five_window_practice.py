import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import numpy as np
import soundfile as sf

from ml.analyze_five_window_practice import (
    PracticeExperimentError,
    analyze_practice_recordings,
)


class FiveWindowPracticeTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.audio_dir = Path(self.temporary.name) / "audio"
        self.audio_dir.mkdir()
        samples = np.arange(32_000, dtype=np.float64)
        audio = 0.2 * np.sin(2 * np.pi * 440 * samples / 16_000)
        self.wav_path = self.audio_dir / "practice_cry_test.wav"
        sf.write(self.wav_path, audio, 16_000, format="WAV", subtype="PCM_16")

    def tearDown(self):
        self.temporary.cleanup()

    @patch("ml.analyze_five_window_practice._load_frozen_artifacts",
           return_value=(object(), np.zeros(40), np.ones(40)))
    @patch("ml.analyze_five_window_practice._score_windows",
           return_value=np.asarray([0.9, 0.9, 0.1, 0.9, 0.9]))
    def test_five_window_comparison_preserves_baseline_and_reports_candidate_rules(
            self, score, load):
        result = analyze_practice_recordings(self.audio_dir, Path("unused"))
        recording = result["recordings"][0]

        self.assertIn("INFORMAL PRACTICE ONLY", result["notice"])
        self.assertEqual(result["window_starts"], [0, 4_000, 8_000, 12_000, 16_000])
        self.assertEqual(
            [row["start_sample"] for row in recording["windows"]],
            [0, 4_000, 8_000, 12_000, 16_000],
        )
        self.assertEqual(recording["expected_label"], "CRY")
        self.assertEqual(recording["baseline_prediction"], "NON_CRY")
        self.assertEqual(
            recording["candidate_predictions"],
            {
                "at_least_3_of_5": "CRY",
                "at_least_4_of_5": "CRY",
                "all_5": "NON_CRY",
                "3_consecutive_of_5": "NON_CRY",
            },
        )
        self.assertEqual(
            [row["probability"] for row in recording["windows"]],
            [0.9, 0.9, 0.1, 0.9, 0.9],
        )
        load.assert_called_once()
        score.assert_called_once()

    @patch("ml.analyze_five_window_practice._load_frozen_artifacts")
    def test_rejects_non_practice_and_invalid_duration_before_model_load(self, load):
        wrong_name = self.audio_dir / "recording.wav"
        self.wav_path.rename(wrong_name)
        with self.assertRaisesRegex(PracticeExperimentError, "no practice_\\*\\.wav"):
            analyze_practice_recordings(self.audio_dir, Path("unused"))
        load.assert_not_called()

        short_path = self.audio_dir / "practice_cry_short.wav"
        sf.write(short_path, np.zeros(16_000), 16_000,
                 format="WAV", subtype="PCM_16")
        with self.assertRaisesRegex(PracticeExperimentError, "exactly 32000 samples"):
            analyze_practice_recordings(self.audio_dir, Path("unused"))
        load.assert_not_called()

    @patch("ml.analyze_five_window_practice._load_frozen_artifacts",
           return_value=(object(), np.zeros(40), np.ones(40)))
    @patch("ml.analyze_five_window_practice._score_windows",
           return_value=np.asarray([0.8, 0.8, 0.8, 0.1, 0.1]))
    def test_experimental_three_consecutive_rule_uses_any_three_of_five(
            self, _score, _load):
        result = analyze_practice_recordings(self.audio_dir, Path("unused"))
        recording = result["recordings"][0]
        self.assertEqual(recording["baseline_prediction"], "NON_CRY")
        self.assertEqual(
            recording["candidate_predictions"]["3_consecutive_of_5"],
            "CRY",
        )
        self.assertEqual(
            recording["candidate_predictions"]["at_least_3_of_5"],
            "CRY",
        )

    @patch("ml.analyze_five_window_practice._load_frozen_artifacts",
           return_value=(object(), np.zeros(40), np.ones(40)))
    @patch("ml.analyze_five_window_practice._score_windows",
           return_value=np.asarray([0.9, 0.1, 0.9, 0.1, 0.1]))
    def test_five_window_baseline_keeps_historical_three_consecutive_rule(
            self, _score, _load):
        result = analyze_practice_recordings(self.audio_dir, Path("unused"))
        recording = result["recordings"][0]
        self.assertEqual(recording["baseline_prediction"], "NON_CRY")

    def test_rejects_wav_outside_practice_directory(self):
        outside = Path(self.temporary.name) / "practice_cry_outside.wav"
        outside.write_bytes(self.wav_path.read_bytes())
        with self.assertRaisesRegex(PracticeExperimentError, "directly inside"):
            from ml.analyze_five_window_practice import _read_practice_wav

            _read_practice_wav(outside, self.audio_dir)


if __name__ == "__main__":
    unittest.main()
