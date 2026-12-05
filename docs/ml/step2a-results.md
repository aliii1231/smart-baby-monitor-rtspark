# Phase 4 Step 2A results

Starting checkpoint: `da70cd3`, `feature/ml-pipeline`, clean worktree; local
upstream tracking showed no ahead/behind divergence. Implementation and results
were initially prepared uncommitted for review. Final verification subsequently
passed and the user approved commit/push. Protocol was recorded in
[step2a-plan.md](step2a-plan.md) before training.

## Environment and required gates

Separate `.venv-cnn`: CPython 3.14.0 Windows x64, PyTorch 2.15.0+cpu.
The existing `.venv-ml`, baseline source, requirements and artifacts were
preserved. Actual installed versions are frozen in `ml/requirements-cnn.txt`.
Installation succeeded; no compatibility failure or dependency conflict.

Optional hardware inventory query `Get-CimInstance Win32_Processor` returned
`Access denied` (`HRESULT 0x80041003`). It was not a required test or training
gate. Benchmark metadata uses Python's processor identifier instead; no elevated
hardware-inventory access was requested.

Actual compatibility and dependency output:

```text
torch 2.15.0+cpu
forward/backward PASS shape= (2, 1) loss= 0.0395641028881073
No broken requirements found.
```

Actual test output summaries (all tests passed):

```text
.venv-ml\Scripts\python.exe -m unittest discover -s ml/tests -v
Ran 11 tests in 0.069s
OK
.venv-cnn\Scripts\python.exe -m unittest discover -s ml/tests -v
Ran 11 tests in 0.025s
OK
.venv-cnn\Scripts\python.exe -m unittest discover -s ml/tests_cnn -v
Ran 20 tests in 14.801s
OK
```

New tests cover parameter arithmetic and layer shapes, finite forward/backward,
invalid shapes, fold-5 I/O and CLI rejection, disguised filenames, training-fold
restriction, validation-only evaluation, training-only normalization, validation
augmentation identity, analytic gain/clipping and noise RMS, deterministic seeds,
threshold ties, confusion-matrix arithmetic, event gaps/negative resets/recording
boundaries, empty clip coverage, checkpoint replay and a zero-input mel fixture.
Expected values are analytic constants, explicit sets and sample indices.

Actual smoke output, using only folds 1-3:

```text
SMOKE PASS: windows=64 loss=18.05568314 finite gradients/output; checkpoint replay PASS; weights deleted
```

The smoke batch used 32 cry and 32 noncry training windows to exercise both
labels. It is a mechanics check, not a performance estimate. Its weights were
deleted before the three formal runs. No failed required test was bypassed.

## Dataset boundary

Train: 9850 retained windows, 214 cry / 9636 noncry, all 49 negative classes.
Validation: the same 3336 retained windows as Step 1, 68 cry / 3268 noncry,
398 clips. Both approved fold-4 source exclusions remain in force. Metadata
SHA-256 matched the historical audit, effective source sets were disjoint, and
clean-training normalization matched the saved Step 1 statistics within 1e-10.
Saved baseline predictions matched validation membership and reproduced the
original confusion matrix exactly. The historical duplicate-audio audit was
reused; fold-5 audio was not reopened for a new audit.

Fold 5 remains sealed: no audio loading, features, predictions or metrics.
No board recordings or independent hardware test-set evaluation. No firmware
edits, board upload, model deployment, Step 2B, merge, commit or push.

## Interpretation boundaries

These are fold-4 development results: checkpoint, seed and threshold selection
reuse that fold. There are only eight independent positive validation clips;
overlapping windows are correlated. Seed standard deviations are not confidence
intervals for new recordings. Three adjacent positive windows span two seconds,
reset across recordings and missing windows, and emit once per positive run.
Clip-level labels cannot establish true event onset, offset or window-level
audibility. The white-noise augmentation matches the reported quiet RMS magnitude,
not the microphone's measured frequency response; the gain range is heuristic.

