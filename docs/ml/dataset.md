# ESC-50 cry-versus-noncry experiment

## Step 2A boundary

Step 2A preserves the effective Step 1 splits, both fold-4 source exclusions,
all 49 noncry classes, clean-window silence filtering and preprocessing.
Only folds 1-3 audio enter training; only fold 4 enters validation/model and
threshold selection. Fold 5 audio is not loaded or transformed in Step 2A.
Metadata may be checked against the existing audit without opening held-out
audio. The historical Step 1 counts below are not a new held-out evaluation.

Training-only gain/noise augmentation follows the frozen
[Step 2A protocol](step2a-plan.md). Normalization uses clean retained training
frames exclusively. No peak normalization; no augmentation of validation.
Board recordings and the independent hardware test set are not evaluated in
Step 2A. Fold 5 remains reserved for a separately approved final evaluation
after model, preprocessing, threshold and event-rule decisions are frozen.

Step 2A completed its fixed three-seed development experiment; full results and
all 49 confuser counts are in [step2a-results.md](step2a-results.md). Selected
seed 2026 used only the same effective fold-4 data for selection. No independent
hardware test set or held-out audio was accessed. Final verification passed for commit; no Step 2B.

## Sources and licence

Source: Karol J. Piczak, [ESC-50 repository](https://github.com/karoldvl/ESC-50),
including its README, `meta/esc50.csv`, and per-recording attributions in
[LICENSE](https://github.com/karoldvl/ESC-50/blob/master/LICENSE).
Citation: K. J. Piczak, *ESC: Dataset for Environmental Sound Classification*,
ACM Multimedia 2015, [DOI 10.1145/2733373.2806390](https://doi.org/10.1145/2733373.2806390).
The local README specifies CC BY-NC 3.0 for the full dataset; the ESC-10 subset
uses CC BY. This experiment uses the full dataset, including non-ESC-10 clips.
Preserve the source attributions and noncommercial restriction when using it.
No dataset audio is redistributed in this repository.

ESC-50 has 2000 mono 44.1 kHz, 5-second clips: 40 per class, 8 per class per
fold. Target 20 (`crying_baby`) is positive; **all other 49 classes** are negative.
Original clip balance is 40 cry / 1960 noncry (1:49). Each full clip provides
9 windows, so before filtering each class has 216 training windows and 72
windows per validation/test fold. These windows are correlated and inherit
the clip label; a cry-labeled clip may include windows without audible crying.

## Fixed split and discovered source overlap

Train = folds 1-3, validation = fold 4, held out = fold 5. Split clips before
windowing; every window and any future augmentation remains with its source.
The dataset intends to keep excerpts of a source recording in one fold. This
reduces leakage from shared background sound or recording conditions. The
local metadata nevertheless contains these cross-split source IDs:

| Source ID | Fold 4 | Fold 5 |
|---|---|---|
| 209698 | 4-209698-A-37.wav (clock_alarm) | 5-209698-A-38.wav (clock_tick) |
| 234879 | 4-234879-A-6.wav (hen) | 5-234879-A-1.wav, 5-234879-B-1.wav (rooster) |

The user approved excluding both affected **fold-4 clips** from validation and
threshold selection. Fold 5 is preserved intact. Original metadata counts and
effective counts are both reported. Effective train/validation/test source-set
intersections must all be empty. WAV SHA-256 and decoded PCM SHA-256 (including
sample rate and shape) detect exact duplicates; these cannot detect every
near-duplicate or differently cropped source recording.

Fold 5 is used in Step 1 only for the requested metadata, hash and window-count
audit. Its predictions and performance are unavailable to training, model
choice and threshold selection. All settings are fixed before that audit.

## Preprocessing and exclusions

Read PCM as full-scale floats, average channels if needed, resample to 16 kHz
with SciPy polyphase filtering (default Kaiser window, beta=5), then take
16000-sample windows at 8000-sample hops. Remove each window's mean.
No peak normalization. A full window is silent if its DC-removed RMS is
**strictly below 0.0001 full scale**, approximately -80 dBFS or 3.28 PCM16 counts.
This predetermined threshold removes near-silence, not the measured board
quiet-room floor of about 20-27 RMS counts.

Keep every complete window on the hop grid. If the ending is off-grid, count
one incomplete candidate as `padded` and drop it without zero-padding. An exact
5-second recording has nine complete candidates and no partial candidate.
Shorter-than-one-second clips have one dropped incomplete candidate.

Log-mel settings: 512-point FFT, periodic Hann of length 400 centered within
the FFT frame, 160-sample hop, no signal centering/padding, 40 triangular HTK
mel bands from 80 to 7600 Hz, no filter-area normalization. Power is squared
FFT magnitude; log power is 10*log10(max(power, 1e-10)), reference 1, no relative
top-dB clipping. Each window gives 40 x 97 features. Per-band mean/std are
fit on training frames only, saved for Step 2. The MFCC baseline uses raw
log-mel powers then standardizes its 40 summary features on training only.

## Reports and limitations

`step1/counts.csv` reports all 250 fold/class combinations with clips, candidate
windows, retained windows, silent drops, incomplete drops and source exclusions.
`step1/audit.json` records original/effective overlaps, hashes of the metadata,
duplicate groups and fold totals. `step1/validation.json` and
`step1/confusers.csv` report fold-4 metrics and false positives for every negative
class. Matrix rows are truth and columns predictions, ordered [noncry, cry].
False-positive rate = FP/(FP+TN); precision = TP/(TP+FP).

Balanced class weights are computed from retained training labels; validation
keeps its natural class imbalance. Silence drops can alter that imbalance,
so metrics explicitly apply to retained windows. Threshold selection and
reporting share fold 4; only the later locked fold-5 evaluation is held out.

The local dataset README warns of class-dependent preprocessing/bandlimiting.
ESC-50 is small, with only 24 positive training clips and 8 validation clips;
overlapping windows do not increase the independent recording count. Board
microphone/room differences and phone playback need a separate evaluation.
The board clips in ignored `data/audio/` are reserved for Step 2 and are not
used for Step 1 training or threshold selection. This is an educational sound
classifier with no medical or certified safety-monitoring claim.
