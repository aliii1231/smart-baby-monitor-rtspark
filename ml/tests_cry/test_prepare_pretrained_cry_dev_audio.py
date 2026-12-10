import csv
from pathlib import Path
import tempfile
import unittest

from ml.prepare_pretrained_cry_dev_audio import (
    DevAudioPreparationError,
    partition_source_ids,
    select_metadata_rows,
)


class PretrainedDevAudioPreparationTests(unittest.TestCase):
    def test_metadata_selection_retains_only_requested_permitted_folds(self):
        with tempfile.TemporaryDirectory() as directory:
            metadata = Path(directory) / "esc50.csv"
            with metadata.open("w", newline="", encoding="utf-8") as handle:
                writer = csv.DictWriter(
                    handle,
                    fieldnames=("filename", "fold", "target", "category"),
                )
                writer.writeheader()
                writer.writerows([
                    {"filename": "1-100001-A-0.wav", "fold": 1,
                     "target": 20, "category": "crying_baby"},
                    {"filename": "2-100002-A-1.wav", "fold": 2,
                     "target": 1, "category": "dog"},
                    {"filename": "4-100004-A-3.wav", "fold": 4,
                     "target": 2, "category": "rooster"},
                    {"filename": "5-100005-A-4.wav", "fold": 5,
                     "target": 3, "category": "pig"},
                ])
            rows = select_metadata_rows(metadata, (1, 2))
        self.assertEqual([row["fold"] for row in rows], [1, 2])
        self.assertEqual([row["label"] for row in rows], ["cry", "non_cry"])

    def test_requested_sealed_fold_is_rejected_before_audio_access(self):
        with tempfile.TemporaryDirectory() as directory:
            metadata = Path(directory) / "esc50.csv"
            metadata.write_text(
                "filename,fold,target,category\n5-100005-A-4.wav,5,3,pig\n",
                encoding="utf-8",
            )
            with self.assertRaises(DevAudioPreparationError):
                select_metadata_rows(metadata, (5,))

    def test_source_split_excludes_fold3_rows_shared_with_threshold_folds(self):
        rows = [
            {"filename": "2-123456-A-0.wav", "source_id": "123456", "fold": 2},
            {"filename": "3-123456-A-1.wav", "source_id": "123456", "fold": 3},
            {"filename": "3-654321-A-2.wav", "source_id": "654321", "fold": 3},
        ]
        included, excluded = partition_source_ids(rows[1:], {"123456"})
        self.assertEqual([row["source_id"] for row in included], ["654321"])
        self.assertEqual([row["filename"] for row in excluded], ["3-123456-A-1.wav"])


if __name__ == "__main__":
    unittest.main()
