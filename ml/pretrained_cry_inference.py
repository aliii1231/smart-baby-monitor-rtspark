"""Standalone INT8 YAMNet-style cry inference; separate from the project CNN."""

import argparse
from functools import lru_cache
from pathlib import Path
import sys

import numpy as np
import soundfile as sf


SAMPLE_RATE = 16_000
STFT_WINDOW_SAMPLES = 400  # 25 ms
STFT_HOP_SAMPLES = 160  # 10 ms
FFT_LENGTH = 512
MEL_BANDS = 64
MEL_MIN_HZ = 125.0
MEL_MAX_HZ = 7_500.0
LOG_OFFSET = np.float32(0.001)
PATCH_FRAMES = 96
PATCH_HOP_FRAMES = 48
PATCH_HOP_SAMPLES = int(round(0.48 * SAMPLE_RATE))
MIN_PATCH_WAVEFORM_SAMPLES = (
    PATCH_FRAMES * STFT_HOP_SAMPLES
    + STFT_WINDOW_SAMPLES
    - STFT_HOP_SAMPLES
)
CLASS_COUNT = 521
CRY_CLASS_INDICES = (19, 20)
DEFAULT_MODEL = Path("models/pretrained_cry/model.tflite")


class PretrainedCryError(Exception):
    """Invalid input WAV, incompatible model tensor, or inference failure."""


def read_wav_16k_mono(path: Path) -> np.ndarray:
    """Read the required 16 kHz mono PCM16 WAV and scale samples by 32768."""
    path = Path(path)
    try:
        info = sf.info(str(path))
        if (info.format != "WAV" or info.subtype != "PCM_16" or
                info.channels != 1 or info.samplerate != SAMPLE_RATE):
            raise PretrainedCryError(
                "WAV must be mono 16 kHz PCM16; resampling and channel mixing "
                "are not performed"
            )
        if info.frames < 1:
            raise PretrainedCryError("WAV contains no audio samples")
        pcm, sample_rate = sf.read(
            str(path), dtype="int16", always_2d=True
        )
    except PretrainedCryError:
        raise
    except (OSError, RuntimeError, ValueError, sf.LibsndfileError) as error:
        raise PretrainedCryError(f"cannot read WAV: {error}") from error

    if sample_rate != SAMPLE_RATE or pcm.shape != (info.frames, 1):
        raise PretrainedCryError("WAV read returned incomplete or invalid audio")
    waveform = pcm[:, 0].astype(np.float32) / np.float32(32768.0)
    if not np.isfinite(waveform).all():
        raise PretrainedCryError("WAV contains non-finite samples")
    return waveform


def _validate_waveform(waveform: np.ndarray) -> np.ndarray:
    waveform = np.asarray(waveform, dtype=np.float32)
    if waveform.ndim != 1 or waveform.size == 0:
        raise PretrainedCryError("waveform must be a nonempty mono vector")
    if not np.isfinite(waveform).all():
        raise PretrainedCryError("waveform contains non-finite samples")
    if np.max(np.abs(waveform)) > 1.0:
        raise PretrainedCryError("waveform must be scaled to the range [-1, 1]")
    return waveform


def pad_waveform_for_patches(waveform: np.ndarray) -> np.ndarray:
    """Apply YAMNet's zero-padding to a complete 0.48 s patch-hop boundary."""
    waveform = _validate_waveform(waveform)
    sample_count = waveform.size
    target_count = max(sample_count, MIN_PATCH_WAVEFORM_SAMPLES)
    after_first_patch = target_count - MIN_PATCH_WAVEFORM_SAMPLES
    hop_count = (after_first_patch + PATCH_HOP_SAMPLES - 1) // PATCH_HOP_SAMPLES
    target_count = MIN_PATCH_WAVEFORM_SAMPLES + hop_count * PATCH_HOP_SAMPLES
    if target_count == sample_count:
        return np.ascontiguousarray(waveform)
    return np.pad(
        waveform,
        (0, target_count - sample_count),
        mode="constant",
        constant_values=0.0,
    ).astype(np.float32, copy=False)


