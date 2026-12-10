#!/usr/bin/env python3
"""Receive one validated two-second PCM16 stream from the opt-in WAV firmware."""

import argparse
from datetime import datetime
import os
from pathlib import Path
import re
import struct
import tempfile
import time
import wave

import serial


MAGIC = b"AS2F"
VERSION = 1
HEADER = struct.Struct("<4sBBHHHI")
BEGIN = 1
BLOCK = 2
COMPLETE = 3
ABORT = 4
BLOCK_SAMPLES = 160
BLOCK_COUNT = 200
TOTAL_SAMPLES = BLOCK_SAMPLES * BLOCK_COUNT
SAMPLE_RATE = 16_000
START_TIMEOUT_SECONDS = 30.0
RECORD_TIMEOUT_SECONDS = 3.0
MAX_RECORDING_SECONDS = 10.0
SERIAL_READ_TIMEOUT_SECONDS = 0.1
CRC32_POLYNOMIAL = 0xEDB88320


class CaptureError(Exception):
    """The stream was invalid, incomplete, or interrupted."""


def crc32_update(crc: int, data: bytes) -> int:
    for byte in data:
        crc ^= byte
        for _ in range(8):
            crc = (crc >> 1) ^ (
                CRC32_POLYNOMIAL if crc & 1 else 0
            )
    return crc & 0xFFFFFFFF


def frame_crc(header_without_crc: bytes, payload: bytes) -> int:
    crc = crc32_update(0xFFFFFFFF, header_without_crc)
    crc = crc32_update(crc, payload)
    return crc ^ 0xFFFFFFFF


class SerialFrameReader:
    def __init__(self, port: serial.Serial):
        self.port = port
        self.buffer = bytearray()

    def _read_chunk(self, deadline: float, maximum: int = 256) -> None:
        if time.monotonic() >= deadline:
            raise TimeoutError("serial stream timed out")
        chunk = self.port.read(maximum)
        if not chunk:
            if time.monotonic() >= deadline:
                raise TimeoutError("serial stream timed out")
            return
        self.buffer.extend(chunk)

    def read_exact(self, size: int, deadline: float) -> bytes:
        while len(self.buffer) < size:
            self._read_chunk(deadline)
        result = bytes(self.buffer[:size])
        del self.buffer[:size]
        return result

    def synchronize(self, deadline: float) -> None:
        while True:
            marker_index = self.buffer.find(MAGIC)
            if marker_index >= 0:
                del self.buffer[:marker_index]
                return

            preserve = min(len(self.buffer), len(MAGIC) - 1)
            if preserve < len(self.buffer):
                del self.buffer[:-preserve]
            self._read_chunk(deadline)


def read_frame(
    reader: SerialFrameReader, deadline: float, synchronize: bool = False
) -> tuple[int, int, int, bytes]:
    if synchronize:
        reader.synchronize(deadline)
    header = reader.read_exact(HEADER.size, deadline)
    magic, version, record_type, sequence, sample_count, payload_length, crc = (
        HEADER.unpack(header)
    )
    if magic != MAGIC or version != VERSION:
        raise CaptureError("bad frame magic or protocol version")
    if payload_length > BLOCK_SAMPLES * 2:
        raise CaptureError("frame payload exceeds the protocol maximum")
    payload = reader.read_exact(payload_length, deadline)
    expected_crc = frame_crc(header[:12], payload)
    if crc != expected_crc:
        raise CaptureError(
            f"CRC mismatch record_type={record_type} sequence={sequence} "
            f"expected_crc=0x{expected_crc:08X} actual_crc=0x{crc:08X}"
        )
    return record_type, sequence, sample_count, payload


