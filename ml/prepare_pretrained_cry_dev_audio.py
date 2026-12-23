"""Convert only approved ESC-50 folds to the standalone model's WAV contract.

Run this helper with the project's SciPy-enabled .venv-cnn. Converted audio is
temporary evaluation input; this module never writes into the ESC-50 source.
"""

import argparse
import csv
import hashlib
import json
from pathlib import Path

import numpy as np
import soundfile as sf


ALLOWED_FOLDS = frozenset((1, 2, 3))
SOURCE_RATE = 44_100
TARGET_RATE = 16_000
UPSAMPLE = 160
DOWNSAMPLE = 441


class DevAudioPreparationError(ValueError):
    """Invalid metadata, source WAV, or unsafe fold selection."""


def select_metadata_rows(metadata_path: Path, folds: tuple[int, ...]) -> list[dict]:
    requested = tuple(sorted(set(int(fold) for fold in folds)))
    if not requested or not set(requested) <= ALLOWED_FOLDS:
        raise DevAudioPreparationError(
            "pretrained development audio is restricted to ESC-50 folds 1-3"
        )

    rows: list[dict] = []
    selected_names: set[str] = set()
    with Path(metadata_path).open("r", newline="", encoding="utf-8-sig") as handle:
        reader = csv.DictReader(handle)
        required = {"filename", "fold", "target", "category"}
        if not required <= set(reader.fieldnames or ()):
            raise DevAudioPreparationError("ESC-50 metadata lacks required columns")
        for row in reader:
            try:
                fold = int(row["fold"])
                target = int(row["target"])
            except (TypeError, ValueError) as error:
                raise DevAudioPreparationError("invalid ESC-50 fold or target") from error
            if fold not in requested:
                continue

            filename = row["filename"]
            if (Path(filename).name != filename or
                    not filename.lower().endswith(".wav") or
                    not filename.startswith(f"{fold}-")):
                raise DevAudioPreparationError(
                    f"filename does not match its fold metadata: {filename!r}"
                )
            if filename in selected_names:
                raise DevAudioPreparationError(f"duplicate metadata filename: {filename}")
            category = row["category"]
            if (target == 20) != (category == "crying_baby"):
                raise DevAudioPreparationError(
                    f"cry label/category mismatch for {filename}: {target}/{category}"
                )
            selected_names.add(filename)
            source_parts = Path(filename).stem.split("-")
            rows.append({
                "filename": filename,
                "fold": fold,
                "target": target,
                "label": "cry" if target == 20 else "non_cry",
                "category": category,
                "source_id": source_parts[1] if len(source_parts) > 1 else "",
                "src_file": row.get("src_file", ""),
                "take": row.get("take", ""),
            })

    rows.sort(key=lambda item: (item["fold"], item["filename"]))
    if not rows:
        raise DevAudioPreparationError("no rows found for requested folds")
    return rows


def partition_source_ids(rows: list[dict], excluded_source_ids: set[str]) -> tuple[list[dict], list[dict]]:
    excluded_ids = {str(source_id) for source_id in excluded_source_ids}
    included = [row for row in rows if row["source_id"] not in excluded_ids]
    excluded = [row for row in rows if row["source_id"] in excluded_ids]
    return included, excluded


def _resample_pcm16(source_path: Path, output_path: Path) -> None:
    try:
        from scipy.signal import resample_poly
    except ImportError as error:
        raise DevAudioPreparationError(
            "this helper requires SciPy; run it with .venv-cnn Python"
        ) from error

    info = sf.info(str(source_path))
    if info.format != "WAV" or info.samplerate != SOURCE_RATE or info.channels != 1:
        raise DevAudioPreparationError(
            f"expected mono 44.1 kHz WAV, got {info.format}/{info.samplerate}Hz/"
            f"{info.channels}ch: {source_path.name}"
        )
    source, rate = sf.read(str(source_path), dtype="float32", always_2d=True)
    if rate != SOURCE_RATE or source.shape != (info.frames, 1):
        raise DevAudioPreparationError(f"incomplete or invalid source WAV: {source_path.name}")
    if not np.isfinite(source).all():
        raise DevAudioPreparationError(f"non-finite source samples: {source_path.name}")

    converted = resample_poly(
        source[:, 0], UPSAMPLE, DOWNSAMPLE, window=("kaiser", 5.0)
    )
    if converted.size == 0 or not np.isfinite(converted).all():
        raise DevAudioPreparationError(f"resampling failed: {source_path.name}")
    converted = np.clip(converted, -1.0, 32767.0 / 32768.0)
    output_path.parent.mkdir(parents=True, exist_ok=True)
    sf.write(
        str(output_path), converted, TARGET_RATE,
        format="WAV", subtype="PCM_16",
    )


