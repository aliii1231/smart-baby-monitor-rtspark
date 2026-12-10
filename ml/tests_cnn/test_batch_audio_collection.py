import csv
import hashlib
import json
from pathlib import Path
import tempfile
import unittest
import wave

import numpy as np

from ml.batch_audio_collection import (
    BatchCollectionError,
    _pcm_sha256,
    _report_template,
    _save_wav_no_overwrite,
    _write_report_atomic,
    initialize_manifest,
    inspect_capture_pcm,
    read_source_excerpt,
    run_batch,
    validate_manifest,
)
from ml.board_audio_collection import TRACKER_FIELDS, initialize_tracker


def _write_wav(path: Path, frequency: float, frames: int = 32_000) -> bytes:
    samples = np.rint(
        3_000 * np.sin(
            2 * np.pi * frequency * np.arange(frames, dtype=np.float64) / 16_000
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


class FakeSerial:
    def __init__(self):
        self.closed = False

    def __enter__(self):
        return self

    def __exit__(self, exc_type, exc_value, traceback):
        self.closed = True


class BatchAudioCollectionTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.root = Path(self.temporary.name) / "data" / "ml" / "board_eval"
        self.sources_dir = self.root / "sources"
        self.recordings_dir = self.root / "recordings"
        self.sources_dir.mkdir(parents=True)
        self.recordings_dir.mkdir()
        self.tracker = self.root / "collection_tracker.csv"
        self.manifest = self.root / "batch_sources.json"
        self.report = self.root / "batch_report.json"
        initialize_tracker(self.tracker)
        self._write_manifest()

    def tearDown(self):
        self.temporary.cleanup()

    def _write_manifest(self, pending_id=None, duplicate_source_id=False):
        sources = []
        for index in range(40):
            label = "cry" if index < 20 else "non_cry"
            prefix = "cry" if label == "cry" else "non_cry"
            recording_id = f"{prefix}_{index + 1 if index < 20 else index - 19:03d}"
            source_path = self.sources_dir / f"{recording_id}.wav"
            _write_wav(source_path, 250 + index * 19)
            source_id = (
                "asset-000" if duplicate_source_id and index == 1
                else f"asset-{index:03d}"
            )
            status = "pending" if recording_id == pending_id else "approved"
            sources.append({
                "recording_id": recording_id,
                "label": label,
                "original_source_id": source_id,
                "source_url": f"https://example.test/source/{index}",
                "source_title": f"Source {index}",
                "creator": f"Creator {index}",
                "license": "CC0",
                "source_file": f"sources/{recording_id}.wav",
                "source_sha256": hashlib.sha256(source_path.read_bytes()).hexdigest(),
                "excerpt_start_frame": 0,
                "license_review_status": status,
                "independence_review_status": status,
                "label_review_status": status,
                "reviewed_by": "reviewer" if status == "approved" else "",
                "reviewed_on": "2026-12-08" if status == "approved" else "",
                "review_note": "synthetic fixture",
            })
        self.manifest.write_text(
            json.dumps({"version": 1, "sources": sources}, indent=2),
            encoding="utf-8",
        )
        return sources

    def _read_tracker(self):
        with self.tracker.open("r", encoding="utf-8", newline="") as source:
            return list(csv.DictReader(source))

    def test_manifest_requires_exact_count_preapproval_and_human_evidence(self):
        validation = validate_manifest(self.manifest, self.tracker)
        self.assertTrue(validation.ready, validation.errors)
        self.assertEqual(len(validation.sources), 40)
        self.assertEqual(validation.manifest_sha256,
                         hashlib.sha256(self.manifest.read_bytes()).hexdigest())

        self._write_manifest(pending_id="cry_001")
        pending = validate_manifest(self.manifest, self.tracker)
        self.assertFalse(pending.ready)
        self.assertEqual(pending.pending_sources, ("cry_001",))
        with self.assertRaisesRegex(BatchCollectionError, "human-approved"):
            run_batch(
                pending, self.tracker, self.report, "COM5",
                serial_factory=lambda *args: self.fail("serial must not open"),
                playback=lambda *args: self.fail("source must not play"),
            )

    def test_manifest_rejects_duplicate_source_and_changed_asset_hash(self):
        self._write_manifest(duplicate_source_id=True)
        report = validate_manifest(self.manifest, self.tracker)
        self.assertTrue(any("duplicate original_source_id" in error
                            for error in report.errors))

        sources = self._write_manifest()
        sources[0]["source_sha256"] = "0" * 64
        self.manifest.write_text(
            json.dumps({"version": 1, "sources": sources}), encoding="utf-8"
        )
        report = validate_manifest(self.manifest, self.tracker)
        self.assertTrue(any("does not match local WAV" in error
                            for error in report.errors))

    def test_manifest_rejects_slot_label_mismatch(self):
        sources = self._write_manifest()
        sources[0]["recording_id"] = "non_cry_001"
        self.manifest.write_text(
            json.dumps({"version": 1, "sources": sources}), encoding="utf-8"
        )
        report = validate_manifest(self.manifest, self.tracker)
        self.assertTrue(any("does not match slot" in error for error in report.errors))
        self.assertTrue(any("duplicate recording_id" in error
                            for error in report.errors))

    def test_manifest_requires_twenty_sources_per_label(self):
        sources = self._write_manifest()
        sources[0]["label"] = "non_cry"
        self.manifest.write_text(
            json.dumps({"version": 1, "sources": sources}), encoding="utf-8"
        )
        report = validate_manifest(self.manifest, self.tracker)
        self.assertTrue(any("exactly 20 cry and 20 non_cry" in error
                            for error in report.errors))

    def test_manifest_can_use_an_appended_replacement_tracker_slot(self):
        tracker_row = {
            "recording_id": "cry_021",
            "filename": "",
            "original_source_id": "",
            "source_url": "",
            "creator": "",
            "license": "",
            "label": "cry",
            "audio_quality_status": "pending",
            "uniqueness_status": "pending",
        }
        with self.tracker.open("a", encoding="utf-8", newline="") as output:
            csv.DictWriter(output, fieldnames=TRACKER_FIELDS).writerow(tracker_row)
        sources = self._write_manifest()
        sources[0]["recording_id"] = "cry_021"
        self.manifest.write_text(
            json.dumps({"version": 1, "sources": sources}), encoding="utf-8"
        )

        validation = validate_manifest(self.manifest, self.tracker)
        self.assertTrue(validation.ready, validation.errors)
        self.assertEqual(validation.sources[0].recording_id, "cry_021")

    def test_template_has_no_fabricated_provenance(self):
        template = self.root / "blank.json"
        initialize_manifest(template)
        document = json.loads(template.read_text(encoding="utf-8"))
        self.assertEqual(len(document["sources"]), 40)
        self.assertTrue(all(not row["original_source_id"] for row in document["sources"]))
        self.assertTrue(all(row["license_review_status"] == "pending"
                            for row in document["sources"]))
        with self.assertRaisesRegex(BatchCollectionError, "refusing to overwrite"):
            initialize_manifest(template)

    def test_calibration_validates_one_approved_source_in_partial_manifest(self):
        complete_rows = self._write_manifest()
        partial_manifest = self.root / "partial.json"
        initialize_manifest(partial_manifest)
        document = json.loads(partial_manifest.read_text(encoding="utf-8"))
        document["sources"][0] = complete_rows[0]
        partial_manifest.write_text(json.dumps(document), encoding="utf-8")

        validation = validate_manifest(
            partial_manifest,
            self.tracker,
            recording_id="cry_001",
        )
        self.assertFalse(validation.errors, validation.errors)
        self.assertEqual(len(validation.sources), 1)
        self.assertTrue(validation.sources[0].preapproved)

    def test_source_excerpt_reads_two_seconds_without_replacing_capture(self):
        validation = validate_manifest(self.manifest, self.tracker)
        source = validation.sources[0]
        pcm, channels, rate = read_source_excerpt(source)
        self.assertEqual((channels, rate, len(pcm)), (1, 16_000, 64_000))
        self.assertEqual(
            hashlib.sha256(pcm).hexdigest(),
            hashlib.sha256(source.source_file.read_bytes()[44:]).hexdigest(),
        )

    def test_signal_checks_flag_silence_near_clip_and_normal_capture(self):
        silent = bytes(64_000)
        silent_metrics = inspect_capture_pcm(silent)
        self.assertEqual(silent_metrics["signal_level"], "silent")

        clipped = np.zeros(32_000, dtype="<i2")
        clipped[100] = -32_768
        clipped_metrics = inspect_capture_pcm(clipped.tobytes())
        self.assertEqual(clipped_metrics["near_clip_sample_count"], 1)
        self.assertEqual(clipped_metrics["near_clipping"], "human_review")

        normal = _write_wav(self.root / "normal.wav", 400)
        normal_metrics = inspect_capture_pcm(normal)
        self.assertEqual(normal_metrics["signal_level"], "above_project_silence_floor")
        self.assertEqual(normal_metrics["near_clipping"], "clear")

    def test_batch_uses_board_stream_and_preserves_human_quality_pending(self):
        validation = validate_manifest(self.manifest, self.tracker)
        calls = {"serial": 0, "playback": 0, "receive": 0}

        def serial_factory(port, baud):
            self.assertEqual((port, baud), ("COM5", 921_600))
            calls["serial"] += 1
            return FakeSerial()

        def playback(path):
            if path is not None:
                calls["playback"] += 1
                self.assertTrue(Path(path).is_file())

        def receive_stream(port):
            self.assertIsInstance(port, FakeSerial)
            calls["receive"] += 1
            pcm = _write_wav(
                self.root / f"synthetic_board_{calls['receive']}.wav",
                800 + calls["receive"] * 7,
            )
            return pcm

        report = run_batch(
            validation,
            self.tracker,
            self.report,
            "COM5",
            input_func=lambda _: "",
            output_func=lambda _: None,
            serial_factory=serial_factory,
            receive_stream=receive_stream,
            playback=playback,
        )
        self.assertEqual(report["state"], "complete")
        self.assertEqual(
            report["summary"]["technical_capture_pass_pending_human_review"], 40
        )
        self.assertEqual(report["summary"]["remaining_recordings"], 0)
        self.assertEqual(calls, {"serial": 40, "playback": 40, "receive": 40})
        rows = self._read_tracker()
        self.assertTrue(all(row["audio_quality_status"] == "pending" for row in rows))
        self.assertTrue(all(row["uniqueness_status"] == "unique" for row in rows))
        first_destination = self.recordings_dir / "cry_001.wav"
        recorded_pcm = wave.open(str(first_destination), "rb").readframes(32_000)
        source_pcm = read_source_excerpt(validation.sources[0])[0]
        self.assertNotEqual(recorded_pcm, source_pcm)

    def test_failed_stream_retries_bounded_and_does_not_save_partial_data(self):
        validation = validate_manifest(self.manifest, self.tracker)
        attempts = []
        actions = iter(("", "q"))

        def receive_stream(_):
            attempts.append(1)
            raise BatchCollectionError("synthetic CRC failure")

        report = run_batch(
            validation,
            self.tracker,
            self.report,
            "COM5",
            max_attempts=2,
            input_func=lambda _: next(actions),
            output_func=lambda _: None,
            serial_factory=lambda *_: FakeSerial(),
            receive_stream=receive_stream,
            playback=lambda _: None,
        )
        self.assertEqual(len(attempts), 2)
        self.assertEqual(report["state"], "stopped")
        self.assertEqual(report["results"]["cry_001"]["status"], "rejected_max_attempts")
        self.assertFalse((self.recordings_dir / "cry_001.wav").exists())
        self.assertEqual(report["summary"]["rejected_captures"], 2)
        self.assertEqual(report["summary"]["recordings_exhausted"], 1)
        self.assertEqual(report["summary"]["remaining_recordings"], 40)

    def test_existing_destination_is_never_overwritten(self):
        destination = self.recordings_dir / "existing.wav"
        destination.write_bytes(b"keep")
        with self.assertRaisesRegex(BatchCollectionError, "refusing to overwrite"):
            _save_wav_no_overwrite(bytes(64_000), destination)
        self.assertEqual(destination.read_bytes(), b"keep")

    def test_tracker_source_conflict_blocks_before_any_playback(self):
        validation = validate_manifest(self.manifest, self.tracker)
        rows = self._read_tracker()
        rows[0].update({
            "filename": "recordings/cry_001.wav",
            "original_source_id": "previous-candidate",
            "source_url": "https://example.test/previous",
            "creator": "Previous creator",
            "license": "CC0",
            "label": "cry",
            "audio_quality_status": "approved",
            "uniqueness_status": "pending",
        })
        with self.tracker.open("w", encoding="utf-8", newline="") as output:
            writer = csv.DictWriter(output, fieldnames=TRACKER_FIELDS)
            writer.writeheader()
            writer.writerows(rows)
        existing_pcm = _write_wav(self.recordings_dir / "cry_001.wav", 410)

        with self.assertRaisesRegex(BatchCollectionError, "already assigned"):
            run_batch(
                validation,
                self.tracker,
                self.report,
                "COM5",
                serial_factory=lambda *_: self.fail("UART must not open"),
                playback=lambda *_: self.fail("playback must not start"),
            )
        with wave.open(str(self.recordings_dir / "cry_001.wav"), "rb") as saved:
            self.assertEqual(saved.readframes(32_000), existing_pcm)

    def test_pause_resume_skips_already_captured_sample(self):
        validation = validate_manifest(self.manifest, self.tracker)
        capture_count = []
        actions = iter(("", "p"))

        def receive_stream(_):
            capture_count.append(1)
            return _write_wav(self.root / "board.wav", 730)

        first = run_batch(
            validation,
            self.tracker,
            self.report,
            "COM5",
            input_func=lambda _: next(actions),
            output_func=lambda _: None,
            serial_factory=lambda *_: FakeSerial(),
            receive_stream=receive_stream,
            playback=lambda _: None,
        )
        self.assertEqual(first["state"], "paused")
        self.assertEqual(first["summary"]["technical_capture_pass_pending_human_review"], 1)

        resumed = run_batch(
            validation,
            self.tracker,
            self.report,
            "COM5",
            resume=True,
            input_func=lambda _: "q",
            output_func=lambda _: None,
            serial_factory=lambda *_: self.fail("resume must not recapture cry_001"),
            receive_stream=receive_stream,
            playback=lambda _: None,
        )
        self.assertEqual(resumed["state"], "stopped")
        self.assertEqual(len(capture_count), 1)
        self.assertEqual(
            resumed["results"]["cry_001"]["status"],
            "captured_pending_human_quality_review",
        )
        self.assertEqual(
            resumed["summary"]["technical_capture_pass_pending_human_review"], 1
        )
        self.assertEqual(
            resumed["summary"]["existing_recordings_pending_human_review"], 0
        )

    def test_resume_reconciles_wav_saved_before_tracker_update(self):
        validation = validate_manifest(self.manifest, self.tracker)
        pcm = _write_wav(self.root / "interrupted.wav", 910)
        destination = self.recordings_dir / "cry_001.wav"
        _save_wav_no_overwrite(pcm, destination)
        report = _report_template(validation)
        result = report["results"]["cry_001"]
        result["status"] = "commit_pending"
        result["file"] = "recordings/cry_001.wav"
        result["pcm_sha256"] = _pcm_sha256(destination)
        _write_report_atomic(self.report, report)

        resumed = run_batch(
            validation,
            self.tracker,
            self.report,
            "COM5",
            resume=True,
            input_func=lambda _: "q",
            output_func=lambda _: None,
            serial_factory=lambda *_: self.fail("recovery must not open UART"),
            playback=lambda _: self.fail("recovery must not play source"),
        )
        self.assertEqual(
            resumed["results"]["cry_001"]["status"],
            "captured_pending_human_quality_review",
        )
        self.assertEqual(self._read_tracker()[0]["filename"], "recordings/cry_001.wav")
        self.assertEqual(destination.read_bytes()[:4], b"RIFF")


if __name__ == "__main__":
    unittest.main()
