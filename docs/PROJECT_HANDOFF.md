# Project handoff

## Current checkpoint: Session 04 read-only scan verified; JOIN next

- Baseline for this review: branch `feature/wifi-rw007-poc`, commit `dd2f7ec`,
  tracking `origin/feature/wifi-rw007-poc`. Session 03 identification was
  pushed and user-verified. The read-only scan milestone recorded below is
  committed locally on this branch and has not been pushed. No upload was
  performed for the scan firmware in this task.
- ARM GCC 7.2.1 ABI probe measured `rt_wlan_mode_t` as 1 byte,
  `rt_wlan_info` as 60 bytes, and `rw007_ap_info_value` as 92 bytes. The field
  offsets and explicit wire encoding are documented in [RW007 PoC](wifi/rw007-poc.md).
  The probe mirrors the public RT-Thread v4.0.3 declarations; it does not prove
  which compiler, RT-Thread revision or ABI the installed module uses.
- Added opt-in station-mode request, JOIN serializer, bounded callback parser,
  and read-only scan path. JOIN is not submitted by the demo. No credentials
  are stored, logged or included. `rt_spark_wifi_scan` requests station mode
  and one bounded scan; it does not associate with an access point.
- User-reported hardware result: INIT, GET_SN (32 bytes), GET_VSR (24 bytes)
  and SET_MODE acknowledgement succeeded; scan callbacks parsed with type 6,
  event 9, value length 124. The recognized info prefix was 60 bytes and the
  additional 64 bytes remained opaque. RX length was 144, outer data_len 136,
  and phase-4 sequence matched. Scan ended `aps=9 overflow=0 unknown=0`,
  `state=STATION error=OK`. JOIN was not attempted.
- The user-reported scan test reached station-mode acknowledgement and scan
  request, then ended `BAD_PACKET`. Header
  `00 40 31 00 A2 02 90 00 FE DC BA 98 76 54 32 10` decodes from the pinned
  layout as phase 4, ready 0, buffer fields 1/3, sequence 674, advertised
  length 144, valid magic. The expected exchange sequence was not included, so
  the phase-4 sequence cannot be confirmed from that report.
- The exact inner parser failure remains unknown because the supplied output
  has no received packet bytes or parsed envelope/callback fields. The former
  scan path converted all callback-parser errors into `BAD_PACKET`; the new
  path preserves each status and reports bounded numeric reason/metadata.
  The 144-byte packet remains within the 1,528-byte cap and means a complete
  transport packet; it does not justify relaxing checks. Scan reports require
  a validated 60-byte info prefix; any extra bytes are opaque. The pinned
  driver only consumes that fixed prefix and uses nonzero `slave_tx_buf` as a
  continue signal, not as a proven exact queue count.
- Current software checks: native suite 82/82; all four firmware builds passed.
  Memory totals are recorded in [PROGRESS](PROGRESS.md). `git diff --check`
  passed. The Session 04 changes were committed locally and were not pushed.
  No board flash occurred during this task. Keep AP3216C open; ML is unchanged
  and fold 5 remains sealed.
- Next: after separate approval, implement the opt-in JOIN milestone. Use an
  ignored local credential file and tracked placeholder, preserve scan parsing,
  and distinguish JOIN acknowledgement from a validated CONNECT callback.
  Handle CONNECT_FAIL, DISCONNECT and a bounded timeout. The hardware test
  should stop at association evidence; DHCP, TCP and TLS remain out of scope.

- Historical note: the /128 identification image was uploaded and verified
  under the earlier user-authorized upload request. No board flash was done for
  the current station/scan implementation.
- `rt_spark_wifi_poc` remains isolated from the release application. It uses the
  pinned RW007 reference commit 94df57f856bc2e8661022a379aa1c3d6a3bc5149
  (Apache-2.0). At the Session 03 identification checkpoint, no networking or
  boot-selection changes had been made; the current opt-in scan changes are
  described above and do not change boot selection.
- Earlier /128 diagnostic evidence: initial INIT sequence 1 received 16 zero
  bytes. Diagnostic poll 1 sent sequence 2 and received a phase-3 header with
  matching magic and sequence field 0. Poll 2, also sequence 2, received a
  phase-4 header echoing 2; it did not match INIT sequence 1. The polls never
  completed phase 2. The subsequent complete-exchange run supersedes this
  failure observation for INIT and GET_SN.
