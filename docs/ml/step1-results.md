# Step 1 results

Environment: CPython 3.14.0, Windows x64, dependencies frozen in
`ml/requirements.txt` from the installed venv. `pip check`: no broken requirements.

## Integrity and exclusions

Original source overlap: train/validation=0, train/held-out=0,
validation/held-out=2 (`209698`, `234879`). The user approved excluding the two
affected fold-4 clips; effective overlap is **zero for all three pairs**.
WAV SHA-256 duplicate groups=0; decoded PCM SHA-256 duplicate groups=0.
No dataset files were copied or modified.

| Fold | Original clips (cry/noncry) | Candidate windows | Silent drops | Padded drops | Retained before source exclusions | Effective windows (cry/noncry) |
|---|---:|---:|---:|---:|---:|---:|
| 1 train | 8 / 392 | 3600 | 317 | 0 | 3283 | 72 / 3211 |
| 2 train | 8 / 392 | 3600 | 287 | 0 | 3313 | 70 / 3243 |
| 3 train | 8 / 392 | 3600 | 346 | 0 | 3254 | 72 / 3182 |
| 4 validation | 8 / 392 | 3600 | 251 | 0 | 3349 | 68 / 3268 |
| 5 held out, audit only | 8 / 392 | 3600 | 280 | 0 | 3320 | 72 / 3248 |

Training: 1200 clips, **9850 windows (214 cry / 9636 noncry)**, all 49 negative
classes retained. Validation: 398 effective clips (8 cry / 390 noncry),
3336 windows after removing 13 retained windows from the two excluded clips.
Silence cutoff: DC-removed RMS < 0.0001 full scale; 1481 windows dropped over all
five folds, zero incomplete/padded candidates. Per-class/per-fold drops and
window counts, including zeros, are in [counts.csv](step1/counts.csv).

## Fold-4 validation

Fixed MFCC-statistics logistic regression: C=1, balanced training class weights,
seed 42; converged in 22 iterations. Threshold selected on fold 4 only:
**0.989038348197937**, maximizing window F1; ties choose the higher threshold.

| Actual / predicted | Noncry | Cry |
|---|---:|---:|
| Noncry | 3231 | 37 |
| Cry | 34 | 34 |

Precision=0.4788732394; recall=0.5; F1=0.4892086331;
false-positive rate=0.0113219094 (1.1322%).

| Confuser with false positives | FP / retained windows |
|---|---:|
| Cat | 17 / 62 |
| Hen | 6 / 63 |
| Laughing | 5 / 66 |
| Door wood creaks | 4 / 68 |
| Sheep | 2 / 72 |
| Water drops | 1 / 67 |
| Siren | 1 / 71 |
| Car horn | 1 / 64 |

All other negative classes had zero false positives, including dog (0/66),
door knock (0/57) and rain (0/72). See [confusers.csv](step1/confusers.csv) for
all 49 classes. These are retained-window development results, with the
threshold selected on the same fold. The baseline misses half of retained
cry windows and is not a validated event detector.

## Actual checks

Commands (ESC50_ROOT set in the process environment to the user's existing dataset):

```text
.venv-ml\Scripts\python.exe -m unittest discover -s ml/tests -v
Ran 11 tests in 0.012s
OK
.venv-ml\Scripts\python.exe -m pip check
No broken requirements found.
.venv-ml\Scripts\python.exe -m ml.step1
Effective src_file overlaps: {'train/validation': 0, 'train/held_out': 0, 'validation/held_out': 0}
Duplicate groups: {'wav_sha256': 0, 'pcm_sha256': 0}
Fold 5: integrity/count audit only; no features, predictions or threshold tuning.
```

The first pipeline run correctly stopped on the two source overlaps. The final
run used the user-approved exclusions. Tests include independent analytic
fixtures for window boundaries, silence filtering and source leakage.
The trained baseline and detailed predictions remain under ignored `data/ml/step1/`.
No board access or upload. Step 2 is awaiting user approval; no CNN training,
board-recording evaluation, event evaluation or fold-5 predictions were run.
