# Step 2A protocol (recorded before training)

Approved scope: PC CNN training and fold-4 validation only. Starting checkpoint
`da70cd3`, branch `feature/ml-pipeline`, clean worktree. Preserve Step 1 and its
environment. Separate Python 3.14.0 `.venv-cnn`; verify PyTorch installation,
imports, forward/backward passes and pip check before implementation. Stop on
compatibility or required-test failure. No commit or push until review.

## Data and preprocessing

Read ESC-50 in place through `ESC50_ROOT`. Train folds 1-3 (9850 retained
windows: 214 positive, 9636 negative, all 49 negative classes); validation fold 4
(3336 windows: 68 positive, 3268 negative, 398 clips). Preserve source exclusions
209698 and 234879 from fold 4. Fold 5 audio must not be opened, transformed or
scored. No independent hardware test-set access. Step 1 remains unchanged.

Reuse `ml/pipeline.py`: mono 16 kHz, 16000-sample windows, hop 8000, DC removal,
no peak normalization, silence RMS strictly below 0.0001 discarded, incomplete
windows discarded. Periodic Hann length 400, FFT 512, hop 160, no centering,
40 HTK mel bands 80-7600 Hz, power floor 1e-10, 10*log10. Input shape 40 x 97.
Fit per-band normalization only on clean retained training frames, then freeze.

## Architecture and training

Four biased 3x3 stride-2 padding-1 convolutions, each followed by ReLU:

| Layer | Output excluding batch | Parameters |
|---|---|---:|
| Input | 1 x 40 x 97 | 0 |
| Conv 1 to 8 | 8 x 20 x 49 | 80 |
| Conv 8 to 16 | 16 x 10 x 25 | 1168 |
| Conv 16 to 24 | 24 x 5 x 13 | 3480 |
| Conv 24 to 32 | 32 x 3 x 7 | 6944 |
| Global mean, dropout 0.2, linear 32 to 1 | 1 logit | 33 |

Total 11705 trainable parameters. Seeds 42, 137, 2026. CPU, two PyTorch
threads, one BLAS thread, deterministic algorithms, loader workers 0, batch 64.
AdamW learning rate 0.001, weight decay 0.0001, gradient norm clip 1,
BCEWithLogitsLoss positive weight 9636/214, no oversampling. Maximum 100 epochs.
Checkpoint highest validation average precision (ties earliest). Early stopping
after 12 epochs without improvement of at least 0.0001 over the patience
reference. No scheduler, architecture search or extra experiments.

Training augmentation: 25% unchanged; otherwise uniform gain -6 to +6 dB,
with independent 50% probability of additive zero-mean Gaussian noise with RMS
uniformly 20-27 PCM16 counts (divide by 32768). Clamp to PCM full scale, count
saturation, remove DC again. Quiet RMS 20-27 is user-measured; white-noise
spectrum and gain range are approximations, not a microphone calibration.
Validation is never augmented; window retention uses clean originals.

## Selection and reporting

For each best checkpoint choose threshold maximizing fold-4 window F1; ties
choose the higher threshold. Predictions use >=. Select seed by F1 descending,
FPR ascending, recall descending, then seed ascending. Report all three seeds,
mean and sample standard deviation, confusion matrices, precision, recall, F1,
FPR, average precision and all 49 confuser counts. Compare identical retained
fold-4 windows with the saved Step 1 baseline, without refitting it.

Event rule: three positive windows whose starts differ by exactly 8000 samples;
reset on a negative, missing/discarded window or recording boundary. Emit once
per positive run. Clip positive means at least one event. Include clips with
zero retained windows as no event; report coverage. Three overlapping windows
span two seconds. Clip labels cannot establish true within-clip event timing.

Run all 11 existing tests and independent-fixture new tests before smoke training.
Smoke training uses folds 1-3 only and checks finite loss/gradients, shape and
checkpoint saving; discard smoke weights before formal training. Stop on failure.
Poor formal results are reported without additional tuning.

## Assessment and boundaries

Benchmark batch 1 on CPU with fixed thread counts: 100 warmups, 1000 measured
iterations, median and p95 for model-only and preprocessing plus inference.
Compare against the 500 ms hop; PC latency does not predict STM32 latency.
Save selected checkpoint, normalization, threshold, configuration, seed and
SHA-256 hashes under ignored `data/ml/step2a/`; verify reloaded scores.

Estimated CNN cost: 728384 MACs/window; float32 weights 46820 bytes, int8 weight
payload 11705 bytes plus scales/biases. Adjacent activation peak approximately
47360 float32 bytes (11840 int8). PCM window 32000 bytes; log-mel 15520 float32
bytes; preprocessing needs 97 real 512-point FFTs and about 997160 dense mel
MACs, plus scratch. These are estimates, not a working MCU allocation.
Backend inference remains default. No fold-5 evaluation, Step 2B, board upload,
hardware classifier evaluation, firmware edits, merge, commit or push.
AP3216C debugging and RW007 proof of concept remain unresolved.
