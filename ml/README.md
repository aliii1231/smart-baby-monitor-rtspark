# Phase 4: PC classifier experiments

## Phase 4 Step 2A: isolated CNN experiment

Step 2A is approved for training on folds 1-3 and validation on fold 4 only.
The fixed three-seed run is complete and reviewed for commit: selected seed 2026,
epoch 31, threshold 0.2567673921585083. Window F1 is 57.1429%; confirmed-clip
precision/recall/F1 are 75% on fold 4. These are development results, not
independent hardware verification. No further experiments are authorized here.
Fold 5 stays sealed, including audio loading and feature extraction. Do not run
the Step 1 audit command as part of Step 2A: its historical audit reads fold 5.
Independent hardware evaluation and Step 2B require separate approval.

Use the separate `.venv-cnn`; preserve `.venv-ml` and `requirements.txt`.
Verified compatibility: Python 3.14.0 x64 and PyTorch 2.15.0+cpu on Windows.
`requirements-cnn.txt` is actual installed `pip freeze`, including transitive
dependencies. No CUDA, torchvision or torchaudio is needed.

Reproduction also requires the original ESC-50 dataset and the preserved Step 1
`data/ml/step1/baseline.json` and `validation_predictions.csv`. These ignored
artifacts supply the unchanged baseline comparison and normalization cross-check;
the CNN command does not recreate them. Retain them locally. Do not rerun the
Step 1 all-fold audit under Step 2A authorization. With these prerequisites, the
committed model/training source and pinned dependencies regenerate the CNN
checkpoints and metrics; cross-machine bitwise identity is not guaranteed.

```powershell
py -3.14 -m venv .venv-cnn
.\.venv-cnn\Scripts\python.exe -m pip install -r ml/requirements-cnn.txt
.\.venv-cnn\Scripts\python.exe -m pip check
.\.venv-ml\Scripts\python.exe -m unittest discover -s ml/tests -v
.\.venv-cnn\Scripts\python.exe -m unittest discover -s ml/tests -v
.\.venv-cnn\Scripts\python.exe -m unittest discover -s ml/tests_cnn -v
$env:ESC50_ROOT = Read-Host 'Path to ESC-50 root containing audio and meta'
.\.venv-cnn\Scripts\python.exe -m ml.train_cnn --smoke
.\.venv-cnn\Scripts\python.exe -m ml.train_cnn
.\.venv-cnn\Scripts\python.exe -m ml.evaluate_cnn
.\.venv-cnn\Scripts\python.exe -m ml.benchmark_cnn
```

Stop on a failed required check; do not train through a failure. Formal training
refuses to overwrite seed checkpoints. Reproduction must use a fresh ignored
output directory (pass `--output` to smoke and training, `--artifacts` to replay);
the benchmark command targets the default `data/ml/step2a/` directory. Do not
repeat or tune the experiment without review. The fixed configuration is
`configs/cnn_step2a.json`; protocol and results are in
[step2a-plan.md](../docs/ml/step2a-plan.md) and
[step2a-results.md](../docs/ml/step2a-results.md).

Modules: `cnn_model.py` defines the 11705-parameter model, `cnn_data.py` enforces
fold boundaries and training-only augmentation, `train_cnn.py` runs the fixed
seeds, `evaluate_cnn.py` reports fold-4 metrics and replays saved artifacts,
`event_confirmation.py` provides both the active adjacent-pair rule and the
named historical three-consecutive rule, and `benchmark_cnn.py` measures PC
latency. Preprocessing reuses the unchanged Step 1 `pipeline.py`.

Artifacts, predictions, logs, checkpoints and SHA-256 manifests stay under
ignored `data/ml/step2a/`. No raw datasets, environments or model binaries are
tracked. The replay command reloads normalization, model and threshold and
requires exact agreement with saved validation scores. Keep backend inference
as default; resource estimates do not establish STM32 feasibility. The
AP3216C dark-box issue remains unresolved. RW007 association, DHCP/IP
connectivity and one TCP echo are hardware-verified; reconnect, long-duration
stability, TLS and application networking remain unverified.

## Phase 6B.4: offline board-recording evaluator

`evaluate_board_cnn.py` is a separate evaluation-only command; it does not
change `evaluate_cnn.py`, train, tune a threshold, or save model weights. It
accepts only a JSON manifest with `"version": 1`, `"locked": true`, and at
least 20 `cry` plus 20 `non_cry` samples. Each sample has a unique `id`, a
WAV `file` path relative to the manifest directory, and the lowercase or
uppercase SHA-256 of that file:

