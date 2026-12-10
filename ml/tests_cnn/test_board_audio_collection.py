import csv
from pathlib import Path
import tempfile
import unittest

import numpy as np
import soundfile as sf

from ml.board_audio_collection import (
    TRACKER_FIELDS,
    CollectionTrackerError,
    initialize_tracker,
    validate_tracker,
)


def _write_wav(path: Path, frequency: float, sample_rate: int = 16_000,
               sample_count: int = 32_000, subtype: str = "PCM_16") -> None:
    time_axis = np.arange(sample_count, dtype=np.float64) / sample_rate
    audio = 0.2 * np.sin(2 * np.pi * frequency * time_axis)
    path.parent.mkdir(parents=True, exist_ok=True)
    sf.write(path, audio, sample_rate, format="WAV", subtype=subtype)


class BoardAudioCollectionTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.root = Path(self.temporary.name) / "board_eval"
        self.recordings_dir = self.root / "recordings"
        self.recordings_dir.mkdir(parents=True)
        self.tracker_path = self.root / "collection_tracker.csv"
        initialize_tracker(self.tracker_path)

    def tearDown(self):
        self.temporary.cleanup()

    def _read_rows(self):
        with self.tracker_path.open("r", encoding="utf-8", newline="") as source:
            return list(csv.DictReader(source))

    def _write_rows(self, rows):
        with self.tracker_path.open("w", encoding="utf-8", newline="") as destination:
            writer = csv.DictWriter(destination, fieldnames=TRACKER_FIELDS)
            writer.writeheader()
            writer.writerows(rows)

    def _complete_tracker(self):
        rows = self._read_rows()
        for index, row in enumerate(rows):
            path = self.recordings_dir / f"{row['recording_id']}.wav"
            _write_wav(path, 220 + index * 11)
            row.update({
                "filename": f"recordings/{path.name}",
                "original_source_id": f"source-{index:03d}",
                "source_url": f"https://example.test/audio/{index}",
                "creator": f"Creator {index}",
                "license": "CC0-1.0",
                "audio_quality_status": "approved",
                "uniqueness_status": "unique",
            })
        self._write_rows(rows)
        return rows

    def test_initializes_exactly_twenty_slots_per_class_without_overwrite(self):
        rows = self._read_rows()
        self.assertEqual(len(rows), 40)
        self.assertEqual(
            [sum(row["label"] == label for row in rows) for label in ("cry", "non_cry")],
            [20, 20],
        )
        self.assertEqual(rows[0]["audio_quality_status"], "pending")
        self.assertEqual(rows[0]["uniqueness_status"], "pending")
        with self.assertRaisesRegex(CollectionTrackerError, "refusing to overwrite"):
            initialize_tracker(self.tracker_path)

    def test_accepts_complete_synthetic_collection(self):
        self._complete_tracker()
        report = validate_tracker(self.tracker_path)
        self.assertTrue(report.valid, report.errors)
        self.assertEqual(report.row_count, 40)
        self.assertEqual(report.eligible_counts, {"cry": 20, "non_cry": 20})

    def test_rejects_missing_file_duplicate_source_invalid_label_and_bad_wav(self):
        rows = self._complete_tracker()
        rows[0]["filename"] = "recordings/missing.wav"
        rows[1]["original_source_id"] = rows[2]["original_source_id"]
        rows[3]["label"] = "maybe"
        bad_wav = self.recordings_dir / "cry_005.wav"
        _write_wav(bad_wav, 600, sample_count=31_999)
        rows[4]["filename"] = "recordings/cry_005.wav"
        self._write_rows(rows)

        report = validate_tracker(self.tracker_path)
        joined = "\n".join(report.errors)
        self.assertIn("recording file is missing", joined)
        self.assertIn("duplicate source ID", joined)
        self.assertIn("invalid label", joined)
        self.assertIn("exactly 32000 samples", joined)
        self.assertFalse(report.valid)

    def test_rejects_missing_provenance_and_unreviewed_or_duplicate_samples(self):
        rows = self._complete_tracker()
        rows[0]["source_url"] = ""
        rows[1]["creator"] = ""
        rows[2]["license"] = ""
        rows[3]["original_source_id"] = ""
        rows[8]["source_url"] = "not-a-url"
        rows[4]["uniqueness_status"] = "duplicate"
        rows[5]["audio_quality_status"] = "pending"
        rows[6]["filename"] = rows[7]["filename"]
        self._write_rows(rows)

        report = validate_tracker(self.tracker_path)
        joined = "\n".join(report.errors)
        self.assertIn("missing provenance field source URL", joined)
        self.assertIn("missing provenance field creator", joined)
        self.assertIn("missing provenance field license", joined)
        self.assertIn("missing provenance field original source ID", joined)
        self.assertIn("source URL must be http(s)", joined)
        self.assertIn("approved recording must have uniqueness status 'unique'", joined)
        self.assertIn("duplicate filename", joined)
        self.assertIn("duplicate decoded audio", joined)
        self.assertFalse(report.valid)

    def test_rejects_practice_recordings_even_when_copied_under_recordings(self):
        rows = self._complete_tracker()
        practice_path = self.recordings_dir / "practice_cry_001.wav"
        _write_wav(practice_path, 1200)
        rows[0]["filename"] = "recordings/practice_cry_001.wav"
        self._write_rows(rows)

        report = validate_tracker(self.tracker_path)
        self.assertTrue(
            any("practice recordings cannot be independent samples" in error
                for error in report.errors)
        )


if __name__ == "__main__":
    unittest.main()
