import hashlib
import json
from pathlib import Path
import shutil
import tempfile
import unittest
from unittest.mock import patch

import numpy as np
import soundfile as sf
import torch

from ml.cnn_model import CryCNN
from ml.evaluate_board_cnn import (
    EvaluationError,
    _score_windows,
    evaluate_manifest,
    load_locked_manifest,
    write_report,
)
from ml.pipeline import CONFIG, log_mel


def sha256_file(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


class BoardEvaluationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temporary = tempfile.TemporaryDirectory()
        cls.root = Path(cls.temporary.name)
        cls.recordings = cls.root / "recordings"
        cls.recordings.mkdir()
        cls.manifest_path = cls.root / "locked_manifest.json"
        cls.artifact_dir = cls.root / "artifacts"
        cls.artifact_dir.mkdir()
        cls.samples = []
        time_axis = np.arange(32_000, dtype=np.float64) / 16_000
        for label, base_frequency in (("cry", 300), ("non_cry", 700)):
            for index in range(20):
                sample_id = f"{label}_{index:02d}"
                frequency = base_frequency + index * 7
                audio = 0.2 * np.sin(2 * np.pi * frequency * time_axis + index * 0.01)
                path = cls.recordings / f"{sample_id}.wav"
                sf.write(path, audio, 16_000, format="WAV", subtype="PCM_16")
                cls.samples.append({
                    "id": sample_id,
                    "label": label,
                    "file": f"recordings/{path.name}",
                    "sha256": sha256_file(path),
                })
        cls._write_manifest(cls.samples)
        cls.artifact_hashes = cls._make_artifacts()

    @classmethod
    def tearDownClass(cls):
        cls.temporary.cleanup()

    def setUp(self):
        self._write_manifest([dict(sample) for sample in self.samples])

    @classmethod
    def _write_json(cls, path, value):
        path.write_text(json.dumps(value, indent=2, sort_keys=True) + "\n", encoding="utf-8")

    @classmethod
    def _write_manifest(cls, samples, locked=True):
        cls._write_json(cls.manifest_path, {
            "version": 1,
            "locked": locked,
            "samples": samples,
        })

    @classmethod
    def _make_artifacts(cls):
        torch.manual_seed(42)
        torch.save(CryCNN().state_dict(), cls.artifact_dir / "selected.pt")
        np.savez(
            cls.artifact_dir / "normalization.npz",
            mean=np.zeros(40, dtype=np.float32),
            std=np.ones(40, dtype=np.float32),
        )
        cls._write_json(cls.artifact_dir / "selection.json", {
            "seed": 2026,
            "best_epoch": 31,
            "threshold": 0.2567673921585083,
        })
        cls._write_json(cls.artifact_dir / "configuration.json", {
            "preprocessing": CONFIG,
            "parameter_count": 11705,
            "training": {"seeds": [42, 137, 2026], "event_windows": 3},
        })
        names = ("selected.pt", "normalization.npz", "selection.json", "configuration.json")
        hashes = {name: sha256_file(cls.artifact_dir / name) for name in names}
        cls._write_json(cls.artifact_dir / "sha256.json", hashes)
        return hashes

    def _with_fixture_artifact_hashes(self):
        return patch("ml.evaluate_board_cnn.FROZEN_ARTIFACT_HASHES",
                     self.artifact_hashes)

    def _write_modified_manifest(self, samples, locked=True):
        self._write_manifest(samples, locked=locked)
        return self.manifest_path

    def test_locked_manifest_evaluates_frozen_protocol_and_writes_report(self):
        scores = []
        for index in range(40):
            positive = index < 15 or 20 <= index < 24
            scores.extend([0.9 if positive else 0.1] * 3)
        with self._with_fixture_artifact_hashes(), \
                patch("ml.evaluate_board_cnn._score_windows",
                      return_value=np.asarray(scores)):
            report = evaluate_manifest(self.manifest_path, self.artifact_dir)

        self.assertEqual((report["seed"], report["best_epoch"]), (2026, 31))
        self.assertEqual(report["threshold"], 0.2567673921585083)
        self.assertEqual(report["class_counts"], {"cry": 20, "non_cry": 20})
        self.assertEqual(len(report["window_predictions"]), 120)
        self.assertEqual(report["window_metrics"]["confusion_matrix"], [[48, 12], [15, 45]])
        self.assertAlmostEqual(report["window_metrics"]["precision"], 45 / 57)
        self.assertEqual(report["window_metrics"]["recall"], 0.75)
        self.assertEqual(report["event_metrics"]["confusion_matrix"], [[16, 4], [5, 15]])
        self.assertAlmostEqual(report["event_metrics"]["precision"], 15 / 19)
        self.assertEqual(report["event_metrics"]["recall"], 0.75)
        self.assertTrue(all(entry["event"] for entry in report["event_decisions"][:15]))
        self.assertFalse(any(entry["event"] for entry in report["event_decisions"][15:20]))

        output_path = self.root / "results" / "report.json"
        write_report(report, output_path)
        self.assertEqual(json.loads(output_path.read_text(encoding="utf-8")), report)
        with self.assertRaisesRegex(EvaluationError, "overwrite"):
            write_report(report, output_path)

    def test_locked_evaluator_keeps_historical_three_consecutive_rule(self):
        scores = []
        for index in range(40):
            positive = index < 15 or 20 <= index < 24
            current = [0.9 if positive else 0.1] * 3
            if index == 0:
                current = [0.9, 0.9, 0.1]
            scores.extend(current)
        with self._with_fixture_artifact_hashes(), \
                patch("ml.evaluate_board_cnn._score_windows",
                      return_value=np.asarray(scores)):
            report = evaluate_manifest(self.manifest_path, self.artifact_dir)
        first_sample = [
            row for row in report["window_predictions"]
            if row["sample_id"] == "cry_00"
        ]
        self.assertEqual([row["predicted_cry"] for row in first_sample],
                         [True, True, False])
        self.assertFalse(report["event_decisions"][0]["event"])

    def test_threshold_equality_is_positive(self):
        scores = [0.1] * 120
        scores[:3] = [0.2567673921585083] * 3
        with self._with_fixture_artifact_hashes(), \
                patch("ml.evaluate_board_cnn._score_windows",
                      return_value=np.asarray(scores)):
            report = evaluate_manifest(self.manifest_path, self.artifact_dir)
        self.assertTrue(report["event_decisions"][0]["event"])
        self.assertTrue(all(row["predicted_cry"] for row in
                            report["window_predictions"][:3]))

    def test_scorer_uses_eval_mode_and_returns_finite_probabilities(self):
        model = CryCNN()
        model.train()
        original = {key: value.clone() for key, value in model.state_dict().items()}
        time_axis = np.arange(16_000) / 16_000
        samples = 0.2 * np.sin(2 * np.pi * 440 * time_axis)
        mel = log_mel(samples - samples.mean())
        scores = _score_windows(model, [mel], np.zeros(40), np.ones(40))
        self.assertFalse(model.training)
        self.assertEqual(scores.shape, (1,))
        self.assertTrue(np.isfinite(scores).all())
        self.assertTrue(np.all((scores >= 0) & (scores <= 1)))
        for key, value in model.state_dict().items():
            torch.testing.assert_close(value, original[key])

    def test_rejects_unlocked_duplicate_id_and_invalid_label(self):
        with self.assertRaisesRegex(EvaluationError, "locked=true"):
            load_locked_manifest(self._write_modified_manifest(self.samples, locked=False))

        duplicate = [dict(sample) for sample in self.samples]
        duplicate[1]["id"] = duplicate[0]["id"]
        with self.assertRaisesRegex(EvaluationError, "duplicate sample id"):
            load_locked_manifest(self._write_modified_manifest(duplicate))

        invalid_label = [dict(sample) for sample in self.samples]
        invalid_label[0]["label"] = "maybe"
        with self.assertRaisesRegex(EvaluationError, "label"):
            load_locked_manifest(self._write_modified_manifest(invalid_label))

    def test_rejects_insufficient_class_count(self):
        fewer_cry = [dict(sample) for sample in self.samples if sample["label"] != "cry"]
        fewer_cry.extend(dict(sample) for sample in self.samples
                         if sample["label"] == "cry" and sample["id"] != "cry_19")
        with self.assertRaisesRegex(EvaluationError, "at least 20 cry"):
            load_locked_manifest(self._write_modified_manifest(fewer_cry))

    def test_rejects_manifest_hash_mismatch_and_duplicate_pcm(self):
        bad_hash = [dict(sample) for sample in self.samples]
        bad_hash[0]["sha256"] = "0" * 64
        with self.assertRaisesRegex(EvaluationError, "SHA-256 does not match"):
            load_locked_manifest(self._write_modified_manifest(bad_hash))

        duplicate_pcm = self.recordings / "duplicate.wav"
        shutil.copyfile(self.recordings / "cry_00.wav", duplicate_pcm)
        changed = [dict(sample) for sample in self.samples]
        changed[1]["file"] = "recordings/duplicate.wav"
        changed[1]["sha256"] = sha256_file(duplicate_pcm)
        self._write_modified_manifest(changed)
        with self._with_fixture_artifact_hashes(), patch(
                "ml.evaluate_board_cnn._load_frozen_artifacts") as load_artifacts:
            with self.assertRaisesRegex(EvaluationError, "duplicate decoded PCM"):
                evaluate_manifest(self.manifest_path, self.artifact_dir)
            load_artifacts.assert_not_called()

    def test_rejects_wrong_wav_format_or_duration_before_model_load(self):
        invalid_wav = self.recordings / "short.wav"
        sf.write(invalid_wav, np.zeros(16_000), 16_000,
                 format="WAV", subtype="PCM_16")
        changed = [dict(sample) for sample in self.samples]
        changed[0]["file"] = "recordings/short.wav"
        changed[0]["sha256"] = sha256_file(invalid_wav)
        self._write_modified_manifest(changed)
        with patch("ml.evaluate_board_cnn._load_frozen_artifacts") as load_artifacts:
            with self.assertRaisesRegex(EvaluationError, "exactly 32000 samples"):
                evaluate_manifest(self.manifest_path, self.artifact_dir)
            load_artifacts.assert_not_called()

        stereo_wav = self.recordings / "stereo.wav"
        stereo = np.zeros((32_000, 2), dtype=np.float64)
        sf.write(stereo_wav, stereo, 16_000, format="WAV", subtype="PCM_16")
        changed[0]["file"] = "recordings/stereo.wav"
        changed[0]["sha256"] = sha256_file(stereo_wav)
        self._write_modified_manifest(changed)
        with self.assertRaisesRegex(EvaluationError, "mono 16 kHz PCM16"):
            evaluate_manifest(self.manifest_path, self.artifact_dir)

        pcm24_wav = self.recordings / "pcm24.wav"
        sf.write(pcm24_wav, np.zeros(32_000), 16_000,
                 format="WAV", subtype="PCM_24")
        changed[0]["file"] = "recordings/pcm24.wav"
        changed[0]["sha256"] = sha256_file(pcm24_wav)
        self._write_modified_manifest(changed)
        with self.assertRaisesRegex(EvaluationError, "mono 16 kHz PCM16"):
            evaluate_manifest(self.manifest_path, self.artifact_dir)

    def test_rejects_tampered_frozen_artifact_hash(self):
        hashes_path = self.artifact_dir / "sha256.json"
        original = hashes_path.read_text(encoding="utf-8")
        hashes = json.loads(original)
        hashes["selected.pt"] = "0" * 64
        self._write_json(hashes_path, hashes)
        with self._with_fixture_artifact_hashes():
            with self.assertRaisesRegex(EvaluationError, "does not pin selected.pt"):
                evaluate_manifest(self.manifest_path, self.artifact_dir)
        hashes_path.write_text(original, encoding="utf-8")


if __name__ == "__main__":
    unittest.main()