def _hz_to_mel(frequency_hz: np.ndarray) -> np.ndarray:
    """TensorFlow's linear_to_mel_weight_matrix uses the HTK mel scale."""
    return np.float32(2595.0) * np.log10(
        np.float32(1.0) + np.asarray(frequency_hz, dtype=np.float32)
        / np.float32(700.0)
    )


def _mel_to_hz(mel: np.ndarray) -> np.ndarray:
    return np.float32(700.0) * (
        np.power(np.float32(10.0), np.asarray(mel, dtype=np.float32)
                 / np.float32(2595.0)) - np.float32(1.0)
    )


@lru_cache(maxsize=1)
def yamnet_mel_filterbank() -> np.ndarray:
    """Return the 257-by-64 HTK triangular matrix used by official YAMNet."""
    lower_mel, upper_mel = _hz_to_mel(
        np.asarray([MEL_MIN_HZ, MEL_MAX_HZ], dtype=np.float32)
    )
    mel_edges = np.linspace(
        lower_mel, upper_mel, MEL_BANDS + 2, dtype=np.float32
    )
    hz_edges = _mel_to_hz(mel_edges)
    linear_hz = np.linspace(
        0.0, SAMPLE_RATE / 2.0, FFT_LENGTH // 2 + 1, dtype=np.float32
    )
    lower_slopes = (
        linear_hz[:, None] - hz_edges[None, :-2]
    ) / (hz_edges[1:-1] - hz_edges[:-2])[None, :]
    upper_slopes = (
        hz_edges[None, 2:] - linear_hz[:, None]
    ) / (hz_edges[2:] - hz_edges[1:-1])[None, :]
    matrix = np.maximum(
        np.float32(0.0), np.minimum(lower_slopes, upper_slopes)
    ).astype(np.float32)
    matrix.setflags(write=False)
    return matrix


@lru_cache(maxsize=1)
def _periodic_hann_window() -> np.ndarray:
    positions = np.arange(STFT_WINDOW_SAMPLES, dtype=np.float32)
    window = np.float32(0.5) - np.float32(0.5) * np.cos(
        np.float32(2.0 * np.pi) * positions / np.float32(STFT_WINDOW_SAMPLES)
    )
    window = window.astype(np.float32)
    window.setflags(write=False)
    return window


def yamnet_log_mel_spectrogram(waveform: np.ndarray) -> np.ndarray:
    """Compute YAMNet's 64-bin natural-log magnitude-mel spectrogram."""
    waveform = _validate_waveform(waveform)
    if waveform.size < STFT_WINDOW_SAMPLES:
        raise PretrainedCryError("padded waveform is shorter than one STFT frame")

    frames = np.lib.stride_tricks.sliding_window_view(
        waveform, STFT_WINDOW_SAMPLES
    )[::STFT_HOP_SAMPLES]
    windowed = frames * _periodic_hann_window()[None, :]

    # The official TFLite-compatible STFT centers the 400-sample frame in a
    # 512-sample FFT buffer. Zero-padding position changes phase, not magnitude.
    side_padding = (FFT_LENGTH - STFT_WINDOW_SAMPLES) // 2
    fft_input = np.pad(
        windowed,
        ((0, 0), (side_padding, FFT_LENGTH - STFT_WINDOW_SAMPLES - side_padding)),
    )
    magnitude = np.abs(np.fft.rfft(fft_input, n=FFT_LENGTH, axis=1)).astype(
        np.float32
    )
    mel_spectrogram = magnitude @ yamnet_mel_filterbank()
    return np.log(mel_spectrogram + LOG_OFFSET).astype(np.float32)


def extract_log_mel_patches(waveform: np.ndarray) -> np.ndarray:
    """Return complete-shape YAMNet patches: [patch, 96 frames, 64 bands]."""
    padded = pad_waveform_for_patches(waveform)
    log_mel = yamnet_log_mel_spectrogram(padded)
    starts = range(0, log_mel.shape[0] - PATCH_FRAMES + 1, PATCH_HOP_FRAMES)
    patches = np.stack([
        log_mel[start:start + PATCH_FRAMES]
        for start in starts
    ]).astype(np.float32, copy=False)
    if patches.ndim != 3 or patches.shape[1:] != (PATCH_FRAMES, MEL_BANDS):
        raise PretrainedCryError(
            f"unexpected YAMNet patch dimensions: {patches.shape}"
        )
    return np.ascontiguousarray(patches)


