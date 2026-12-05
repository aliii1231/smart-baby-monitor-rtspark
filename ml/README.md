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
`event_confirmation.py` handles consecutive windows, and `benchmark_cnn.py`
measures PC latency. Preprocessing reuses the unchanged Step 1 `pipeline.py`.

Artifacts, predictions, logs, checkpoints and SHA-256 manifests stay under
ignored `data/ml/step2a/`. No raw datasets, environments or model binaries are
tracked. The replay command reloads normalization, model and threshold and
requires exact agreement with saved validation scores. Keep backend inference
as default; resource estimates do not establish STM32 feasibility. AP3216C
debugging and RW007 connectivity remain unresolved.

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
