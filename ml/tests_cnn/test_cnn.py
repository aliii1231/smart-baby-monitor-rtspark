"""Expected values are literal arithmetic/sets, not model-produced references.

Conv counts: (9*in+1)*out. Metrics fixture TN=2,FP=1,FN=1,TP=2.
Event fixtures cover active adjacent-pair and historical three-window rules.
No dataset audio is required or opened by these tests.
"""
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

import numpy as np
import torch

from ml.cnn_data import (augment, normalized, read_clip, require_folds,
                         training_normalization)
from ml.cnn_model import CryCNN, seed_everything
from ml.evaluate_cnn import binary_metrics, evaluate, predict
from ml.event_confirmation import (
    confirmed_clips,
    confirmed_clips_three_consecutive,
)
from ml.pipeline import log_mel
from ml.step1 import choose_threshold

CONFIG = json.loads(Path("ml/configs/cnn_step2a.json").read_text())


def records(name, starts, target=20):
    return [dict(filename=name, start_sample=s, fold=4, target=target,
                 category="crying_baby" if target == 20 else "dog") for s in starts]


class CNNTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        seed_everything(42)

    def test_architecture_shapes_and_parameter_arithmetic(self):
        model = CryCNN()
        self.assertEqual(sum(p.numel() for p in model.parameters()), 11705)
        current = torch.zeros(2, 1, 40, 97)
        shapes = []
        for layer in model.features:
            current = layer(current)
            if isinstance(layer, torch.nn.Conv2d):
                shapes.append(tuple(current.shape))
        self.assertEqual(shapes, [(2,8,20,49), (2,16,10,25), (2,24,5,13), (2,32,3,7)])
        self.assertEqual(tuple(model(torch.zeros(2,1,40,97)).shape), (2,))

    def test_forward_backward_finite(self):
        model = CryCNN()
        logits = model(torch.randn(2,1,40,97))
        loss = torch.nn.functional.binary_cross_entropy_with_logits(logits, torch.tensor([0., 1.]))
        loss.backward()
        self.assertTrue(torch.isfinite(loss))
        self.assertTrue(all(p.grad is not None and torch.isfinite(p.grad).all() for p in model.parameters()))

    def test_bad_input_shape(self):
        with self.assertRaises(ValueError):
            CryCNN()(torch.zeros(2,1,40,98))

    def test_fold5_rejected_before_reader(self):
        with patch("ml.cnn_data.sf.read") as reader:
            with self.assertRaisesRegex(ValueError, "sealed"):
                read_clip(Path("unused"), dict(fold=5, filename="5-example.wav"))
            reader.assert_not_called()

    def test_disguised_fold5_filename_rejected(self):
        with patch("ml.cnn_data.sf.read") as reader:
            with self.assertRaises(ValueError):
                read_clip(Path("unused"), dict(fold=1, filename="5-example.wav"))
            reader.assert_not_called()

    def test_training_rejects_validation_and_held_out(self):
        require_folds([1,2,3], training=True)
        for folds in ([4], [5], [], [1,5]):
            with self.assertRaises(ValueError):
                require_folds(folds, training=True)

    def test_cli_fold5_rejected_before_artifacts_or_audio(self):
        for module, option in (("ml.train_cnn", "--train-folds"),
                               ("ml.train_cnn", "--validation-fold"),
                               ("ml.evaluate_cnn", "--fold")):
            result = subprocess.run([sys.executable, "-m", module, option, "5"],
                                    capture_output=True, text=True)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("fold 5 is sealed", result.stderr)

    def test_validation_only_evaluation(self):
        with self.assertRaisesRegex(ValueError, "sealed"):
            evaluate([dict(fold=5)], [0.5], [])

    def test_training_only_normalization(self):
        # Training scalar frames 1,3,5,7 => mean 4, variance 5.
        mels = np.array([[[1.,3.]], [[5.,7.]], [[1000.,2000.]]])
        mean, std = training_normalization(mels, [dict(fold=1),dict(fold=3),dict(fold=4)])
        np.testing.assert_allclose(mean, [4])
        np.testing.assert_allclose(std, [np.sqrt(5)])
        self.assertGreater(normalized(mels[2], mean, std).min(), 400)

    def test_validation_augmentation_is_identity_and_rng_unchanged(self):
        samples = np.array([-0.2,0.2])
        rng = np.random.default_rng(42)
        before = str(rng.bit_generator.state)
        result, count = augment(samples, rng, CONFIG, training=False)
        np.testing.assert_array_equal(result, samples)
        self.assertEqual(count, 0)
        self.assertEqual(before, str(rng.bit_generator.state))

    def test_gain_and_clipping_analytic(self):
        config = dict(CONFIG, unchanged_probability=0, gain_db=[20,20], noise_probability=0)
        result, count = augment(np.array([-0.2,0.2]), np.random.default_rng(1), config)
        # Gain 10 => +/-2; clamp [-1,32767/32768], then subtract mean -1/65536.
        np.testing.assert_allclose(result, [-65535/65536,65535/65536])
        self.assertEqual(count, 2)

    def test_noise_rms_matches_independent_requested_scale(self):
        config = dict(CONFIG, unchanged_probability=0, gain_db=[0,0], noise_probability=1,
                      noise_rms_pcm16=[20,20])
        result, count = augment(np.zeros(16000), np.random.default_rng(7), config)
        self.assertAlmostEqual(float(np.sqrt(np.mean(result**2))), 20/32768, places=12)
        self.assertAlmostEqual(float(result.mean()), 0., places=14)
        self.assertEqual(count, 0)

    def test_augmentation_seed_repeatability(self):
        samples = np.tile([-0.1,0.1], 8000)
        a, ca = augment(samples, np.random.default_rng(137), CONFIG)
        b, cb = augment(samples, np.random.default_rng(137), CONFIG)
        np.testing.assert_array_equal(a,b)
        self.assertEqual(ca,cb)

    def test_threshold_tie_chooses_higher(self):
        # 0.9: TP1 FP0 FN1; 0.6: TP2 FP2 FN0. Both F1=2/3.
        self.assertEqual(choose_threshold(np.array([1,0,0,1]), np.array([.9,.8,.7,.6])), .9)

    def test_metrics_arithmetic(self):
        result = binary_metrics([0,0,0,1,1,1], [0,0,1,0,1,1])
        self.assertEqual(result["confusion_matrix"], [[2,1],[1,2]])
        for key in ("precision","recall","f1"):
            self.assertAlmostEqual(result[key], 2/3)
        self.assertAlmostEqual(result["false_positive_rate"], 1/3)

    def test_active_confirmation_emits_once_per_adjacent_positive_run(self):
        rec = records("a", [0,8000,16000,24000,32000]) + records("b", [0,8000])
        self.assertEqual(
            confirmed_clips(
                rec, [True] * 7, [dict(filename="a"), dict(filename="b")]
            ),
            {"a": 1, "b": 1},
        )

    def test_active_confirmation_truth_table_for_three_windows(self):
        patterns = (
            ([True, True, True], True),
            ([True, True, False], True),
            ([False, True, True], True),
            ([True, False, True], False),
            ([True, False, False], False),
            ([False, False, False], False),
        )
        clip = [dict(filename="a")]
        for values, expected in patterns:
            with self.subTest(values=values):
                rec = records("a", [0, 8000, 16000])
                self.assertEqual(confirmed_clips(rec, values, clip)["a"] > 0,
                                 expected)

    def test_missing_windows_and_recording_boundaries_do_not_form_pairs(self):
        rec = records("a", [0, 16000])
        self.assertEqual(confirmed_clips(rec, [True, True], [dict(filename="a")]),
                         {"a": 0})
        rec = records("a", [8000]) + records("b", [0])
        self.assertEqual(
            confirmed_clips(rec, [True, True], [dict(filename="a"), dict(filename="b")]),
            {"a": 0, "b": 0},
        )
        rec = records("a", [0, 8000, 24000, 32000])
        self.assertEqual(confirmed_clips(rec, [True] * 4, [dict(filename="a")]),
                         {"a": 2})

    def test_historical_confirmation_still_requires_three_consecutive_windows(self):
        rec = records("a", [0, 8000, 16000])
        clip = [dict(filename="a")]
        self.assertEqual(confirmed_clips_three_consecutive(
            rec, [True, True, False], clip), {"a": 0})
        self.assertEqual(confirmed_clips_three_consecutive(
            rec, [True, True, True], clip), {"a": 1})

    def test_fold4_evaluation_keeps_historical_confirmation_protocol(self):
        rec = records("a", [0, 8000, 16000])
        clips = [dict(filename="a", fold=4, target=20, category="crying_baby")]
        result = evaluate(rec, [0.9, 0.9, 0.1], clips, threshold=0.5)
        self.assertEqual(result["clip"]["confusion_matrix"], [[0, 0], [1, 0]])

    def test_negative_resets_and_new_run_can_confirm(self):
        rec = records("a", [i*8000 for i in range(7)])
        self.assertEqual(confirmed_clips(rec, [1,1,1,0,1,1,1], [dict(filename="a")]), {"a":2})

    def test_zero_retained_clip_still_counts_as_false_negative(self):
        rec = records("a", [0,8000,16000]) + records("b", [0], target=0)
        clips = [rec[0],rec[-1],dict(filename="missing",fold=4,target=20,category="crying_baby")]
        result = evaluate(rec, [0.9,0.9,0.9,0.1], clips, .5)
        self.assertEqual(result["clip"]["confusion_matrix"], [[1,0],[1,1]])
        self.assertEqual(result["clip"]["clips_without_retained_windows"], 1)

    def test_saved_model_reproduces_scores(self):
        model = CryCNN()
        inputs = np.zeros((2,1,40,97), dtype=np.float32)
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "test.pt"
            torch.save(model.state_dict(), path)
            restored = CryCNN()
            restored.load_state_dict(torch.load(path, weights_only=True))
            np.testing.assert_array_equal(predict(model, inputs), predict(restored, inputs))

    def test_preprocessing_zero_fixture(self):
        # 10 log10(1e-10) = -100; 40 bands and floor((16000-512)/160)+1 = 97.
        features = log_mel(np.zeros(16000))
        self.assertEqual(features.shape, (40,97))
        np.testing.assert_array_equal(features, np.full((40,97), -100))


if __name__ == "__main__":
    unittest.main()