Backend inference remains the default. Independent hardware classifier testing
still requires at least 20 unique unseen cry and 20 unique unseen noncry clips,
with frozen decisions and sources absent from prior experiments. AP3216C's
dark-box glitch and the RW007 Wi-Fi proof of concept remain unresolved.

## STM32 feasibility estimates (not measurements)

The CNN has 11705 parameters: 46820 bytes as float32 values; approximately
11705 bytes at int8 before separate bias/scaling metadata. The four convolutions
and final linear layer require 728384 MACs per window (roughly 1.46 million
multiply/add operations), excluding activation and pooling overhead.

The largest adjacent activation pair has 7840 + 4000 values: 47360 bytes in
float32 or 11840 bytes at int8, assuming two reusable buffers. A mono PCM16
window needs 32000 bytes; the 40 x 97 float32 log-mel input needs 15520 bytes.
These conservative separate allocations total 94880 bytes before FFT scratch,
runtime state, task stacks and other firmware allocations. The existing 32768-byte
FreeRTOS heap brings that subtotal to 127648 bytes, leaving only 3424 bytes of
the 131072-byte normal SRAM even before other globals and scratch. Reuse or CCM
placement would be required for this float32 layout. STM32F407 also has 65536
bytes of CCM, but DMA cannot access it. Weights can reside in flash.

Preprocessing needs 97 real 512-point FFTs and 997160 dense mel MACs per window,
plus 3880 log operations and normalization. Overall cost is roughly 4-6 million
arithmetic operations per window plus logarithms, depending on FFT implementation;
this is an operation estimate, not MCU cycle timing. A dense float32 mel matrix
is 41120 bytes and should stay in flash or be represented sparsely. An embedded
implementation must process FFT frames incrementally: the Python implementation
materializes intermediate arrays that are too large for a direct MCU port.

An int8 model, activation-buffer reuse, CMSIS-DSP/CMSIS-NN integration, a concrete
linker map, target stack/heap checks, measured MCU latency and accuracy after
quantization are still needed. No quantization, firmware integration or successful
on-device inference is claimed. PC benchmark times must not be treated as MCU
timings; backend inference remains the default.

## Formal training and fold-4 validation

All three seeds used the frozen protocol, with no additional trials or tuning.
Each seed selected the highest-AP checkpoint, then its maximum-F1 threshold.
Durations include epoch training, validation and checkpoint handling. Total formal
run duration including data loading was 1502.462 s.

| Seed | Duration (s) | Epochs | Best epoch | Threshold |
|---|---:|---:|---:|---:|
| 42 | 480.858 | 49 | 37 | 0.6568359136581421 |
| 137 | 495.582 | 44 | 32 | 0.9866127967834473 |
| 2026 | 466.426 | 43 | 31 | 0.2567673921585083 |

Window metrics below are percentages; matrix rows are actual, columns predicted,
ordered noncry/cry. All use the identical effective 3336-window validation set.

| Model | Matrix [[TN,FP],[FN,TP]] | Precision | Recall | F1 | FPR | AP |
|---|---|---:|---:|---:|---:|---:|
| MFCC baseline | [[3231, 37], [34, 34]] | 47.8873 | 50.0000 | 48.9209 | 1.1322 | 42.1315 |
| 42 | [[3237, 31], [35, 33]] | 51.5625 | 48.5294 | 50.0000 | 0.9486 | 43.8442 |
| 137 | [[3220, 48], [32, 36]] | 42.8571 | 52.9412 | 47.3684 | 1.4688 | 36.4135 |
| 2026 | [[3231, 37], [26, 42]] | 53.1646 | 61.7647 | 57.1429 | 1.1322 | 41.9402 |

**Selected: seed 2026, epoch 31, threshold 0.2567673921585083.**
Selection used window F1, then lower FPR, higher recall, lower seed, as specified.
The selected window F1 improves by 8.2220 percentage points over baseline, with
the same 37 false positives and 8 fewer false negatives. However, its average
precision (0.419402) is slightly below baseline (0.421315), and seed 137 performs
worse than baseline. This is a modest, seed-sensitive development result, not
proof of generalization. No extra experiments were run to improve it.

