import io
import itertools
import struct
import tempfile
import unittest
import wave
from pathlib import Path
from unittest.mock import patch

import capture_wav


def build_frame(record_type, sequence, sample_count, payload=b""):
    header = capture_wav.HEADER.pack(
        capture_wav.MAGIC,
        capture_wav.VERSION,
        record_type,
        sequence,
        sample_count,
        len(payload),
        0,
    )
    crc = capture_wav.frame_crc(header[:12], payload)
    return header[:12] + struct.pack("<I", crc) + payload


def begin_frame():
    return build_frame(
        capture_wav.BEGIN,
        0,
        0,
        struct.pack("<IHHI", capture_wav.TOTAL_SAMPLES,
                    capture_wav.BLOCK_SAMPLES, capture_wav.BLOCK_COUNT,
                    capture_wav.SAMPLE_RATE),
    )


def block_frame(sequence, payload=None):
    if payload is None:
        payload = bytes(capture_wav.BLOCK_SAMPLES * 2)
    return build_frame(capture_wav.BLOCK, sequence,
                       capture_wav.BLOCK_SAMPLES, payload)


def full_stream():
    frames = [begin_frame()]
    frames.extend(block_frame(sequence)
                  for sequence in range(capture_wav.BLOCK_COUNT))
    frames.append(build_frame(capture_wav.COMPLETE,
                              capture_wav.BLOCK_COUNT,
                              capture_wav.TOTAL_SAMPLES))
    return b"".join(frames)


class FakeSerial:
    def __init__(self, data, max_read=None):
        self.data = io.BytesIO(data)
        self.timeout = 1
        self.max_read = max_read

    def read(self, size):
        if self.max_read is not None:
            size = min(size, self.max_read)
        return self.data.read(size)