```json
{
  "version": 1,
  "locked": true,
  "samples": [
    {
      "id": "cry_001",
      "label": "cry",
      "file": "recordings/cry_001.wav",
      "sha256": "<64 hexadecimal characters>"
    },
    {
      "id": "non_cry_001",
      "label": "non_cry",
      "file": "recordings/non_cry_001.wav",
      "sha256": "<64 hexadecimal characters>"
    }
  ]
}
```

The excerpt is illustrative; a runnable locked manifest needs at least 20
entries for each label. Review and lock labels before scoring. The evaluator
checks unique IDs and paths, file hashes, duplicate decoded PCM, local relative
paths, and WAV format: mono, 16 kHz, PCM16, exactly 32,000 samples (two seconds).
Each recording yields three one-second windows at 0, 8,000 and 16,000 samples.
Per-window DC removal, silence rejection, log-mel extraction and the saved
training normalization remain unchanged. The frozen seed-2026, epoch-31
checkpoint, saved normalization, selection metadata, preprocessing
configuration, their pinned SHA-256 values, and threshold
`0.2567673921585083` are checked before inference. A clip event requires three
consecutive positive windows; a silent/missing window resets the rule and no
partial window is padded. The JSON report includes each window score/decision,
each recording event decision, and window- and clip-level confusion matrices,
precision and recall. It contains no PCM audio.

The fold-4 replay and locked-board evaluator retain this historical
three-consecutive protocol so their saved results remain reproducible. The
active practice inference rule below is separate and does not rewrite those
evaluation results.

Example from the repository root in PowerShell, after preparing the local
manifest and recordings:

```powershell
Get-FileHash .\data\ml\board_eval\recordings\cry_001.wav -Algorithm SHA256
.\.venv-cnn\Scripts\python.exe -m ml.evaluate_board_cnn `
  --manifest data\ml\board_eval\locked_manifest.json `
  --artifacts data\ml\step2a `
  --output data\ml\board_eval\report.json
```

The report path must not already exist. The tool verifies exact duplicate PCM,
but cannot establish that recordings are genuinely unseen or from independent
sources; confirm provenance and quality manually before locking the manifest.
This evaluator has only been tested with synthetic fixtures. Do not run it on
the independent set until the required unique recordings are collected and
reviewed. ESC-50 fold 5 remains sealed.
For collection, source licensing, provenance, leakage checks and manifest
locking, follow the [Phase 6B.5 board-audio collection guide](../docs/ml/phase6b5-board-audio-collection.md).

### Single-recording practice prediction (not evaluation)

Use the separate practice-only command for one local WAV. It validates exact
two-second mono 16 kHz PCM16 input, uses the frozen seed-2026/epoch-31 model,
normalization and threshold, and prints three window scores. Cry is confirmed
when window 1 and 2 or window 2 and 3 both meet the unchanged threshold
(`0.2567673921585083`). A missing, silent or discarded window cannot be skipped
to form a pair; windows must remain 8,000 samples apart in the same recording.
Three-window segmentation, silence filtering and CNN preprocessing are
unchanged. It does not read or write the locked independent manifest or save a
report. Output is marked
`INFORMAL PRACTICE ONLY`; it is not independent evaluation evidence.

```powershell
.\.venv-cnn\Scripts\python.exe -m ml.predict_board_practice `
  --wav data\audio\practice_cry_001_20261208_221450.wav `
  --artifacts data\ml\step2a
```

Keep practice recordings outside `data\ml\board_eval\locked_manifest.json`.

### Development result to backend (score only)

To store a practice result and make it visible in the Android dashboard, run
the backend first, then use the same saved two-second RT-Spark WAV with:

```powershell
.\.venv-cnn\Scripts\python.exe -m ml.run_board_cry_pipeline `
  --wav data\audio\practice_cry_001_20261208_221450.wav `
  --backend-url http://127.0.0.1:8000 `
  --device-id rtspark-01 `
  --artifacts data\ml\step2a
```

The runner verifies the existing frozen artifact set, applies its unchanged
preprocessing, normalization, threshold and adjacent-two-of-three practice
confirmation rule, then sends only the scores and metadata to
`POST /development/cry-results`. The displayed aggregate `score` is the
maximum probability among accepted windows. The backend stores the audio hash
and model version but not audio. Results are marked development-only;
production cry alerts stay disabled. The 201 response is returned only after
the SQLite transaction commits. Missing/invalid files, frozen artifact errors,
inference failures and backend failures exit nonzero without storing a result.

### Five-window practice experiment (exploratory only)

The separate `analyze_five_window_practice.py` command reads only
`practice_*.wav` files directly under `data/audio/`; it rejects paths outside
that directory and validates mono 16 kHz PCM16 two-second WAVs. It uses the
same frozen seed-2026/epoch-31 artifacts, saved normalization, threshold,
per-window DC removal, silence rule and log-mel preprocessing. The five
one-second windows start at samples 0, 4,000, 8,000, 12,000 and 16,000. It
reports every probability alongside the unchanged baseline decision from
starts 0, 8,000 and 16,000, plus exploratory `at_least_3_of_5`,
`at_least_4_of_5`, `all_5` and `3_consecutive_of_5` decisions.