## Three-window event confirmation: clip metrics

One or more confirmed events makes a clip positive. All 398 clips are included;
zero clips lacked retained windows. The baseline event comparison uses its saved
scores and unchanged threshold; it does not refit or modify the Step 1 experiment.

| Model | Matrix [[TN,FP],[FN,TP]] | Precision (%) | Recall (%) | F1 (%) | FP clips | FN clips | Events |
|---|---|---:|---:|---:|---:|---:|---:|
| MFCC baseline | [[386, 4], [3, 5]] | 55.5556 | 62.5000 | 58.8235 | 4 | 3 | 9 |
| 42 | [[389, 1], [5, 3]] | 75.0000 | 37.5000 | 50.0000 | 1 | 5 | 4 |
| 137 | [[384, 6], [5, 3]] | 33.3333 | 37.5000 | 35.2941 | 6 | 5 | 9 |
| 2026 | [[388, 2], [2, 6]] | 75.0000 | 75.0000 | 75.0000 | 2 | 2 | 8 |

The selected model detects 6 of 8 positive clips and misses 2. It produces
2 false-positive clips among 390 negatives. These counts are too small to
establish reliable performance on unseen rooms, speakers or microphones.

## Mean and sample standard deviation across seeds

Values are percentage points (sample standard deviation uses ddof=1).

| Level | Metric | Mean | Sample SD |
|---|---|---:|---:|
| clip | f1 | 53.4314 | 20.0741 |
| clip | false_positive_rate | 0.7692 | 0.6784 |
| clip | precision | 61.1111 | 24.0563 |
| clip | recall | 50.0000 | 21.6506 |
| window | average_precision | 40.7326 | 3.8597 |
| window | f1 | 51.5038 | 5.0578 |
| window | false_positive_rate | 1.1832 | 0.2638 |
| window | precision | 49.1947 | 5.5467 |
| window | recall | 54.4118 | 6.7391 |

## False-positive windows by all 49 confuser classes

| Class | Windows | Baseline FP | Seed 42 FP | Seed 137 FP | Seed 2026 FP |
|---|---:|---:|---:|---:|---:|
| airplane | 72 | 0 | 0 | 0 | 0 |
| breathing | 65 | 0 | 0 | 0 | 0 |
| brushing_teeth | 72 | 0 | 0 | 0 | 0 |
| can_opening | 45 | 0 | 0 | 0 | 0 |
| car_horn | 64 | 1 | 1 | 5 | 4 |
| cat | 62 | 17 | 9 | 5 | 7 |
| chainsaw | 72 | 0 | 0 | 0 | 0 |
| chirping_birds | 72 | 0 | 0 | 0 | 0 |
| church_bells | 72 | 0 | 0 | 0 | 0 |
| clapping | 72 | 0 | 0 | 0 | 0 |
| clock_alarm | 63 | 0 | 0 | 1 | 0 |
| clock_tick | 72 | 0 | 0 | 0 | 0 |
| coughing | 47 | 0 | 0 | 0 | 0 |
| cow | 72 | 0 | 0 | 0 | 0 |
| crackling_fire | 71 | 0 | 0 | 0 | 0 |
| crickets | 72 | 0 | 1 | 0 | 0 |
| crow | 63 | 0 | 0 | 0 | 0 |
| dog | 66 | 0 | 0 | 0 | 1 |
| door_wood_creaks | 68 | 4 | 1 | 3 | 2 |
| door_wood_knock | 57 | 0 | 0 | 0 | 0 |
| drinking_sipping | 61 | 0 | 0 | 0 | 0 |
| engine | 67 | 0 | 0 | 0 | 0 |
| fireworks | 72 | 0 | 0 | 0 | 0 |
| footsteps | 72 | 0 | 0 | 0 | 0 |
| frog | 72 | 0 | 6 | 6 | 0 |
| glass_breaking | 45 | 0 | 0 | 0 | 0 |
| hand_saw | 72 | 0 | 0 | 0 | 0 |
| helicopter | 67 | 0 | 0 | 0 | 0 |
| hen | 63 | 6 | 5 | 5 | 5 |
| insects | 64 | 0 | 0 | 0 | 0 |
| keyboard_typing | 69 | 0 | 0 | 0 | 0 |
| laughing | 66 | 5 | 7 | 14 | 10 |
| mouse_click | 62 | 0 | 0 | 0 | 0 |
| pig | 72 | 0 | 0 | 0 | 0 |
| pouring_water | 70 | 0 | 0 | 2 | 0 |
| rain | 72 | 0 | 0 | 0 | 0 |
| rooster | 51 | 0 | 0 | 0 | 0 |
| sea_waves | 72 | 0 | 0 | 0 | 0 |
| sheep | 72 | 2 | 1 | 2 | 5 |
| siren | 71 | 1 | 0 | 5 | 2 |
| sneezing | 47 | 0 | 0 | 0 | 0 |
| snoring | 72 | 0 | 0 | 0 | 0 |
| thunderstorm | 72 | 0 | 0 | 0 | 0 |
| toilet_flush | 71 | 0 | 0 | 0 | 1 |
| train | 72 | 0 | 0 | 0 | 0 |
| vacuum_cleaner | 72 | 0 | 0 | 0 | 0 |
| washing_machine | 72 | 0 | 0 | 0 | 0 |
| water_drops | 67 | 1 | 0 | 0 | 0 |
| wind | 72 | 0 | 0 | 0 | 0 |