def prepare_fold_audio(
    esc50_root: Path,
    output_dir: Path,
    folds: tuple[int, ...],
    excluded_source_ids: set[str] | None = None,
) -> dict:
    esc50_root = Path(esc50_root).resolve()
    audio_root = (esc50_root / "audio").resolve()
    metadata_path = esc50_root / "meta" / "esc50.csv"
    if not metadata_path.is_file() or not audio_root.is_dir():
        raise DevAudioPreparationError("ESC-50 root must contain meta/esc50.csv and audio/")

    rows = select_metadata_rows(metadata_path, folds)
    rows, excluded_rows = partition_source_ids(
        rows, excluded_source_ids or set()
    )
    if not rows:
        raise DevAudioPreparationError("source-ID exclusion removed all selected clips")
    output_dir = Path(output_dir)
    output_dir.mkdir(parents=True, exist_ok=False)
    output_rows = []
    canonical_metadata = json.dumps(rows, sort_keys=True, separators=(",", ":")).encode()

    for row in rows:
        source_path = audio_root / row["filename"]
        resolved_source = source_path.resolve()
        if (resolved_source.parent != audio_root or
                resolved_source.name != row["filename"] or
                not resolved_source.name.startswith(f"{row['fold']}-")):
            raise DevAudioPreparationError(
                f"source path escaped the requested fold: {row['filename']}"
            )
        if not resolved_source.is_file():
            raise DevAudioPreparationError(f"missing source WAV: {row['filename']}")
        destination = output_dir / row["filename"]
        _resample_pcm16(resolved_source, destination)
        output_rows.append({**row, "prepared_filename": row["filename"]})

    manifest = {
        "dataset": "ESC-50",
        "folds": list(sorted(set(folds))),
        "source_sample_rate": SOURCE_RATE,
        "prepared_sample_rate": TARGET_RATE,
        "resampling": "scipy.signal.resample_poly(up=160, down=441, Kaiser beta=5)",
        "prepared_subtype": "PCM_16",
        "selected_metadata_sha256": hashlib.sha256(canonical_metadata).hexdigest(),
        "excluded_shared_source_rows": excluded_rows,
        "excluded_shared_source_ids": sorted({row["source_id"] for row in excluded_rows}),
        "audio_files": output_rows,
        "opened_audio_folds": list(sorted(set(folds))),
    }
    (output_dir / "prepared_manifest.json").write_text(
        json.dumps(manifest, indent=2) + "\n", encoding="utf-8"
    )
    return manifest


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--esc50-root", type=Path, required=True)
    parser.add_argument("--output-dir", type=Path, required=True)
    parser.add_argument("--folds", type=int, nargs="+", choices=(1, 2, 3), required=True)
    parser.add_argument("--exclude-source-id", nargs="*", default=[],
                        help="exclude rows with these source IDs before opening WAVs")
    args = parser.parse_args(argv)
    try:
        manifest = prepare_fold_audio(
            args.esc50_root, args.output_dir, tuple(args.folds),
            set(args.exclude_source_id),
        )
    except (DevAudioPreparationError, OSError, RuntimeError) as error:
        parser.exit(2, f"ESC-50 development audio preparation failed: {error}\n")
    cry_count = sum(row["target"] == 20 for row in manifest["audio_files"])
    print(
        f"prepared={len(manifest['audio_files'])} cry={cry_count} "
        f"noncry={len(manifest['audio_files']) - cry_count} "
        f"audio_folds={manifest['opened_audio_folds']}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
