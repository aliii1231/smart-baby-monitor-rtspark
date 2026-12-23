import csv
import hashlib
import json
from pathlib import Path
import shutil
import tempfile
import unittest
import wave

import numpy as np
import soundfile as sf

from ml.batch_audio_collection import initialize_manifest
from ml.board_audio_collection import TRACKER_FIELDS, initialize_tracker
from ml.board_dataset_import import (
    import_dataset,
    validate_readiness,
)


def _write_source(path: Path, frequency: float, rate: int = 22_050) -> bytes:
    count = rate * 2
    time_values = np.arange(count, dtype=np.float64) / rate
    samples = (0.25 * np.sin(2 * np.pi * frequency * time_values)).astype(np.float32)
    stereo = np.column_stack((samples, samples))
    path.parent.mkdir(parents=True, exist_ok=True)
    sf.write(str(path), stereo, rate, format="WAV", subtype="PCM_16")
    return path.read_bytes()


class BoardDatasetImportTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.root = Path(self.temporary.name)
        self.board_eval = self.root / "data" / "ml" / "board_eval"
        self.manifest = self.board_eval / "batch_sources.json"
        self.tracker = self.board_eval / "collection_tracker.csv"
        self.report = self.board_eval / "dataset_import_report.json"
        self.readiness_report = self.board_eval / "dataset_readiness_report.json"
        initialize_tracker(self.tracker)
        initialize_manifest(self.manifest)
        self.dataset = self.root / "licensed_dataset"
        self.dataset.mkdir()
        self.metadata = self.dataset / "metadata.csv"

    def tearDown(self):
        self.temporary.cleanup()

    def _write_metadata(self, rows):
        fieldnames = (
            "filename",
            "original_source_id",
            "label",
            "creator",
            "source_url",
            "license",
            "source_title",
        )
        with self.metadata.open("w", encoding="utf-8", newline="") as output:
            writer = csv.DictWriter(output, fieldnames=fieldnames)
            writer.writeheader()
            writer.writerows(rows)

    @staticmethod
    def _row(filename, source_id, label):
        return {
            "filename": filename,
            "original_source_id": source_id,
            "label": label,
            "creator": "Fixture Creator",
            "source_url": f"https://audio.example.test/{source_id}",
            "license": "CC0",
            "source_title": "",
        }

    def test_import_converts_sources_and_leaves_all_review_and_capture_status_pending(self):
        cry_original = _write_source(self.dataset / "cry.wav", 311.0)
        noncry_original = _write_source(self.dataset / "noncry.wav", 733.0)
        self._write_metadata([
            self._row("cry.wav", "licensed-source-cry-a", "cry"),
            self._row("noncry.wav", "licensed-source-noncry-a", "non_cry"),
        ])
        tracker_before = self.tracker.read_bytes()

        report = import_dataset(
            self.dataset, self.metadata, self.manifest, self.tracker, self.report
        )

        self.assertEqual(report["accepted_files"], 2)
        self.assertEqual(report["rejected_files"], 0)
        self.assertEqual(self.tracker.read_bytes(), tracker_before)
        self.assertEqual((self.dataset / "cry.wav").read_bytes(), cry_original)
        self.assertEqual((self.dataset / "noncry.wav").read_bytes(), noncry_original)

        document = json.loads(self.manifest.read_text(encoding="utf-8"))
        imported = [row for row in document["sources"] if row["original_source_id"]]
        self.assertEqual(
            {row["original_source_id"] for row in imported},
            {"licensed-source-cry-a", "licensed-source-noncry-a"},
        )
        self.assertEqual({row["source_title"] for row in imported}, {""})
        self.assertTrue(all(
            row["source_file"].startswith("sources/imported/")
            and row["license_review_status"] == "pending"
            and row["independence_review_status"] == "pending"
            and row["label_review_status"] == "pending"
            for row in imported
        ))
        with self.tracker.open("r", encoding="utf-8", newline="") as source:
            self.assertFalse(any(
                row["filename"] for row in csv.DictReader(source)
            ))
        self.assertEqual(len(report["source_audio_checks"]), 2)
        for row in imported:
            with wave.open(str(self.board_eval / row["source_file"]), "rb") as audio:
                self.assertEqual(
                    (audio.getnchannels(), audio.getsampwidth(), audio.getframerate()),
                    (1, 2, 16_000),
                )
                self.assertEqual(audio.getnframes(), 32_000)

        readiness = validate_readiness(
            self.manifest, self.tracker, self.readiness_report
        )
        self.assertFalse(readiness["ready_for_capture"])
        self.assertEqual(readiness["pending_human_reviews"], 2)
        self.assertEqual(readiness["available_sources"], {"cry": 1, "non_cry": 1})
        self.assertFalse(readiness["fold5_accessed"])
        self.assertFalse(readiness["cnn_inference_run"])

    def test_missing_provenance_is_rejected_without_fabrication(self):
        _write_source(self.dataset / "unknown.wav", 421.0)
        row = self._row("unknown.wav", "source-without-license", "cry")
        row["license"] = ""
        self._write_metadata([row])

        report = import_dataset(
            self.dataset, self.metadata, self.manifest, self.tracker, self.report
        )

        self.assertEqual(report["accepted_files"], 0)
        self.assertEqual(report["rejected_files"], 1)
        self.assertEqual(
            report["missing_licensing_or_provenance"][0]["missing_fields"],
            ["license"],
        )
        document = json.loads(self.manifest.read_text(encoding="utf-8"))
        self.assertTrue(all(not row["original_source_id"] for row in document["sources"]))
        self.assertFalse((self.board_eval / "sources" / "imported").exists())

    def test_missing_audio_file_is_reported_without_manifest_changes(self):
        self._write_metadata([
            self._row("not-present.wav", "missing-audio-source", "cry")
        ])

        report = import_dataset(
            self.dataset, self.metadata, self.manifest, self.tracker, self.report
        )

        self.assertEqual(report["accepted_files"], 0)
        self.assertEqual(report["rejected_files"], 1)
        self.assertIn(
            "audio file is missing or unavailable",
            " ".join(report["rejected_items"][0]["reason"]),
        )

    def test_known_practice_audio_overlap_is_rejected(self):
        source = self.dataset / "candidate.wav"
        _write_source(source, 557.0)
        practice = self.root / "data" / "audio" / "practice_cry_900.wav"
        practice.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, practice)
        self._write_metadata([
            self._row("candidate.wav", "unseen-label-source", "cry")
        ])

        report = import_dataset(
            self.dataset, self.metadata, self.manifest, self.tracker, self.report
        )

        self.assertEqual(report["accepted_files"], 0)
        self.assertTrue(any(
            "exact_audio_overlap_with_local_audio_reference" in item["reasons"]
            for item in report["possible_training_practice_overlaps"]
        ))

    def test_silent_first_excerpt_is_rejected(self):
        silent_path = self.dataset / "silent.wav"
        silent_path.parent.mkdir(parents=True, exist_ok=True)
        sf.write(
            str(silent_path),
            np.zeros((44_100, 1), dtype=np.float32),
            22_050,
            format="WAV",
            subtype="PCM_16",
        )
        self._write_metadata([
            self._row("silent.wav", "silent-source", "cry")
        ])

        report = import_dataset(
            self.dataset, self.metadata, self.manifest, self.tracker, self.report
        )

        self.assertEqual(report["accepted_files"], 0)
        self.assertIn(
            "silent_first_two_seconds",
            report["rejected_items"][0]["reason"],
        )

    def test_duplicate_source_ids_are_rejected(self):
        source = self.dataset / "first.wav"
        _write_source(source, 513.0)
        shutil.copyfile(source, self.dataset / "second.wav")
        self._write_metadata([
            self._row("first.wav", "reused-source-id", "cry"),
            self._row("second.wav", "reused-source-id", "cry"),
        ])

        report = import_dataset(
            self.dataset, self.metadata, self.manifest, self.tracker, self.report
        )

        self.assertEqual(report["accepted_files"], 0)
        self.assertEqual(report["rejected_files"], 2)
        reasons = {
            reason
            for item in report["rejected_items"]
            for reason in (item["reason"] if isinstance(item["reason"], list) else [item["reason"]])
        }
        self.assertIn("duplicate_original_source_id_in_metadata", reasons)

    def test_exact_duplicate_audio_with_distinct_ids_is_rejected(self):
        source = self.dataset / "first.wav"
        _write_source(source, 619.0)
        shutil.copyfile(source, self.dataset / "second.wav")
        self._write_metadata([
            self._row("first.wav", "distinct-source-a", "cry"),
            self._row("second.wav", "distinct-source-b", "cry"),
        ])

        report = import_dataset(
            self.dataset, self.metadata, self.manifest, self.tracker, self.report
        )

        self.assertEqual(report["accepted_files"], 0)
        self.assertEqual(report["rejected_files"], 2)
        self.assertTrue(any(
            "exact_duplicate_audio_in_dataset" in item["reason"]
            for item in report["rejected_items"]
        ))

    def test_esc50_reference_is_blocked_using_metadata_only(self):
        _write_source(self.dataset / "1-000001-A-1.wav", 887.0)
        row = self._row(
            "1-000001-A-1.wav",
            "esc50-source-record",
            "non_cry",
        )
        row["source_url"] = "https://dataset.example.test/esc-50/record"
        self._write_metadata([row])

        report = import_dataset(
            self.dataset, self.metadata, self.manifest, self.tracker, self.report
        )

        self.assertEqual(report["accepted_files"], 0)
        self.assertTrue(any(
            "ESC-50 source excluded" in " ".join(item["reasons"])
            for item in report["possible_training_practice_overlaps"]
        ))

    def test_source_id_already_in_tracker_is_not_imported(self):
        with self.tracker.open("r", encoding="utf-8", newline="") as source:
            tracker_rows = list(csv.DictReader(source))
        tracker_rows[0]["original_source_id"] = "previously-tracked-source"
        with self.tracker.open("w", encoding="utf-8", newline="") as output:
            writer = csv.DictWriter(output, fieldnames=TRACKER_FIELDS)
            writer.writeheader()
            writer.writerows(tracker_rows)
        _write_source(self.dataset / "candidate.wav", 991.0)
        self._write_metadata([
            self._row("candidate.wav", "previously-tracked-source", "cry")
        ])

        report = import_dataset(
            self.dataset, self.metadata, self.manifest, self.tracker, self.report
        )

        self.assertEqual(report["accepted_files"], 0)
        self.assertTrue(any(
            "source_id_already_used_in_tracker" in item["reason"]
            for item in report["rejected_items"]
        ))

    def test_existing_conversion_is_never_overwritten(self):
        _write_source(self.dataset / "candidate.wav", 1201.0)
        self._write_metadata([
            self._row("candidate.wav", "source-no-overwrite", "cry")
        ])
        from ml.board_dataset_import import _fingerprint_audio

        pcm_hash = _fingerprint_audio(self.dataset / "candidate.wav").pcm_sha256
        destination = self.board_eval / "sources" / "imported" / f"{pcm_hash}.wav"
        wrong_pcm = np.zeros(32_000, dtype="<i2")
        destination.parent.mkdir(parents=True, exist_ok=True)
        sf.write(str(destination), wrong_pcm, 16_000, format="WAV", subtype="PCM_16")
        before = hashlib.sha256(destination.read_bytes()).hexdigest()

        report = import_dataset(
            self.dataset, self.metadata, self.manifest, self.tracker, self.report
        )

        self.assertEqual(report["accepted_files"], 0)
        self.assertEqual(hashlib.sha256(destination.read_bytes()).hexdigest(), before)
        document = json.loads(self.manifest.read_text(encoding="utf-8"))
        self.assertTrue(all(not row["original_source_id"] for row in document["sources"]))


if __name__ == "__main__":
    unittest.main()