## Measured PC latency and artifact size

Host: Windows, `Intel64 Family 6 Model 151 Stepping 2, GenuineIntel`. CPU batch 1, PyTorch intra-op threads 2,
BLAS threads 1, 100 warmups and 1000 measured iterations for each path. Fixed
synthetic 440 Hz PCM16 input, amplitude 6000; no dataset or board test audio.
Total path includes PCM conversion, DC removal, log-mel, normalization and model
forward pass. It excludes file/network I/O, model loading and service scheduling;
input is already mono 16 kHz, so resampling is not needed. These are warm PC
measurements, not worst-case guarantees or STM32 timings.

| Path | Median (ms) | p95 (ms) |
|---|---:|---:|
| Model only | 0.333400 | 0.495365 |
| Preprocessing + model | 1.533750 | 2.072985 |

Total p95 2.072985 ms is below the 500 ms hop.
Actual parameter count: 11705; parameter bytes: 46820;
selected checkpoint file: 51109 bytes. No model artifacts are tracked.

## Saved artifacts and reproducibility

Ignored `data/ml/step2a/` contains selected.pt, normalization.npz, selection.json
(seed, threshold, epoch and metrics), configuration.json, per-seed checkpoints,
histories and scores, validation features/metadata, benchmark.json, results.json,
source_hashes.json and sha256.json. All 25 artifact SHA-256 values were verified.
The source manifest identifies the implementation, tests, pinned dependencies
and pre-training protocol used for this run.

Actual replay and hash-check output:

```text
Artifact replay: exact validation scores and metrics reproduced
SHA-256 verification PASS: 25 artifacts
selected.pt SHA-256: d795d101c32b407710f8aebe5784497b4ec78c125cab74e2aa28fe9a7dbe1ebf
```

Reproduce using the pinned environment and commands in [ml/README.md](../../ml/README.md).
Use a fresh ignored output directory for an approved reproduction; never overwrite
the reviewed run. Keep the same metadata, folds, exclusions, preprocessing, seeds
and configuration. The selected model is obtained by the fixed three-seed run,
not by further seed searches. Exact saved-artifact replay was verified on this
host; numerical identity after retraining on another CPU/library build is not
guaranteed. Backend inference remains the default. Final verification passed
for the approved commit/push; further experiments require separate approval.
