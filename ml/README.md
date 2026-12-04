# Phase 4, Step 1: PC data pipeline and baseline

Tested with **CPython 3.14.0 (Windows x64)**. `requirements.txt` is the actual
`pip freeze` output from `.venv-ml`, including transitive dependencies. Step 2
(CNN, augmentation, three seeds, event rule, board evaluation, final fold-5
evaluation and deployment estimates) requires separate approval.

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