def _tensor_quantization(detail: dict) -> tuple[float, int]:
    parameters = detail.get("quantization_parameters", {})
    scales = np.asarray(parameters.get("scales", []), dtype=np.float32).reshape(-1)
    zero_points = np.asarray(
        parameters.get("zero_points", []), dtype=np.int64
    ).reshape(-1)
    if scales.size == 1 and zero_points.size == 1:
        scale, zero_point = float(scales[0]), int(zero_points[0])
    else:
        scale, zero_point = detail.get("quantization", (0.0, 0))
        scale, zero_point = float(scale), int(zero_point)
    if not np.isfinite(scale) or scale <= 0:
        raise PretrainedCryError("model tensor has invalid quantization scale")
    return scale, zero_point


def quantize_log_mel_patch(patch: np.ndarray, input_detail: dict) -> np.ndarray:
    """Quantize one patch using the model input's scale and zero point."""
    patch = np.asarray(patch, dtype=np.float32)
    if patch.shape != (PATCH_FRAMES, MEL_BANDS):
        raise PretrainedCryError(
            f"patch must have shape (96, 64), got {patch.shape}"
        )
    if not np.isfinite(patch).all():
        raise PretrainedCryError("patch contains non-finite features")
    dtype = np.dtype(input_detail["dtype"])
    shape = tuple(int(value) for value in input_detail["shape"])
    if dtype != np.dtype(np.int8):
        raise PretrainedCryError(f"model input must be INT8, got {dtype}")
    if len(shape) != 4 or shape[1:] != (PATCH_FRAMES, MEL_BANDS, 1):
        raise PretrainedCryError(f"model input has incompatible shape {shape}")
    scale, zero_point = _tensor_quantization(input_detail)
    quantized = np.rint(patch / np.float32(scale) + zero_point)
    limits = np.iinfo(dtype)
    quantized = np.clip(quantized, limits.min, limits.max).astype(dtype)
    return np.ascontiguousarray(quantized.reshape(shape))


def dequantize_logits(output_tensor: np.ndarray, output_detail: dict) -> np.ndarray:
    """Dequantize one 521-class INT8 logits vector."""
    dtype = np.dtype(output_detail["dtype"])
    if dtype != np.dtype(np.int8):
        raise PretrainedCryError(f"model output must be INT8, got {dtype}")
    output = np.asarray(output_tensor)
    if output.size != CLASS_COUNT:
        raise PretrainedCryError(
            f"model output must contain 521 logits, got shape {output.shape}"
        )
    if output.dtype != dtype:
        raise PretrainedCryError(
            f"model returned {output.dtype} output, expected {dtype}"
        )
    scale, zero_point = _tensor_quantization(output_detail)
    return (output.reshape(CLASS_COUNT).astype(np.float32) - zero_point) * scale


def softmax_logits(logits: np.ndarray) -> np.ndarray:
    logits = np.asarray(logits, dtype=np.float32)
    if logits.shape != (CLASS_COUNT,) or not np.isfinite(logits).all():
        raise PretrainedCryError("softmax expects 521 finite logits")
    shifted = logits - np.max(logits)
    exponentials = np.exp(shifted).astype(np.float32)
    return exponentials / np.sum(exponentials, dtype=np.float32)


def cry_score_from_logits(logits: np.ndarray) -> float:
    """Softmax 521 logits, then sum the configured cry classes 19 and 20."""
    probabilities = softmax_logits(logits)
    return float(np.sum(probabilities[list(CRY_CLASS_INDICES)], dtype=np.float32))


def _load_interpreter(model_path: Path):
    model_path = Path(model_path)
    if not model_path.is_file():
        raise PretrainedCryError(f"LiteRT model was not found: {model_path}")
    try:
        try:
            from ai_edge_litert.interpreter import Interpreter
        except ImportError:
            from tflite_runtime.interpreter import Interpreter
        interpreter = Interpreter(model_path=str(model_path))
        interpreter.allocate_tensors()
    except (ImportError, OSError, RuntimeError, ValueError) as error:
        raise PretrainedCryError(f"cannot load LiteRT model: {error}") from error
    return interpreter


