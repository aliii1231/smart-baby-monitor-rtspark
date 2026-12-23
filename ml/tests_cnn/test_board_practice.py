import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

import numpy as np
import soundfile as sf

from ml.evaluate_board_cnn import FROZEN_THRESHOLD
from ml.predict_board_practice import (
    PracticePredictionError,
    predict_practice_wav,
)


class BoardPracticeTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.wav_path = Path(self.temporary.name) / "practice.wav"
        time_axis = np.arange(32_000) / 16_000
        audio = 0.2 * np.sin(2 * np.pi * 440 * time_axis)
        sf.write(self.wav_path, audio, 16_000, format="WAV", subtype="PCM_16")

    def tearDown(self):
        self.temporary.cleanup()

    @patch("ml.predict_board_practice._load_frozen_artifacts",
           return_value=(object(), np.zeros(40), np.ones(40)))
    @patch("ml.predict_board_practice._score_windows",
           return_value=np.asarray([FROZEN_THRESHOLD, 0.8, 0.9]))
    def test_three_positive_windows_confirm_practice_event(self, score, load):
        result = predict_practice_wav(self.wav_path, Path("unused"))
        self.assertIn("INFORMAL PRACTICE ONLY", result["notice"])
        self.assertEqual(result["threshold"], FROZEN_THRESHOLD)
        self.assertEqual(result["clip_prediction"], "CRY")
        self.assertTrue(result["cry_event_confirmed"])
        self.assertEqual([row["start_sample"] for row in result["windows"]],
                         [0, 8_000, 16_000])
        self.assertEqual(
            [row["threshold_decision"] for row in result["windows"]],
            ["CRY", "CRY", "CRY"],
        )
        load.assert_called_once()
        score.assert_called_once()

    @patch("ml.predict_board_practice._load_frozen_artifacts")
    def test_rejects_non_two_second_wav_before_loading_model(self, load):
        short_path = Path(self.temporary.name) / "short.wav"
        sf.write(short_path, np.zeros(16_000), 16_000,
                 format="WAV", subtype="PCM_16")
        with self.assertRaisesRegex(PracticePredictionError, "exactly 32000 samples"):
            predict_practice_wav(short_path, Path("unused"))
        load.assert_not_called()

    @patch("ml.predict_board_practice._load_frozen_artifacts")
    def test_rejects_wrong_rate_and_stereo_wav_before_loading_model(self, load):
        wrong_rate = Path(self.temporary.name) / "wrong_rate.wav"
        sf.write(wrong_rate, np.zeros(16_000), 8_000,
                 format="WAV", subtype="PCM_16")
        with self.assertRaisesRegex(PracticePredictionError, "mono 16 kHz PCM16"):
            predict_practice_wav(wrong_rate, Path("unused"))
        stereo = Path(self.temporary.name) / "stereo.wav"
        sf.write(stereo, np.zeros((32_000, 2)), 16_000,
                 format="WAV", subtype="PCM_16")
        with self.assertRaisesRegex(PracticePredictionError, "mono 16 kHz PCM16"):
            predict_practice_wav(stereo, Path("unused"))
        load.assert_not_called()

    @patch("ml.predict_board_practice._load_frozen_artifacts",
           return_value=(object(), np.zeros(40), np.ones(40)))
    @patch("ml.predict_board_practice._score_windows",
           return_value=np.asarray([0.9, 0.9, 0.1]))
    def test_first_adjacent_positive_pair_confirms_practice_event(self, score, _load):
        result = predict_practice_wav(self.wav_path, Path("unused"))
        self.assertEqual(
            [row["threshold_decision"] for row in result["windows"]],
            ["CRY", "CRY", "NON_CRY"],
        )
        self.assertEqual(result["clip_prediction"], "CRY")
        self.assertTrue(result["cry_event_confirmed"])
        score.assert_called_once()

    @patch("ml.predict_board_practice._load_frozen_artifacts",
           return_value=(object(), np.zeros(40), np.ones(40)))
    def test_adjacent_two_out_of_three_truth_table(self, _load):
        patterns = (
            ([True, True, True], True),
            ([True, True, False], True),
            ([False, True, True], True),
            ([True, False, True], False),
            ([True, False, False], False),
            ([False, False, False], False),
        )
        for decisions, expected in patterns:
            with self.subTest(decisions=decisions):
                scores = np.asarray([
                    FROZEN_THRESHOLD if positive else FROZEN_THRESHOLD - 0.01
                    for positive in decisions
                ])
                with patch("ml.predict_board_practice._score_windows",
                           return_value=scores):
                    result = predict_practice_wav(self.wav_path, Path("unused"))
                self.assertEqual(result["cry_event_confirmed"], expected)

    @patch("ml.predict_board_practice._load_frozen_artifacts",
           return_value=(object(), np.zeros(40), np.ones(40)))
    @patch("ml.predict_board_practice._score_windows",
           return_value=np.asarray([0.9, 0.9]))
    def test_silent_middle_window_cannot_be_skipped_to_make_a_pair(
            self, score, _load):
        samples = np.zeros(32_000, dtype=np.float64)
        half_second = np.arange(8_000) / 16_000
        tone = 0.2 * np.sin(2 * np.pi * 440 * half_second)
        samples[:8_000] = tone
        samples[24_000:] = tone
        sf.write(self.wav_path, samples, 16_000, format="WAV", subtype="PCM_16")

        result = predict_practice_wav(self.wav_path, Path("unused"))

        self.assertEqual([row["status"] for row in result["windows"]],
                         ["scored", "silent", "scored"])
        self.assertEqual(result["clip_prediction"], "NON_CRY")
        self.assertFalse(result["cry_event_confirmed"])
        score.assert_called_once()


if __name__ == "__main__":
    unittest.main()
