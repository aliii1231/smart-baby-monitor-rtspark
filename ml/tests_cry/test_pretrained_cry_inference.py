import contextlib
import io
from pathlib import Path
import tempfile
import unittest

import numpy as np
import soundfile as sf

from ml.pretrained_cry_inference import (
    CLASS_COUNT,
    DEFAULT_MODEL,
    MEL_BANDS,
    PATCH_FRAMES,
    PretrainedCryError,
    cry_score_from_logits,
    dequantize_logits,
    extract_log_mel_patches,
    main,
    pad_waveform_for_patches,
    predict_patches,
    quantize_log_mel_patch,
    read_wav_16k_mono,
    softmax_logits,
    yamnet_log_mel_spectrogram,
    yamnet_mel_filterbank,
)


def tensor_detail(name, index, shape, dtype, scale, zero_point):
    return {
        "name": name,
        "index": index,
        "shape": np.asarray(shape, dtype=np.int32),
        "dtype": dtype,
        "quantization": (scale, zero_point),
        "quantization_parameters": {
            "scales": np.asarray([scale], dtype=np.float32),
            "zero_points": np.asarray([zero_point], dtype=np.int32),
        },
    }


class FakeInterpreter:
    def __init__(self, outputs):
        self.inputs = [tensor_detail(
            "log_mel_patch", 0, [1, 96, 64, 1], np.int8, 0.25, 3
        )]
        self.outputs = [tensor_detail(
            "class_logits", 1, [1, 521], np.int8, 0.5, 0
        )]
        self.outputs_to_return = list(outputs)
        self.inputs_seen = []
        self.current_input = None

    def get_input_details(self):
        return self.inputs

    def get_output_details(self):
        return self.outputs

    def set_tensor(self, index, value):
        self.current_input = np.array(value, copy=True)
        self.inputs_seen.append((index, self.current_input))

    def invoke(self):
        pass

    def get_tensor(self, index):
        return self.outputs_to_return.pop(0)