def _validate_model_tensors(interpreter) -> tuple[dict, dict]:
    inputs = interpreter.get_input_details()
    outputs = interpreter.get_output_details()
    if len(inputs) != 1 or len(outputs) != 1:
        raise PretrainedCryError("model must expose one input and one output tensor")
    input_detail, output_detail = inputs[0], outputs[0]
    input_shape = tuple(int(value) for value in input_detail["shape"])
    output_shape = tuple(int(value) for value in output_detail["shape"])
    if input_shape != (1, PATCH_FRAMES, MEL_BANDS, 1):
        raise PretrainedCryError(
            f"model input must have shape [1, 96, 64, 1], got {input_shape}"
        )
    if output_shape != (1, CLASS_COUNT):
        raise PretrainedCryError(
            f"model output must have shape [1, 521], got {output_shape}"
        )
    if np.dtype(input_detail["dtype"]) != np.dtype(np.int8):
        raise PretrainedCryError("model input tensor is not INT8")
    if np.dtype(output_detail["dtype"]) != np.dtype(np.int8):
        raise PretrainedCryError("model output tensor is not INT8")
    _tensor_quantization(input_detail)
    _tensor_quantization(output_detail)
    return input_detail, output_detail


def predict_patches(patches: np.ndarray, interpreter) -> dict:
    """Run the quantized model for every log-mel patch and average cry scores."""
    patches = np.asarray(patches, dtype=np.float32)
    if patches.ndim != 3 or patches.shape[1:] != (PATCH_FRAMES, MEL_BANDS):
        raise PretrainedCryError(
            f"patches must have shape [N, 96, 64], got {patches.shape}"
        )
    if patches.shape[0] == 0:
        raise PretrainedCryError("audio did not produce a YAMNet patch")
    input_detail, output_detail = _validate_model_tensors(interpreter)

    scores = []
    for patch in patches:
        quantized = quantize_log_mel_patch(patch, input_detail)
        interpreter.set_tensor(input_detail["index"], quantized)
        interpreter.invoke()
        quantized_logits = interpreter.get_tensor(output_detail["index"])
        logits = dequantize_logits(quantized_logits, output_detail)
        scores.append(cry_score_from_logits(logits))
    return {
        "patch_count": len(scores),
        "patch_cry_scores": scores,
        "cry_score": float(np.mean(scores, dtype=np.float64)),
    }


def predict_wav(wav_path: Path, model_path: Path = DEFAULT_MODEL) -> dict:
    waveform = read_wav_16k_mono(wav_path)
    patches = extract_log_mel_patches(waveform)
    interpreter = _load_interpreter(model_path)
    result = predict_patches(patches, interpreter)
    return {
        "wav_path": str(Path(wav_path)),
        "model_path": str(Path(model_path)),
        "sample_rate": SAMPLE_RATE,
        "patch_shape": [PATCH_FRAMES, MEL_BANDS],
        **result,
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--wav", type=Path, required=True,
                        help="development WAV: mono 16 kHz PCM16")
    parser.add_argument("--model", type=Path, default=DEFAULT_MODEL,
                        help="INT8 LiteRT model (default: %(default)s)")
    args = parser.parse_args(argv)
    try:
        result = predict_wav(args.wav, args.model)
    except (PretrainedCryError, OSError) as error:
        print(f"pretrained cry inference failed: {error}", file=sys.stderr)
        return 2

    print("PRETRAINED YAMNET-DERIVED MODEL - score only, not an accuracy result")
    print(f"wav={result['wav_path']}")
    print(f"model={result['model_path']}")
    print(f"sample_rate={result['sample_rate']} Hz patch_shape={result['patch_shape']}")
    print(f"patches={result['patch_count']}")
    for index, score in enumerate(result["patch_cry_scores"], start=1):
        print(f"patch={index} cry_score={score:.6f}")
    print(f"mean_cry_score={result['cry_score']:.6f}")
    print("No accuracy claim; evaluate only on appropriately separated development data.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
