# Project handoff

## Repository snapshot before the documentation commit

- Current branch: `feature/ml-pipeline`.
- Latest implementation commit: `51b4a71` (`51b4a71d27f7d94be5b96f1b77e66a743010b5c6`),
  `feat(ml): add ESC-50 data pipeline and MFCC baseline`.
- Upstream: `origin/feature/ml-pipeline`; at the pre-commit check, 0 ahead / 0 behind.
- **feature/ml-pipeline has been successfully pushed to GitHub.** A read-only
  `git ls-remote --exit-code origin refs/heads/feature/ml-pipeline` returned the
  same full commit ID. The local remote-tracking reflog also records `update by push`.
- Working directory: repository root. The worktree was clean before the initial
  handoff draft, with no unmerged entries. The approved documentation commit
  contains only this file and `docs/PROGRESS.md`.
- Final documentation review approved on 2026-12-05, including commit and push
  to `origin/feature/ml-pipeline`. Tests cited below are existing recorded
  results; no implementation changes, model training, fold-5 evaluation or
  board upload are part of this task.

## Project rules and hardware status

Read [AGENTS.md](../AGENTS.md), [project instructions](../.github/copilot-instructions.md),
[hardware facts](hardware-facts.md) and [progress](PROGRESS.md) before further work.
Target: STM32F407ZGT6, PlatformIO STM32Cube HAL, FreeRTOS middleware. Hardware
facts are the sole pin/bus/address source. Wi-Fi is assumed RW007 over SPI2,
sharing the bus with flash; its identity and transport still require a proof of
concept. The onboard microphone uses ES8388 over I2S3/I2S3ext and shared I2C2 control.

User-verified hardware work includes Stage 1 bring-up, Stage 2 FreeRTOS, AHT21,
ICM-20608-G, and audio Stages A/B. Audio Stage A reported ES8388 READY,
50/50 DMA callbacks per second, zero overruns and Fs=16000.600 Hz. Stage B saved
32000-byte PCM clips for clap, quiet-room, speech, music and cry-phone; quiet
per-second RMS was about 20-27 counts. These confirmations establish capture
and feature operation; independent classifier performance remains untested.
AP3216C's unresolved dark-box glitch is listed below.

## Phase 4 Step 1 complete

Implementation commit: **51b4a71**. PC environment: Python **3.14.0**, local
`.venv-ml`, dependencies pinned from the installed environment's `pip freeze`
in [ml/requirements.txt](../ml/requirements.txt). The dataset is read in place
using `ESC50_ROOT` or `--esc50-root`; no machine-specific path is required in
the repository. Recordings, models and predictions stay under ignored `data/`.

The pipeline uses mono 16 kHz audio, DC-removed one-second windows at 0.5-second
hops, and 40-band log-mel features. The baseline uses 20 MFCC means and standard
deviations, training-only standardization and balanced logistic regression.
All 49 noncry classes are used. See [ml/README.md](../ml/README.md) for setup,
commands and feature parameters, and [dataset.md](ml/dataset.md) for sources,
licensing and the fixed data protocol.

### Dataset audit

- 2000 ESC-50 clips, 50 classes; train folds 1-3, validation fold 4, held-out fold 5.
- Original validation/test source overlap: IDs `209698` and `234879`.
  User-approved exclusions remove `4-209698-A-37.wav` and `4-234879-A-6.wav`
  from validation/threshold selection. Fold 5 remains intact.
- Effective source overlap is **zero** for every split pair. Duplicate WAV and
  decoded-PCM SHA-256 groups: **zero**.
- Training: 1200 clips, **9850 windows (214 cry / 9636 noncry)**.
- Validation: 398 effective clips, **3336 windows (68 cry / 3268 noncry)**;
  13 retained windows removed by the two source exclusions.
- Predetermined silence rule: DC-removed RMS < **0.0001 full scale**. Across
  all folds: 1481 silent windows dropped, zero padded/incomplete windows.
  [counts.csv](ml/step1/counts.csv) contains every class/fold count;
  [audit.json](ml/step1/audit.json) records integrity checks.

### Baseline validation and tests

Fold-4-only threshold: **0.989038348197937**, selected to maximize window F1.
Confusion matrix rows are actual and columns predicted, ordered noncry/cry:

| Actual / predicted | Noncry | Cry |
|---|---:|---:|
| Noncry | 3231 | 37 |
| Cry | 34 | 34 |

Precision **0.4788732394**, recall **0.5**, F1 **0.4892086331**, false-positive
rate **0.0113219094** (1.1322%). Most false positives were cat (17), hen (6),
laughing (5), and creaking doors (4). Threshold selection and reporting use the
same validation fold; these are development metrics on retained windows.
See [Step 1 results](ml/step1-results.md) and [all confusers](ml/step1/confusers.csv).

Recorded checks from Step 1:

```text
python -m unittest discover -s ml/tests -v
Ran 11 tests in 0.012s
OK
python -m pip check
No broken requirements found.
```

Tests cover windowing, silence filtering, split leakage, approved exclusions,
resampling, feature shape, normalization and threshold selection using analytic
fixtures. The full baseline run completed successfully.

## Fold 5 remains sealed for evaluation

Step 1 accessed fold 5 only for the requested metadata, hashes and predetermined
window-count audit. No fold-5 log-mel features, predictions or performance
metrics were computed. Keep it excluded from training, normalization fitting,
model choice, hyperparameter tuning, seed selection, threshold selection and
event-rule selection. Complete and freeze those decisions using training and
validation data before one final fold-5 evaluation. Do not retune using that result.

## Unresolved tasks and next action

| Task | Status / required next work |
|---|---|
| AP3216C sensor glitch | Open: in a closed dark box about half the samples showed simultaneous ALS +256, proximity +16 and IR +4 counts. Read/latch cause remains unconfirmed. Diagnostic environment `rt_spark_ap3216c_debug` exists; revisit before final testing. |
| RW007 Wi-Fi proof of concept | Confirm module identity, firmware/protocol and SPI2 operation, including shared-bus coordination. No verified connectivity yet. |
| CNN training and validation | Step 2 awaits approval: <=25000 parameters, noise/gain augmentation, three seeds, validation-only threshold and event-rule selection, followed by a locked final test. |
| Independent hardware classifier testing | Pending: requires at least 20 unique unseen cry clips and 20 unique unseen non-cry clips, captured through the board and evaluated with the frozen classifier. Capture verification and phone playback do not establish real-world cry-classifier performance. |
| Backend | Pending implementation and validation of the service and event path. |
| Android application | Pending implementation and validation of the user interface and event delivery. |
| Firmware integration | Pending classifier/connectivity/backend/application integration and end-to-end validation; inference remains on the PC first. |

Independent test sources must be absent from training, validation, model/threshold
selection and earlier classifier experiments. Repeated playback, crops or augmented
copies of a source do not count as additional unique clips. Keep this hardware
test set separate from ESC-50 fold 5 and do not tune the classifier on it.

Next action: obtain explicit approval before Step 2. Preserve the existing
POR-flag hardware uncertainty and other
hardware verification items in [PROGRESS.md](PROGRESS.md).

Keep secrets, personal paths and private recordings out of tracked documentation.
Use local settings for dataset access; retain manual, bounded, opt-in audio
capture. This is an educational prototype, without medical or certified
safety-monitoring claims.
