import csv
import hashlib
import json
from pathlib import Path
import tempfile
import unittest
import wave

import numpy as np

from ml.board_audio_collection import initialize_tracker
from ml.review_audio_sources import (
    AudioReviewError,
    PLAYBACK_SAMPLE_RATE,
    _create_review_playback_copy,
    _license_check,
    review_sources,
)


DONATE_URL = "https://github.com/gveres/donateacry-corpus"
MINI_URL = "https://www.tensorflow.org/tutorials/audio/simple_audio"
DONATE_LICENSE = (
    "Open Database License 1.0 (database); "
    "Database Contents License 1.0 (individual contents), per corpus README"
)
MINI_LICENSE = (
    "Creative Commons Attribution 4.0 International (CC BY 4.0), "
    "as stated by Google/TensorFlow for Speech Commands; attribution required"
)


def _write_wav(path: Path, frequency: float) -> bytes:
    samples = np.rint(
        3_000 * np.sin(
            2 * np.pi * frequency * np.arange(32_000, dtype=np.float64) / 16_000
        )
    ).astype("<i2")
    pcm = samples.tobytes()
    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), "wb") as output:
        output.setnchannels(1)
        output.setsampwidth(2)
        output.setframerate(16_000)
        output.writeframes(pcm)
    return pcm


class ReviewAudioSourcesTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.project = Path(self.temporary.name)
        self.board_eval = self.project / "data" / "ml" / "board_eval"
        self.sources_dir = self.board_eval / "sources" / "imported"
        self.manifest = self.board_eval / "batch_sources.json"
        self.tracker = self.board_eval / "collection_tracker.csv"
        self.donate_csv = (
            self.board_eval / "sources" / "donateacry_staging" / "metadata.csv"
        )
        self.mini_csv = (
            self.board_eval / "sources" / "mini_speech_commands_staging" / "metadata.csv"
        )
        self.sources_dir.mkdir(parents=True)
        initialize_tracker(self.tracker)
        self.rows = self._make_sources()

    def tearDown(self):
        self.temporary.cleanup()

    def _make_sources(self):
        donate_metadata = []
        mini_metadata = []
        sources = []
        for index in range(40):
            label = "cry" if index < 20 else "non_cry"
            number = index + 1 if index < 20 else index - 19
            recording_id = f"{label}_{number:03d}"
            is_mini = label == "non_cry"
            if is_mini:
                source_id = f"mini_speech_commands:yes/speaker{number:02d}_nohash_0.wav"
                source_url = MINI_URL
                creator = "Speech Commands voice contributors"
                license_text = MINI_LICENSE
                title = f"Speech Commands utterance {number}"
            else:
                source_id = f"donateacry-original-{number:03d}"
                source_url = DONATE_URL
                creator = "Donate-a-Cry corpus contributor (not individually identified)"
                license_text = DONATE_LICENSE
                title = f"Donate-a-Cry source {number}"

            filename = f"{recording_id}.wav"
            relative = Path("sources") / "imported" / filename
            source_path = self.board_eval / relative
            _write_wav(source_path, 250 + index * 17)
            row = {
                "recording_id": recording_id,
                "label": label,
                "original_source_id": source_id,
                "source_url": source_url,
                "source_title": title,
                "creator": creator,
                "license": license_text,
                "source_file": relative.as_posix(),
                "source_sha256": hashlib.sha256(source_path.read_bytes()).hexdigest(),
                "excerpt_start_frame": 0,
                "license_review_status": "pending",
                "independence_review_status": "pending",
                "label_review_status": "pending",
                "reviewed_by": "",
                "reviewed_on": "",
                "review_note": "Imported locally; human review pending.",
            }
            sources.append(row)
            metadata_row = {
                "filename": filename,
                "original_source_id": source_id,
                "label": label,
                "creator": creator,
                "source_url": source_url,
                "license": license_text,
                "source_title": title,
            }
            (mini_metadata if is_mini else donate_metadata).append(metadata_row)

        self.manifest.write_text(
            json.dumps({"version": 1, "sources": sources}, indent=2) + "\n",
            encoding="utf-8",
        )
        self._write_metadata(self.donate_csv, donate_metadata)
        self._write_metadata(self.mini_csv, mini_metadata)
        return sources

    @staticmethod
    def _write_metadata(path: Path, rows: list[dict]):
        path.parent.mkdir(parents=True, exist_ok=True)
        fields = [
            "filename", "original_source_id", "label", "creator", "source_url",
            "license", "source_title",
        ]
        with path.open("w", encoding="utf-8", newline="") as output:
            writer = csv.DictWriter(output, fieldnames=fields)
            writer.writeheader()
            writer.writerows(rows)

    def _manifest(self):
        return json.loads(self.manifest.read_text(encoding="utf-8"))

    def _tracker_bytes(self):
        return self.tracker.read_bytes()

    def test_license_statement_matches_metadata_but_stays_pending(self):
        document = self._manifest()
        board_eval_dir = self.tracker.parent
        donate = _license_check(document["sources"][0], board_eval_dir)
        mini = _license_check(document["sources"][20], board_eval_dir)
        self.assertEqual(donate["status"], "metadata_matches_documented_statement")
        self.assertEqual(mini["status"], "metadata_matches_documented_statement")
        self.assertEqual(donate["license_review_status"], "pending")
        self.assertEqual(mini["license_review_status"], "pending")

        with self.donate_csv.open(encoding="utf-8", newline="") as source:
            metadata = list(csv.DictReader(source))
        metadata[0]["license"] = "unknown"
        self._write_metadata(self.donate_csv, metadata)
        changed = _license_check(document["sources"][0], board_eval_dir)
        self.assertEqual(changed["status"], "unverified")
        self.assertEqual(changed["license_review_status"], "pending")

    def test_review_plays_each_pending_source_and_only_updates_label_fields(self):
        tracker_before = self._tracker_bytes()
        source_hashes = {
            row["recording_id"]: hashlib.sha256(
                (self.board_eval / row["source_file"]).read_bytes()
            ).hexdigest()
            for row in self.rows
        }
        inputs = iter(["a", "r", "audible distortion"] + ["s"] * 38)
        played = []
        output = []
        result = review_sources(
            self.manifest,
            self.tracker,
            reviewer="Review Tester",
            input_func=lambda _prompt: next(inputs),
            output_func=output.append,
            playback_func=lambda path: played.append(Path(path).is_file()),
        )

        self.assertEqual(len(played), 40)
        self.assertTrue(all(played))
        self.assertEqual(result["counts"], {
            "approved": 1, "rejected": 1, "unusable": 0,
            "pending": 38, "not_reviewed": 0,
        })
        self.assertEqual(result["label_reviews_pending"], 38)
        self.assertFalse(result["license_independence_statuses_changed"])
        self.assertIn("Creator / attribution:", "\n".join(output))
        self.assertIn("License statement:", "\n".join(output))
        self.assertIn("Source URL:", "\n".join(output))
        self.assertIn("metadata_matches_documented_statement", "\n".join(output))
        self.assertIn("Existing review history:", "\n".join(output))
        self.assertIn("48000 Hz PCM16", "\n".join(output))

        updated_rows = self._manifest()["sources"]
        self.assertEqual(updated_rows[0]["label_review_status"], "approved")
        self.assertEqual(updated_rows[1]["label_review_status"], "rejected")
        for row in updated_rows:
            self.assertEqual(row["license_review_status"], "pending")
            self.assertEqual(row["independence_review_status"], "pending")
        self.assertEqual(updated_rows[0]["reviewed_by"], "Review Tester")
        self.assertIn("Label approved", updated_rows[0]["review_note"])
        for old, new in zip(self.rows[2:], updated_rows[2:]):
            self.assertEqual(old, new)
        self.assertEqual(self._tracker_bytes(), tracker_before)
        for row in updated_rows:
            self.assertEqual(
                hashlib.sha256((self.board_eval / row["source_file"]).read_bytes()).hexdigest(),
                source_hashes[row["recording_id"]],
            )

    def test_local_audio_overlap_is_reported_without_auto_approving_independence(self):
        overlap_path = self.project / "data" / "audio" / "practice_cry_001.wav"
        first_source = self.board_eval / self.rows[0]["source_file"]
        overlap_path.parent.mkdir(parents=True, exist_ok=True)
        overlap_path.write_bytes(first_source.read_bytes())
        inputs = iter(["s"] * 40)
        output = []
        result = review_sources(
            self.manifest,
            self.tracker,
            reviewer="Review Tester",
            input_func=lambda _prompt: next(inputs),
            output_func=output.append,
            playback_func=lambda _path: None,
        )
        self.assertTrue(result["readiness_overlaps"])
        self.assertIn("exact_audio_overlap_with_local_audio_reference", "\n".join(output))
        self.assertTrue(all(
            row["independence_review_status"] == "pending"
            for row in self._manifest()["sources"]
        ))

    def test_concurrent_manifest_edit_prevents_review_overwrite(self):
        tracker_before = self._tracker_bytes()

        def external_edit(_path):
            current = self._manifest()
            current["external_note"] = "retain this concurrent edit"
            self.manifest.write_text(json.dumps(current, indent=2), encoding="utf-8")

        with self.assertRaisesRegex(AudioReviewError, "changed during review"):
            review_sources(
                self.manifest,
                self.tracker,
                reviewer="Review Tester",
                input_func=lambda _prompt: "a",
                output_func=lambda _line: None,
                playback_func=external_edit,
            )
        document = self._manifest()
        self.assertEqual(document["external_note"], "retain this concurrent edit")
        self.assertEqual(document["sources"][0]["label_review_status"], "pending")
        self.assertEqual(self._tracker_bytes(), tracker_before)

    def test_playback_copy_is_resampled_limited_and_does_not_modify_source(self):
        source = self.rows[0]
        source_path = self.board_eval / source["source_file"]
        before = hashlib.sha256(source_path.read_bytes()).hexdigest()
        validation = __import__(
            "ml.batch_audio_collection", fromlist=["validate_manifest"]
        ).validate_manifest(self.manifest, self.tracker)
        manifest_source = validation.sources[0]
        playback_path, metrics = _create_review_playback_copy(manifest_source)
        try:
            with wave.open(str(playback_path), "rb") as audio:
                self.assertEqual(audio.getframerate(), PLAYBACK_SAMPLE_RATE)
                self.assertEqual(audio.getnchannels(), 1)
                self.assertEqual(audio.getnframes(), 96_000)
                playback_pcm = audio.readframes(audio.getnframes())
            playback_samples = np.frombuffer(playback_pcm, dtype="<i2").astype(np.int32)
            peak = int(np.max(np.abs(playback_samples)))
            self.assertLess(peak, 32_760)
            self.assertEqual(metrics["source_near_clip_samples"], 0)
            self.assertLessEqual(metrics["playback_peak_dbfs"], -8.99)
        finally:
            playback_path.unlink(missing_ok=True)
        self.assertEqual(hashlib.sha256(source_path.read_bytes()).hexdigest(), before)

    def test_rejected_only_cry_review_reassesses_without_losing_history(self):
        document = self._manifest()
        for index, row in enumerate(document["sources"]):
            if row["label"] == "cry" and index < 13:
                row["label_review_status"] = "approved"
                row["reviewed_by"] = "First review"
                row["reviewed_on"] = "2026-12-09"
                row["review_note"] = "Prior cry label approved."
            else:
                row["label_review_status"] = "rejected"
                row["reviewed_by"] = "First review"
                row["reviewed_on"] = "2026-12-09"
                row["review_note"] = "Prior rejection after crackling/distortion."
        self.manifest.write_text(json.dumps(document, indent=2), encoding="utf-8")
        tracker_before = self._tracker_bytes()
        answers = iter(["a"] + ["s"] * 6)
        played = []
        result = review_sources(
            self.manifest,
            self.tracker,
            reviewer="Second review",
            label_filter="cry",
            rejected_only=True,
            input_func=lambda _prompt: next(answers),
            output_func=lambda _line: None,
            playback_func=lambda _path: played.append(1),
        )
        self.assertEqual(len(played), 7)
        self.assertEqual(result["approved_labels_by_class"]["cry"], 14)
        self.assertEqual(result["approved_labels_by_class"]["non_cry"], 0)
        self.assertEqual(result["cry_approval_gap"], 6)
        updated = self._manifest()["sources"]
        reassessed = next(row for row in updated if row["recording_id"] == "cry_014")
        self.assertEqual(reassessed["label_review_status"], "approved")
        self.assertIn("Prior rejection after crackling/distortion.", reassessed["review_note"])
        self.assertIn("Label approved by Second review", reassessed["review_note"])
        self.assertTrue(all(
            row["license_review_status"] == "pending"
            and row["independence_review_status"] == "pending"
            for row in updated
        ))
        self.assertEqual(self._tracker_bytes(), tracker_before)

    def test_marking_source_unusable_requires_human_reason_and_is_not_auto_approved(self):
        document = self._manifest()
        document["sources"][0]["label_review_status"] = "rejected"
        document["sources"][0]["review_note"] = "Prior rejection: crackling."
        self.manifest.write_text(json.dumps(document, indent=2), encoding="utf-8")
        answers = iter(["u", "distortion persists after replay"])
        result = review_sources(
            self.manifest,
            self.tracker,
            reviewer="Review Tester",
            label_filter="cry",
            rejected_only=True,
            input_func=lambda _prompt: next(answers),
            output_func=lambda _line: None,
            playback_func=lambda _path: None,
        )
        row = self._manifest()["sources"][0]
        self.assertEqual(result["counts"]["unusable"], 1)
        self.assertEqual(row["label_review_status"], "rejected")
        self.assertIn("distortion persists after replay", row["review_note"])
        self.assertEqual(row["license_review_status"], "pending")
        self.assertEqual(row["independence_review_status"], "pending")

    def test_replay_option_replays_same_clip_before_recording_decision(self):
        answers = iter(["p", "a"] + ["s"] * 39)
        played_paths = []
        output = []
        result = review_sources(
            self.manifest,
            self.tracker,
            reviewer="Review Tester",
            input_func=lambda _prompt: next(answers),
            output_func=output.append,
            playback_func=lambda path: played_paths.append(Path(path)),
        )
        self.assertEqual(len(played_paths), 41)
        self.assertEqual(played_paths[0], played_paths[1])
        self.assertIn("Replaying cry_001", "\n".join(output))
        self.assertEqual(result["approved_labels_by_class"]["cry"], 1)


if __name__ == "__main__":
    unittest.main()