- The bounded recovery implementation removes additional active phase-1
  diagnostic polls and implements at most three complete attempts for one
  command, reusing the command packet and one sequence. Later user hardware
  logs confirm successful INIT and GET_SN transactions. Invalid phase 3 stops
  that attempt before phase 2; phase 4 sequence and lengths remain validated.
  Reset and boot selection are unchanged.
- Failure/retry attempts retain compact TX/RX phase headers, stage, sequence,
  HAL status, IRQ snapshots and timestamps in a fixed three-entry RAM trace.
  Trace lines are queued only after CS and SPI mutex release; bounded queue
  waits and explicit trace/log loss counters avoid protocol-time UART output.
- Verification: native suite 52/52 passed. Builds passed for `rt_spark_wifi_poc`,
  `rt_spark_wifi_poc_slow` and `rt_spark`; the first PoC build was rerun after
  removing its sole project warning. See [RW007 PoC](wifi/rw007-poc.md) for
  final memory totals and HAL warnings.
- New user hardware evidence: INIT attempt 1 returned an all-zero phase-3
  header; attempt 2 completed phase 3 and phase 4 with sequence 1, then INIT
  returned OK with zero bytes at stage 5. GET_SN (`cmd=4`) returned BAD_LENGTH
  at stage 5 with reported sequence 4. Its phase-4 header advertised 52 bytes;
  the caller capacity at that time was 24 bytes. A later user-provided parser
  log confirmed `reason=7 rx=52 cap=24 outer=44 type=5 cmd=4 value=32 remote=0
  fields=1F submit_seq=3 response_seq=4`.
- The pinned reference defines GET_SN as command 4 and has a response value
  following `cmd`, `len` and `result`. Its `char sn[24]` helper copies the
  response length without checking the destination capacity. The current PoC
  uses an opaque 32-byte destination and enforces `RW_CMD_SN_MAX_VALUE_SIZE=32`
  in the parser, based on the confirmed module response. A 33-byte GET_SN value
  is rejected even with a larger caller buffer. No truncation, C-string use,
  serial value, MAC address or response payload is logged.
- Phase/sequence checks, 1,528-byte transport bounds, padding checks, bounded
  retries, timeouts and bus cleanup remain intact. The new parser reason and
  binary-response fixtures do not alter transport behavior.
- Latest software checks: native 62/62 passed. `rt_spark_wifi_poc` passed
  (36,956 B RAM, 21,288 B flash), `rt_spark_wifi_poc_slow` passed (same), and
  `rt_spark` passed (36,508 B RAM, 32,468 B flash). Final incremental builds
  showed no warnings. No upload had been performed at that earlier checkpoint;
  the later user-authorized /128 upload and verification are recorded below.
- The user-provided hardware run at SPI2 /128 (328125 Hz) confirms INIT, GET_SN
  and GET_VSR acceptance. INIT attempt 1 had an all-zero BAD_HEADER; attempt 2
  succeeded with the same transaction sequence (`cmd=0 result=OK stage=5
  submit_seq=1 response_seq=2`). GET_SN returned 32 bytes and GET_VSR returned
  24 bytes.
  Final output was `state=IDENTIFIED error=OK ready=1 IRQ=22 heap=23976
  min=23976 HWM=482 dropped=4 trace_lost=0 trace_overflow=0`.
- The response parser accepts the evidence-bounded 32-byte GET_SN and 24-byte
  GET_VSR values while preserving 1,528-byte transport limits, nested length
  validation and no-partial-copy rejection. Serial, version and MAC contents
  are not logged. `IDENTIFIED` means all fixed query checks passed; it does not
  establish association, DHCP, TCP, TLS or internet/backend connectivity.
- The networking audit and next milestone are in the [RW007 PoC notes](wifi/rw007-poc.md):
  bounded callback parsing and explicit station-mode support. Association and
  data networking are not implemented. The exact returned version text remains
  unlogged. AP3216C glitch remains OPEN.
- The earlier Session 04 audit was blocked on the RT-Thread ABI. It was
  superseded by the ARM layout probe and serializer implementation documented
  in [RW007 PoC](wifi/rw007-poc.md). The candidate ABI is now encoded
  explicitly, but installed-module compatibility still requires a controlled
  read-only scan test. Do not treat a successful build as board verification.
- Credential input is not implemented and no credentials are present. The
  current root `.gitignore` does not list `secrets.h` or `.env`; add and verify
  ignore rules before introducing local credentials, with only an example
  template tracked.
- Prior Session 04 documentation-only checks: native 68/68 passed;
  `rt_spark_wifi_poc` and `rt_spark_wifi_poc_slow` each used 36,956 B RAM /
  21,336 B flash; `rt_spark` used 36,508 B RAM / 32,468 B flash. These numbers
  predate the station/scan implementation below.