```powershell
.\.venv-cnn\Scripts\python.exe -m ml.analyze_five_window_practice `
  --artifacts data\ml\step2a
```

These candidate rules are comparisons only, not a replacement protocol. The
current practice set is too small to choose or tune a rule; overlapping
windows are correlated, and a more permissive rule can increase false alarms.
Output is labeled `INFORMAL PRACTICE ONLY`, is not added to the locked manifest,
and does not report evaluation metrics. The command does not read ESC-50 data.

### Phase 6B.6 collection tracker (no evaluation)

The local tracker is created at
`data/ml/board_eval/collection_tracker.csv`; `data/` is Git-ignored. It starts
with 20 cry and 20 non-cry slots and records filename, original source ID, URL,
creator, license, label, audio quality and uniqueness status. The validator
requires locally stored mono 16 kHz PCM16 WAVs with exactly 32,000 samples,
complete provenance and at least 20 approved unique samples per class. It
rejects duplicate source IDs, duplicate decoded PCM, missing files, invalid
labels, and practice-named samples. It does not fetch audio or run inference.

```powershell
.\.venv-cnn\Scripts\python.exe -m ml.board_audio_collection --init
git check-ignore -v data\ml\board_eval\collection_tracker.csv
.\.venv-cnn\Scripts\python.exe -m ml.board_audio_collection --validate
```

`--validate` is expected to fail while the blank tracker is being populated.
For source screening, manual capture, quality review and provenance details,
follow the [Phase 6B.6 collection tracker guide](../docs/ml/phase6b6-collection-tracker.md)
and the [Phase 6B.5 collection protocol](../docs/ml/phase6b5-board-audio-collection.md).
Do not use practice recordings, create a locked manifest, or run the final
evaluator as part of collection preparation.

## Preserved Step 1 commands and evidence

Tested with **CPython 3.14.0 (Windows x64)**. `requirements.txt` is the actual
`pip freeze` output from `.venv-ml`, including transitive dependencies. The
commands below document Step 1; do not rerun its full dataset audit in Step 2A.
Board evaluation and final fold-5 evaluation still require separate approval.

From the repository root in PowerShell:

```powershell
py -3.14 -m venv .venv-ml
.\.venv-ml\Scripts\python.exe -m pip install -r ml/requirements.txt
.\.venv-ml\Scripts\python.exe -m pip check
$env:ESC50_ROOT = Read-Host 'Path to the ESC-50 root containing audio and meta'
.\.venv-ml\Scripts\python.exe -m unittest discover -s ml/tests -v
.\.venv-ml\Scripts\python.exe -m ml.step1 --audit-only
.\.venv-ml\Scripts\python.exe -m ml.step1
```

`--esc50-root` can override the environment variable. The setting is local to
the shell; neither the dataset nor a personal path is stored in tracked files.
The existing dataset is read in place. `.venv-ml/` and `data/` are git-ignored.
Do not commit model artifacts or recordings. The baseline JSON and detailed
validation predictions go to `data/ml/step1/`; aggregate reports go to
`docs/ml/step1/`. Commands do not upload to or communicate with the board.

`pipeline.py` contains deterministic resampling, windowing, silence filtering,
mel filtering and MFCC statistics. `step1.py` audits metadata, hashes and counts,
trains logistic regression and selects the threshold using fold 4 only.
The dataset protocol, licensing and known exclusions are in
[dataset.md](../docs/ml/dataset.md).

The two approved fold-4 source exclusions are explicit constants; new source
overlap or cross-split duplicate PCM stops training. `--audit-only` reports
problems without fitting a model. The pipeline audits fold-5 audio only for
hashes, window counts and the predetermined silence rule; it computes no
fold-5 log-mel features, predictions, scores or metrics.

The fixed baseline uses 20 conventional MFCC coefficients (DCT-II, orthonormal)
from log-mel powers, each summarized by its mean and population standard
deviation over time: 40 features. `StandardScaler` is fit on training summaries
only. Logistic regression uses C=1, balanced class weights, LBFGS, max_iter=2000
and seed 42; convergence warnings fail the run. No hyperparameter search is
performed. Separately, per-mel mean/std are fit over training frames and saved
for normalized log-mel inputs in Step 2. No peak normalization is applied.

Threshold selection maximizes fold-4 window F1 over the observed probability
thresholds; ties choose the higher threshold. Prediction uses score >= threshold.
The same fold selects the threshold and reports validation performance, so these
are development results, not an independent estimate. Missing data or invalid
metadata causes a failure rather than an invented score. Silence-filtered
windows are excluded from these metrics; no deployment silence gate is claimed.

Unit-test expected values use explicit window indices, analytic RMS of an
alternating signal, known source sets and elementary mean/variance calculations.
Tests cover boundaries, short clips, rejected tails, DC-only silence, threshold
equality, resampling, log-mel shape/floor, training-only normalization, source
leakage and the approved exclusion.

## Standalone pretrained cry-model inference

`ml/pretrained_cry_inference.py` runs the separate pretrained
`models/pretrained_cry/model.tflite` model for development WAVs. It follows the
YAMNet frontend: 16 kHz mono audio, periodic Hann STFT (400-sample window,
160-sample hop, 512-point FFT), 64 HTK mel bands from 125 to 7500 Hz, natural
log of magnitude-mel values after adding 0.001 (`ln(mel + 0.001)`), and
96-frame patches at a 48-frame hop.
Short audio is zero-padded to the model's patch boundaries. PCM16 samples are
scaled by 32768. Each patch is quantized with the input tensor's own scale and
zero point; INT8 output logits are dequantized, softmaxed, and class
probabilities 19 and 20 are summed. The displayed score is the mean across
patches.

Input must already be a mono 16 kHz PCM16 WAV. The script does not resample or
mix channels. Run from the repository root:

The LiteRT environment was verified with CPython 3.14.0 on Windows. Create it
and install the pinned dependencies with:

```powershell
py -3.14 -m venv .venv-cry
.\.venv-cry\Scripts\python.exe -m pip install -r ml/requirements-cry.txt
```

The model weights are intentionally not stored in Git. Obtain the MIT-licensed
`model.tflite` from the linked model card and place it at
`models/pretrained_cry/model.tflite` before running inference. The `models/`
directory is ignored by Git.

```powershell
.\.venv-cry\Scripts\python.exe -m ml.pretrained_cry_inference --wav path\to\development.wav
```

The isolated tests, including an actual LiteRT invocation on generated synthetic
audio, run with:

```powershell
.\.venv-cry\Scripts\python.exe -m unittest ml.tests_cry.test_pretrained_cry_inference -v
```

This module does not use the project CNN or event-confirmation rule and its
score alone is not evidence of cry-detection accuracy. Frontend references:
[YAMNet README](https://github.com/tensorflow/models/blob/master/research/audioset/yamnet/README.md),
[features.py](https://github.com/tensorflow/models/blob/master/research/audioset/yamnet/features.py),
[params.py](https://github.com/tensorflow/models/blob/master/research/audioset/yamnet/params.py),
and [YAMNet inference.py](https://github.com/tensorflow/models/blob/master/research/audioset/yamnet/inference.py).

### Development evaluation for the pretrained model

`ml/evaluate_pretrained_cry.py` evaluates the standalone model on ESC-50 folds
1–3 only. It checks the output contract on synthetic audio first, uses folds
1–2 to select among thresholds 0.047, 0.05, 0.10 and 0.50, then freezes that
choice before preparing fold 3. Fold-3 files whose metadata source IDs occur in
folds 1–2 are excluded before those WAVs are opened. The evaluator saves a
per-file score CSV and summary JSON under a new timestamped directory; it
refuses to overwrite an existing result directory.

The [model card](https://huggingface.co/chayuto/yamnet-cry-distill-int8)
specifies 521 raw INT8 logits and a cry score formed by summing softmax
probabilities for classes 19 and 20. Its reported operating-point references
vary between about 0.047 and about 0.10, so these are evaluation candidates,
not assumed deployment thresholds.

The development command is:

```powershell
$env:ESC50_ROOT = Read-Host 'Path to ESC-50 root containing audio and meta'
.\.venv-cry\Scripts\python.exe -m ml.evaluate_pretrained_cry --esc50-root "$env:ESC50_ROOT"
```

The evaluator uses `.venv-cnn` only to run `scipy.signal.resample_poly` for the
source WAV conversion to mono 16 kHz PCM16; it uses the existing standalone
inference frontend and LiteRT model for scoring. Pass `--resampler-python` if
the SciPy-enabled interpreter is installed elsewhere. ESC-50 is CC BY-NC 3.0 at
the dataset level; individual clip credits and terms are in its source LICENSE.
The report includes attribution and does not copy WAVs.

Folds 1–2 results are exploratory threshold-selection results. Fold 3 is held
out by source ID from this threshold-selection set, but possible overlap with
AudioSet or private capture sources used by the pretrained model is not
verified. Fold 3 therefore is not a strict independent accuracy estimate.
This run does not evaluate the RT-Spark microphone path or change the active
event-confirmation rule.