def receive_capture(port: serial.Serial) -> bytes:
    reader = SerialFrameReader(port)
    deadline = time.monotonic() + START_TIMEOUT_SECONDS
    recording_deadline = None
    expected_sequence = 0
    pcm = bytearray()
    started = False

    while True:
        record_type, sequence, sample_count, payload = read_frame(
            reader, deadline, synchronize=not started
        )

        if not started:
            if record_type != BEGIN:
                continue
            if (sequence, sample_count, payload) != (
                0,
                0,
                struct.pack("<IHHI", TOTAL_SAMPLES, BLOCK_SAMPLES,
                            BLOCK_COUNT, SAMPLE_RATE),
            ):
                raise CaptureError("BEGIN record dimensions do not match")
            started = True
            recording_deadline = time.monotonic() + MAX_RECORDING_SECONDS
            deadline = min(time.monotonic() + RECORD_TIMEOUT_SECONDS,
                           recording_deadline)
            continue

        if record_type == BLOCK:
            if sequence != expected_sequence:
                raise CaptureError(
                    f"block sequence mismatch: expected {expected_sequence}, "
                    f"received {sequence}"
                )
            if sample_count != BLOCK_SAMPLES or len(payload) != BLOCK_SAMPLES * 2:
                raise CaptureError("block sample count or payload size invalid")
            pcm.extend(payload)
            expected_sequence += 1
            deadline = min(time.monotonic() + RECORD_TIMEOUT_SECONDS,
                           recording_deadline)
            continue

        if record_type == ABORT:
            if (len(payload) != 2 or sequence < expected_sequence or
                    sequence > BLOCK_COUNT or
                    sample_count != sequence * BLOCK_SAMPLES):
                raise CaptureError("malformed ABORT record")
            reason = struct.unpack("<H", payload)[0]
            raise CaptureError(
                f"board aborted capture reason={reason}, "
                f"received_blocks={expected_sequence}"
            )

        if record_type == COMPLETE:
            if (sequence != BLOCK_COUNT or sample_count != TOTAL_SAMPLES or
                    payload or expected_sequence != BLOCK_COUNT or
                    len(pcm) != TOTAL_SAMPLES * 2):
                raise CaptureError("COMPLETE record count does not match data")
            return bytes(pcm)

        raise CaptureError(f"unexpected record type {record_type}")


def safe_label(label: str) -> str:
    result = re.sub(r"[^A-Za-z0-9._-]+", "_", label).strip("._-")
    if not result:
        raise ValueError("label must contain at least one letter or digit")
    return result


def save_wav_atomic(pcm: bytes, output_path: Path) -> None:
    if len(pcm) != TOTAL_SAMPLES * 2:
        raise CaptureError("refusing to save a non-exact PCM capture")
    output_path.parent.mkdir(parents=True, exist_ok=True)
    temporary_path = None
    try:
        with tempfile.NamedTemporaryFile(
            prefix=f".{output_path.stem}.",
            suffix=".tmp",
            dir=output_path.parent,
            delete=False,
        ) as temporary:
            temporary_path = Path(temporary.name)
        with wave.open(str(temporary_path), "wb") as wav_file:
            wav_file.setnchannels(1)
            wav_file.setsampwidth(2)
            wav_file.setframerate(SAMPLE_RATE)
            wav_file.writeframes(pcm)
        os.replace(temporary_path, output_path)
    except Exception:
        if temporary_path is not None:
            temporary_path.unlink(missing_ok=True)
        raise


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True, help="serial port, e.g. COM5")
    parser.add_argument("--baud", type=int, default=921600)
    parser.add_argument("--label", required=True, help="short clip label")
    args = parser.parse_args()

    output_dir = Path("data") / "audio"
    timestamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    output_path = output_dir / f"{safe_label(args.label)}_{timestamp}.wav"
    try:
        with serial.Serial(args.port, args.baud,
                           timeout=SERIAL_READ_TIMEOUT_SECONDS) as port:
            print(f"Waiting for a complete stream on {args.port} at {args.baud}...")
            pcm = receive_capture(port)
        save_wav_atomic(pcm, output_path)
    except (CaptureError, TimeoutError, serial.SerialException) as error:
        print(f"Capture rejected: {error}")
        return 1

    print(f"Saved validated 2 s capture ({len(pcm)} PCM bytes) to {output_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
