#!/usr/bin/env python3
"""Receive one opt-in 1 s PCM clip framed by WAVBEGIN/WAVEND over USART1."""

import argparse
from datetime import datetime
from pathlib import Path
import re
import time
import wave

import serial


EXPECTED_PCM_BYTES = 32_000
SAMPLE_RATE = 16_000


def read_exact(port: serial.Serial, size: int, timeout_seconds: float) -> bytes:
    deadline = time.monotonic() + timeout_seconds
    chunks = bytearray()
    while len(chunks) < size:
        if time.monotonic() >= deadline:
            raise TimeoutError(f"timed out after {len(chunks)} of {size} PCM bytes")
        chunk = port.read(size - len(chunks))
        if chunk:
            chunks.extend(chunk)
    return bytes(chunks)


def safe_label(label: str) -> str:
    result = re.sub(r"[^A-Za-z0-9._-]+", "_", label).strip("._-")
    if not result:
        raise ValueError("label must contain at least one letter or digit")
    return result


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", required=True, help="serial port, e.g. COM5")
    parser.add_argument("--baud", type=int, required=True)
    parser.add_argument("--label", required=True, help="short clip label")
    args = parser.parse_args()

    output_dir = Path("data") / "audio"
    output_dir.mkdir(parents=True, exist_ok=True)
    timestamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    output_path = output_dir / f"{safe_label(args.label)}_{timestamp}.wav"

    with serial.Serial(args.port, args.baud, timeout=1) as port:
        print(f"Waiting for WAVBEGIN on {args.port} at {args.baud} baud...")
        while True:
            line = port.readline()
            if not line:
                continue
            if not line.startswith(b"WAVBEGIN "):
                continue
            try:
                announced_bytes = int(line.split()[1])
            except (IndexError, ValueError) as error:
                raise ValueError(f"invalid WAVBEGIN marker: {line!r}") from error
            if announced_bytes != EXPECTED_PCM_BYTES:
                raise ValueError(
                    f"expected {EXPECTED_PCM_BYTES} bytes, board announced "
                    f"{announced_bytes}"
                )

            timeout = max(10.0, (announced_bytes * 10.0 / args.baud) + 5.0)
            pcm = read_exact(port, announced_bytes, timeout)
            end_line = port.readline()
            while end_line == b"":
                end_line = port.readline()
            if end_line.strip() != b"WAVEND":
                raise ValueError(f"expected WAVEND, received {end_line!r}")
            break

    with wave.open(str(output_path), "wb") as wav_file:
        wav_file.setnchannels(1)
        wav_file.setsampwidth(2)
        wav_file.setframerate(SAMPLE_RATE)
        wav_file.writeframes(pcm)

    print(f"Saved {len(pcm)} PCM bytes to {output_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