class PretrainedCryInferenceTests(unittest.TestCase):
    def test_mel_filterbank_matches_yamnet_dimensions_and_bounds(self):
        filters = yamnet_mel_filterbank()
        self.assertEqual(filters.shape, (257, MEL_BANDS))
        self.assertEqual(filters.dtype, np.float32)
        self.assertTrue(np.isfinite(filters).all())
        self.assertGreaterEqual(float(filters.min()), 0.0)
        self.assertLessEqual(float(filters.max()), 1.0)
        # Center frequencies rarely land exactly on a 31.25 Hz FFT bin.
        self.assertTrue(np.all(np.max(filters, axis=0) > 0.5))

    def test_zero_waveform_uses_stabilized_natural_log_mel(self):
        waveform = np.zeros(16_000, dtype=np.float32)
        log_mel = yamnet_log_mel_spectrogram(waveform)
        self.assertEqual(log_mel.shape[1], MEL_BANDS)
        np.testing.assert_allclose(log_mel, np.log(0.001), atol=1e-6)

    def test_official_padding_and_patch_shapes(self):
        one_patch_minimum = 15_600
        exact = np.zeros(one_patch_minimum, dtype=np.float32)
        padded_exact = pad_waveform_for_patches(exact)
        self.assertEqual(padded_exact.shape, (one_patch_minimum,))

        one_sample_over = np.zeros(one_patch_minimum + 1, dtype=np.float32)
        padded = pad_waveform_for_patches(one_sample_over)
        self.assertEqual(padded.shape, (23_280,))
        self.assertTrue(np.all(padded[one_sample_over.size:] == 0))

        seconds_two = np.sin(
            2 * np.pi * 440 * np.arange(32_000) / 16_000
        ).astype(np.float32) * 0.1
        patches = extract_log_mel_patches(seconds_two)
        self.assertEqual(patches.shape, (4, PATCH_FRAMES, MEL_BANDS))
        self.assertEqual(patches.dtype, np.float32)
        self.assertTrue(np.isfinite(patches).all())

    def test_pcm16_wav_is_scaled_by_32768_and_invalid_formats_rejected(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            pcm = np.zeros(16_000, dtype=np.int16)
            pcm[0] = -32768
            pcm[1] = 16384
            valid = root / "valid.wav"
            sf.write(valid, pcm, 16_000, format="WAV", subtype="PCM_16")
            waveform = read_wav_16k_mono(valid)
            self.assertEqual(waveform[0], -1.0)
            self.assertEqual(waveform[1], 0.5)

            wrong_rate = root / "wrong_rate.wav"
            sf.write(wrong_rate, np.zeros(8_000, dtype=np.int16), 8_000,
                     format="WAV", subtype="PCM_16")
            with self.assertRaisesRegex(PretrainedCryError, "16 kHz"):
                read_wav_16k_mono(wrong_rate)

            stereo = root / "stereo.wav"
            sf.write(stereo, np.zeros((16_000, 2), dtype=np.int16), 16_000,
                     format="WAV", subtype="PCM_16")
            with self.assertRaisesRegex(PretrainedCryError, "mono"):
                read_wav_16k_mono(stereo)

    def test_input_quantization_uses_model_scale_zero_point_and_int8_bounds(self):
        detail = tensor_detail(
            "features", 0, [1, 96, 64, 1], np.int8, 0.25, 3
        )
        patch = np.full((96, 64), -40.0, dtype=np.float32)
        patch[0, 0] = 0.25
        patch[0, 1] = 40.0
        result = quantize_log_mel_patch(patch, detail)
        self.assertEqual(result.shape, (1, 96, 64, 1))
        self.assertEqual(result.dtype, np.int8)
        self.assertEqual(int(result[0, 0, 0, 0]), 4)
        self.assertEqual(int(result[0, 0, 1, 0]), 127)
        self.assertEqual(int(result[0, 0, 2, 0]), -128)

    def test_output_dequantization_softmax_and_cry_class_sum(self):
        detail = tensor_detail(
            "logits", 1, [1, CLASS_COUNT], np.int8, 0.5, 0
        )
        quantized = np.zeros((1, CLASS_COUNT), dtype=np.int8)
        quantized[0, 19] = 2  # logit 1.0
        quantized[0, 20] = 4  # logit 2.0
        logits = dequantize_logits(quantized, detail)
        self.assertEqual(logits.shape, (CLASS_COUNT,))
        self.assertEqual(logits[19], 1.0)
        self.assertEqual(logits[20], 2.0)

        probabilities = softmax_logits(logits)
        self.assertAlmostEqual(float(probabilities.sum()), 1.0, places=6)
        expected = (np.exp(1.0) + np.exp(2.0)) / (
            CLASS_COUNT - 2 + np.exp(1.0) + np.exp(2.0)
        )
        self.assertAlmostEqual(cry_score_from_logits(logits), expected, places=6)

    def test_predict_patches_passes_int8_tensor_and_averages_patch_scores(self):
        first = np.zeros((1, CLASS_COUNT), dtype=np.int8)
        first[0, 19] = 4
        second = np.zeros((1, CLASS_COUNT), dtype=np.int8)
        second[0, 20] = 4
        interpreter = FakeInterpreter([first, second])
        patches = np.zeros((2, PATCH_FRAMES, MEL_BANDS), dtype=np.float32)

        result = predict_patches(patches, interpreter)

        self.assertEqual(result["patch_count"], 2)
        self.assertEqual(len(result["patch_cry_scores"]), 2)
        self.assertAlmostEqual(
            result["cry_score"], np.mean(result["patch_cry_scores"]), places=7
        )
        self.assertEqual(len(interpreter.inputs_seen), 2)
        for index, tensor in interpreter.inputs_seen:
            self.assertEqual(index, 0)
            self.assertEqual(tensor.shape, (1, 96, 64, 1))
            self.assertEqual(tensor.dtype, np.int8)

    def test_actual_litert_cli_runs_on_synthetic_wav(self):
        if not DEFAULT_MODEL.is_file():
            self.skipTest("pretrained model is not present")
        time = np.arange(32_000, dtype=np.float32) / 16_000.0
        waveform = (0.1 * np.sin(2 * np.pi * 440 * time)).astype(np.float32)
        with tempfile.TemporaryDirectory() as directory:
            wav_path = Path(directory) / "synthetic.wav"
            sf.write(wav_path, waveform, 16_000,
                     format="WAV", subtype="PCM_16")
            output = io.StringIO()
            with contextlib.redirect_stdout(output):
                status = main(["--wav", str(wav_path), "--model", str(DEFAULT_MODEL)])

        self.assertEqual(status, 0)
        self.assertIn("patches=4", output.getvalue())
        self.assertIn("mean_cry_score=", output.getvalue())
        score = float(output.getvalue().split("mean_cry_score=")[1].splitlines()[0])
        self.assertGreaterEqual(score, 0.0)
        self.assertLessEqual(score, 1.0)
        self.assertIn("not an accuracy result", output.getvalue())


if __name__ == "__main__":
    unittest.main()