class CaptureWavTests(unittest.TestCase):
    def test_complete_ordered_stream_is_accepted(self):
        pcm = capture_wav.receive_capture(
            FakeSerial(b"x" * 8192 + b"old console output\r\n" + full_stream())
        )
        self.assertEqual(len(pcm), capture_wav.TOTAL_SAMPLES * 2)

    def test_fragmented_serial_reads_preserve_frame_boundaries(self):
        serial_port = FakeSerial(begin_frame() + block_frame(0), max_read=3)
        reader = capture_wav.SerialFrameReader(serial_port)
        record_type, sequence, sample_count, payload = capture_wav.read_frame(
            reader, capture_wav.time.monotonic() + 1, synchronize=True
        )
        self.assertEqual(record_type, capture_wav.BEGIN)
        self.assertEqual((sequence, sample_count), (0, 0))
        self.assertEqual(len(payload), 12)

        record_type, sequence, sample_count, payload = capture_wav.read_frame(
            reader, capture_wav.time.monotonic() + 1
        )
        self.assertEqual(record_type, capture_wav.BLOCK)
        self.assertEqual((sequence, sample_count), (0, 160))
        self.assertEqual(len(payload), 320)

    def test_missing_duplicate_and_out_of_order_blocks_rejected(self):
        begin = begin_frame()
        cases = [
            begin + block_frame(1),
            begin + block_frame(0) + block_frame(0),
            begin + block_frame(0) + block_frame(2),
        ]
        for stream in cases:
            with self.subTest(stream_length=len(stream)):
                with self.assertRaises((capture_wav.CaptureError, TimeoutError)):
                    capture_wav.receive_capture(FakeSerial(stream))

    def test_bad_crc_abort_incomplete_and_wrong_begin_rejected(self):
        bad_crc = bytearray(begin_frame())
        bad_crc[-1] ^= 0x01
        inputs = [
            bytes(bad_crc),
            begin_frame() + build_frame(capture_wav.ABORT, 0, 0,
                                        struct.pack("<H", 1)),
            begin_frame() + block_frame(0),
            build_frame(capture_wav.BEGIN, 0, 0, b"\x00" * 12),
        ]
        for stream in inputs:
            with self.subTest(stream_length=len(stream)):
                with self.assertRaises((capture_wav.CaptureError, TimeoutError)):
                    capture_wav.receive_capture(FakeSerial(stream))

    def test_crc_error_reports_frame_metadata_not_pcm(self):
        payload = bytes(range(256)) + bytes(range(64))
        bad_block = bytearray(block_frame(17, payload))
        bad_block[12] ^= 0x01
        stream = begin_frame() + bytes(bad_block)
        with self.assertRaises(capture_wav.CaptureError) as raised:
            capture_wav.receive_capture(FakeSerial(stream))

        message = str(raised.exception)
        self.assertIn("record_type=2", message)
        self.assertIn("sequence=17", message)
        self.assertRegex(message, r"expected_crc=0x[0-9A-F]{8}")
        self.assertRegex(message, r"actual_crc=0x[0-9A-F]{8}")
        self.assertNotIn(payload.hex(), message)

    def test_oversized_and_malformed_blocks_are_rejected(self):
        oversized_header = capture_wav.HEADER.pack(
            capture_wav.MAGIC, capture_wav.VERSION, capture_wav.BLOCK,
            0, capture_wav.BLOCK_SAMPLES,
            capture_wav.BLOCK_SAMPLES * 2 + 1, 0,
        )
        malformed_block = build_frame(
            capture_wav.BLOCK, 0, capture_wav.BLOCK_SAMPLES, b"\x00\x00"
        )
        premature_complete = build_frame(
            capture_wav.COMPLETE, capture_wav.BLOCK_COUNT,
            capture_wav.TOTAL_SAMPLES,
        )
        for stream in (
            begin_frame() + oversized_header,
            begin_frame() + malformed_block,
            begin_frame() + premature_complete,
        ):
            with self.subTest(stream_length=len(stream)):
                with self.assertRaises(capture_wav.CaptureError):
                    capture_wav.receive_capture(FakeSerial(stream))

    def test_silence_timeout_rejects_capture(self):
        with patch.object(capture_wav.time, "monotonic",
                          side_effect=itertools.count()):
            with self.assertRaises(TimeoutError):
                capture_wav.receive_capture(FakeSerial(b""))

    def test_stalled_stream_after_begin_times_out(self):
        with patch.object(capture_wav.time, "monotonic",
                          side_effect=itertools.count()):
            with self.assertRaises(TimeoutError):
                capture_wav.receive_capture(FakeSerial(begin_frame()))

    def test_preamble_without_a_frame_marker_is_time_bounded(self):
        serial_port = FakeSerial(b"x" * 8192)
        reader = capture_wav.SerialFrameReader(serial_port)
        with patch.object(capture_wav.time, "monotonic",
                          side_effect=itertools.count()):
            with self.assertRaises(TimeoutError):
                reader.synchronize(5)
        self.assertLessEqual(len(reader.buffer), len(capture_wav.MAGIC) - 1)

    def test_serial_read_timeout_is_not_reconfigured_per_read(self):
        serial_port = FakeSerial(b"preamble" + begin_frame(), max_read=2)
        initial_timeout = serial_port.timeout
        pcm_reader = capture_wav.SerialFrameReader(serial_port)
        capture_wav.read_frame(
            pcm_reader, capture_wav.time.monotonic() + 1, synchronize=True
        )
        self.assertEqual(serial_port.timeout, initial_timeout)

    def test_wav_is_saved_only_for_exact_complete_pcm(self):
        pcm = bytes(capture_wav.TOTAL_SAMPLES * 2)
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "clip.wav"
            capture_wav.save_wav_atomic(pcm, path)
            with wave.open(str(path), "rb") as wav_file:
                self.assertEqual(wav_file.getnchannels(), 1)
                self.assertEqual(wav_file.getsampwidth(), 2)
                self.assertEqual(wav_file.getframerate(), 16_000)
                self.assertEqual(wav_file.getnframes(),
                                 capture_wav.TOTAL_SAMPLES)

            path.unlink()
            with self.assertRaises(capture_wav.CaptureError):
                capture_wav.save_wav_atomic(pcm[:-2], path)
            self.assertFalse(path.exists())


if __name__ == "__main__":
    unittest.main()