- Previously recorded Session 03 software verification: native tests **68/68 passed**;
  `rt_spark_wifi_poc` RAM 36,956 B / flash 21,336 B,
  `rt_spark_wifi_poc_slow` RAM 36,956 B / flash 21,336 B, and release
  `rt_spark` RAM 36,508 B / flash 32,468 B. All three builds passed without
  warnings; `git diff --check` passed. The prior /128 firmware upload was
  user-authorized; this finalization task performed no upload.

## Previous checkpoint: Phase 4 Step 2A verified for commit

- Final verification started at `da70cd3` on `feature/ml-pipeline`. The user
  approved the Step 2A commit and push after passing checks. Step 1 remains
  implementation commit `51b4a71`.
- Separate Python 3.14.0 `.venv-cnn`, PyTorch 2.15.0+cpu; imports, forward/backward
  and pip check passed. `.venv-ml` and the baseline experiment were preserved.
- All 11 baseline tests passed in both environments; all 20 new CNN tests passed.
  The folds-1-3-only smoke run passed and its weights were discarded.
- Formal seeds 42/137/2026 completed 49/44/43 epochs, selecting epochs 37/32/31.
  The fixed selection rule chose seed 2026, threshold 0.2567673921585083.
  Fold-4 window precision 53.1646%, recall 61.7647%, F1 57.1429%, FPR 1.1322%,
  AP 0.419402; confusion matrix [[3231,37],[26,42]]. Baseline F1 was 48.9209%.
- Three-window confirmation: 6/8 cry clips detected, 2 false-positive clips,
  2 false-negative clips; clip precision/recall/F1 all 75%. These are development
  results on eight positive validation clips, not independent hardware evidence.
- PC total preprocessing/inference median 1.533750 ms, p95 2.072985 ms;
  model-only median 0.333400 ms, p95 0.495365 ms. Checkpoint 51109 bytes,
  11705 parameters. Saved-artifact replay was exact; 25 SHA-256 hashes verified.
- Protocol: [step2a-plan.md](ml/step2a-plan.md). Full results, seed variability,
  all confuser counts and limitations: [step2a-results.md](ml/step2a-results.md).
  Artifacts are ignored under `data/ml/step2a/`; backend inference stays default.
- Fold 5 remained sealed: no audio, features, predictions or evaluation. No
  independent hardware test-set access, firmware changes, upload, merge or Step 2B.
  Final verification passed: baseline suites 11/11 each, CNN suite 20/20,
  pip check, exact three-seed replay and all 25 artifact hashes. Commit/push
  approved; further training and Step 2B remain outside the authorized scope.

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
| RW007 Wi-Fi proof of concept | INIT, GET_SN, GET_VSR, SET_MODE and read-only scan are user-verified. JOIN/association, DHCP, TCP/TLS and connectivity remain unverified. |
| CNN training and validation | Step 2A completed, reviewed and verified for commit; seed 2026 selected from the fixed three-seed experiment. Further experiments and Step 2B/final evaluation require separate approval. |
| Independent hardware classifier testing | Pending: requires at least 20 unique unseen cry clips and 20 unique unseen non-cry clips, captured through the board and evaluated with the frozen classifier. Capture verification and phone playback do not establish real-world cry-classifier performance. |
| Backend | Pending implementation and validation of the service and event path. |
| Android application | Pending implementation and validation of the user interface and event delivery. |
| Firmware integration | Pending classifier/connectivity/backend/application integration and end-to-end validation; inference remains on the PC first. |

Independent test sources must be absent from training, validation, model/threshold
selection and earlier classifier experiments. Repeated playback, crops or augmented
copies of a source do not count as additional unique clips. Keep this hardware
test set separate from ESC-50 fold 5 and do not tune the classifier on it.

Next action: after separate approval, implement and review the opt-in JOIN
diagnostic plan in [RW007 PoC](wifi/rw007-poc.md). Do not claim association
until a validated CONNECT callback is seen on the board. Keep DHCP, TCP and TLS
out of that test. Do not start Step 2B or evaluate fold 5 without separate
approval; preserve the POR-flag uncertainty and other hardware verification
items in [PROGRESS.md](PROGRESS.md).

Keep secrets, personal paths and private recordings out of tracked documentation.
Use local settings for dataset access; retain manual, bounded, opt-in audio
capture. This is an educational prototype, without medical or certified
safety-monitoring claims.
