# Project handoff

## Current checkpoint: Phase 5, Phase 6A, Phase 6B.3/6B.4 verification, Phase 6B.5 practice-only experiments, Phase 6B.6 batch collection preparation

- User-reported Phase 5 hardware tests verified RW007 association, lwIP link-up,
  DHCP lease acquisition, ICMP replies, and one local TCP echo transaction.
  The TCP exchange transferred 17 bytes in each direction; the connected
  callback ran once, there were no error callbacks, and the PCB was released.
  Wireshark confirmed handshake, data exchange and closure. A narrowly scoped
  Windows Firewall rule resolved the earlier TCP timeout. These are bounded
  tests, not reconnect or long-duration stability evidence. Do not copy
  private network addresses or credentials into this handoff.
- User-reported Phase 6A AP3216C verification covered three controlled
  conditions: normal light (about 4.68–5.76 lux), darkness (0.00 lux, `AP=OK`,
  `dropped=0`), and restored light (0.00 through 0.36 to about 6.12–7.20 lux).
  Production readings agreed with individually addressed register reads, and
  the old burst continued to repeat values. No recurring false 92–184 lux
  jumps were seen in the reported logs. Audio DMA overrun was 0 and available
  FreeRTOS heap was about 20,808 bytes.
- Mark the original AP3216C burst-read problem corrected and hardware-verified
  for those controlled tests. Occasional `mem=N` / `stop=N` diagnostic
  comparisons and longer-duration behavior remain open.
- User-reported Phase 6B.3 hardware verification: four consecutive two-second
  recordings completed, each containing 64,000 PCM bytes. AS2F framing and CRC
  passed, and the Python receiver saved all four WAVs. The original recording
  was reported audibly clear; the other three have not been individually
  reviewed for audio quality. This verifies the controlled capture/UART path,
  not classifier performance. Runtime heap/stack margins and long-duration
  reliability remain unverified.
- Phase 6B.4 implementation is complete and software-tested: the isolated
  `ml/evaluate_board_cnn.py` evaluator pins the frozen seed-2026, epoch-31
  model and saved normalization/metadata, uses threshold `0.2567673921585083`,
  and preserves the 16 kHz preprocessing and three-consecutive-positive-window
  rule. It validates a locked manifest and exact two-second mono PCM16 files,
  then reports window and event metrics. The fold-4-only
  `ml/evaluate_cnn.py` was not changed.
- Synthetic validation passed: 29 CNN/evaluator tests, 11 preprocessing tests,
  syntax compilation, CLI help, and `git diff --check`. No independent board
  recordings were scored, and ESC-50 fold 5 was not accessed. A separate
  practice-only predictor now exists. The user reports that the RT-Spark
  microphone, UART capture, WAV generation and frozen PC inference were
  exercised on three clips:

  | Sample | Expected | Predicted |
  |---|---|---|
  | `practice_cry_001` | CRY | NON_CRY |
  | `practice_cry_002` | CRY | CRY |
  | `practice_noncry_001` | NON_CRY | NON_CRY |

- A separate five-window comparison ran on those same three practice WAVs only.
  It retained the baseline 3-window decision and evaluated 1-second windows at
  0, 4,000, 8,000, 12,000 and 16,000 samples. For
  `practice_cry_001`, probabilities were 0.999998, 0.996929, 0.209179,
  0.325588 and 0.906923: the baseline was NON_CRY, while at-least-3-of-5 and
  at-least-4-of-5 were CRY; all-5 and 3-consecutive-of-5 remained NON_CRY.
  `practice_cry_002` was CRY under all rules; `practice_noncry_001` was
  NON_CRY under all rules. This informal observation suggests that non-
  consecutive aggregation can bridge one low-scoring interval, but three
  clips cannot establish that it represents an actual pause or improves
  general detection.
- The candidate rules are not selected or adopted. Overlapping windows are
  correlated, and more permissive aggregation may increase false positives.
  Continue using the frozen baseline; any further comparison belongs on a
  sufficiently large, quality-reviewed, locked independent set, not the
  practice clips. No model, threshold, baseline rule or final evaluator was
  changed, and ESC-50 fold 5 was not accessed.
- Phase 6B.6 has `ml/board_audio_collection.py` and the local ignored
  `data/ml/board_eval/collection_tracker.csv`, with 20 cry and 20 non-cry
  slots. It tracks recording ID, filename, original source ID, URL, creator,
  license, label, audio-quality status and uniqueness status. Its validator
  checks provenance, duplicate source IDs/files/decoded PCM, labels, local
  file containment, missing files and exact WAV format. Existing local tracker
  entries were preserved; no entry was made eligible by the batch workflow.
- The optional PC-side workflow in `ml/batch_audio_collection.py` requires 40
  tracker-backed manifest slots (20 per label), local hashed PCM16 source
  WAVs, and human approval of license, source independence and label before
  playback. It plays two-second
  excerpts through the Windows default speaker while the operator presses
  PC4, then saves only complete CRC-validated AS2F audio returned by the
  RT-Spark microphone. It leaves audio-quality approval pending, performs
  bounded retries, supports pause/resume and recovery, refuses overwrites,
  and emits a batch report. The firmware and UART framing were not changed.
  The detailed PowerShell workflow is in
  [phase6b6-batch-collection.md](ml/phase6b6-batch-collection.md).
- The initialized `batch_sources.json` now maps 40 rows (20 per label) to
  matching tracker IDs. Its previous `cry_001` slot is now `cry_021` with
  `source_file=sources/cry_021.wav`; a new blank `cry_021` tracker row has
  pending statuses and empty provenance. The existing `cry_001` tracker
  provenance/status and its WAV were preserved; it remains unresolved for
  source uniqueness. A structural check confirmed ID/label alignment without
  requiring uncollected source WAVs. No approvals, source collection, capture
  or inference occurred.
- Synthetic validation passed: complete `ml/tests_cnn` suite **56/56** and
  AS2F receiver tests **11/11**; Python compilation and `git diff --check`
  passed. The batch workflow was not run against real sources or hardware.
  No batch captures were made, no source set was downloaded or preapproved,
  and no independent evaluation or final CNN evaluation was run. Existing
  local candidate data remains subject to its prior review status.
- The batch workflow now also provides `--import-dataset` and
  `--validate-readiness` through `ml/batch_audio_collection.py`, implemented in
  `ml/board_dataset_import.py`. A local metadata CSV identifies source files,
  stable original IDs, labels, creators, URLs and licenses. Compatible input
  is converted to mono 16 kHz PCM16 under the ignored
  `data/ml/board_eval/sources/imported/`; originals are preserved, and these
  playback assets are never treated as board microphone recordings. Import
  fills only blank manifest slots, leaves license/independence/label review
  pending, and does not update the capture tracker. It rejects duplicate IDs
  and exact audio, known local practice/tracker/recording overlaps, and
  ESC-50 references without opening ESC-50 audio or fold metadata. The complete
  CNN/collection suite passed 66/66 and the AS2F receiver suite passed 11/11;
  syntax and `git diff --check` passed. A real readiness run found zero
  prepared sources and 20 source slots plus 20 board recordings remaining per
  class. No local licensed dataset was supplied or imported, and no capture,
  inference or evaluation was run.

  **INFORMAL PRACTICE ONLY; not independent evaluation evidence.** None of
  these clips is part of the independent manifest, and the final evaluator was
  not run on them. Independent collection remains pending at least 20 unique
  unseen recordings per class.
- **Next step: supply a verified local audio dataset and its metadata CSV.**
  Use the `--import-dataset` command in
  [phase6b6-batch-collection.md](ml/phase6b6-batch-collection.md) to prepare
  up to 20 distinct sources per class. The existing `cry_001` candidate has
  audio quality approved but uniqueness still pending; preserve it and do not
  treat it as eligible. Human-review licensing, provenance, source
  independence and labels for every imported row, then run `--validate-readiness`.
  Calibrate playback with an approved source and start the PC4-triggered batch
  only after readiness passes. Follow
  [phase6b5-board-audio-collection.md](ml/phase6b5-board-audio-collection.md).
  Listen to every board capture and manually review quality and uniqueness.
  Do not lock the evaluation manifest or run the evaluator without separate
  authorization. Do not retrain, tune the threshold, include practice audio,
  or use repeated/cropped copies as unique examples. Keep all data local and
  fold 5 sealed. Runtime heap/stack margins, long-duration capture reliability
  and individual quality review of three Phase 6B.3 recordings remain open.

## Historical checkpoint: five-minute ASSOCIATED state observed; IP/network unverified

- New user-reported hardware observation: `RW007 state=ASSOCIATED error=OK`
  remained unchanged through five minutes of continuous serial monitoring.
  Callback counters were `cb_seq=1`, `cb_trace=1`, `cb_overflow=0`, and
  `cb_log_drop=0`. The board was running the previously flashed JOIN diagnostic
  image, not the newer post-DISCONNECT observer build. This confirms that the
  firmware-reported ASSOCIATED state stayed stable during this observation;
  it does not verify DHCP/IP configuration, TCP, TLS or backend connectivity.
- Earlier user-reported runs that ended in DISCONNECTED/REMOTE_ERROR remain in
  the history; this is a later, distinct observation. The five-minute report
  does not establish that every association attempt succeeds.
- Last known flashed configuration: the JOIN diagnostic from
  `rt_spark_wifi_join`, using SPI2 /128 and the JOIN/callback diagnostic path.
  No credentials were inspected for this handoff. The current local
  `.pio/build/rt_spark_wifi_join/firmware.bin` is the newer observer build,
  29,280 bytes, SHA-256
  `6cf7ca3bc78125a1dc6eb0b4e3bfaac551023ace6d731d7edf16828b4c4c9010`.
  No archived copy of the earlier flashed binary was found among repository
  firmware artifacts, so this checkout cannot preserve or prove the exact
  binary currently on the board. Do not treat a rebuild as a match.
- Current Git checkpoint: branch `feature/wifi-rw007-poc`, HEAD `f0b1c8f`.
  The worktree has existing uncommitted Phase 5 changes (10 modified tracked
  files and the untracked `include/wifi_credentials.example.h`); nothing is
  staged. No commit or push was made for this documentation update.
  Safe checkpoint proposal: leave all changes in place for review; do not stash
  or reset. Before any later commit, save a local patch of tracked diffs, keep
  the untracked example separately, then stage only reviewed paths and inspect
  the staged diff.

- Earlier user-reported hardware JOIN test: scan completed with 6 APs, no overflow or
  unknown callbacks; one target match (WPA2 security `0x00400004`, channel 6,
  RSSI -42). JOIN was acknowledged at submit sequence 681 / response sequence
  682, then a DISCONNECT callback arrived and the state became `DISCONNECTED`.
  The same result had occurred across multiple resets. Other user reports also
  showed `ASSOCIATED`; the new five-minute observation above adds a bounded
  period of stable firmware-reported association. No newer observer image was
  flashed for that observation.
- The opt-in `rt_spark_wifi_join` image preserves the /128 identification and
  scan flow. It skips JOIN unless the ignored local `include/wifi_credentials.h`
  exists and enables it; the tracked example contains placeholders only. The
  ignore rule was installed and checked before creating any local test config.
- JOIN requires one complete scan, a unique exact SSID match, WPA2 AES PSK,
  channel 1–14 and a valid BSSID. It retains the scanned band for diagnostics
  but does not reject an AP solely on that field; the explicit serializer sends
  band=1 as upstream `wlan_join()` does. The 92-byte ABI candidate permits
  8–31 printable ASCII password bytes. It
  sends at most once per boot, reports command ACK as `ASSOCIATING`, and reports
  `ASSOCIATED` only after a valid CONNECT callback with result 0. Timeout is
  bounded at 15 s; no reconnect loop is present. Ethernet frames are validated
  and discarded; DHCP/TCP/TLS are out of scope.
- Earlier hardware report before the band eligibility correction: scan had 7
  APs, one target match at channel 11/security `0x00400004`, and the unusual
  band `0xFFBEC9FC`; selection rejected it as `UNSUPPORTED_BAND`, so JOIN was
  not sent. The subsequent corrected JOIN test is summarized above.
- The current parser reads security at offset 0, band as little-endian uint32 at
  offset 4, and channel as little-endian int16 at offset 12 of the 60-byte scan
  record. RT-Thread v4.0.3 values are 5 GHz=0, 2.4 GHz=1 and UNKNOWN=0x7fffffff.
-  The ARM compile-time mirror asserts the enums' sizes/alignment and the
  60-byte `rt_wlan_info` layout: security 0, band 4, datarate 8, channel 12,
  RSSI 14, SSID 16, BSSID 50, hidden 56, with tail padding bytes 57–59. The
  pinned scan callback casts and forwards an `rt_wlan_info` prefix without
  translating fields. The parser validates the complete prefix before reads
  and copies summary fields instead of retaining receive-buffer pointers. The
  reported value occupies the expected band field under this ABI; whether the
  installed firmware uses/populates that ABI field remains unconfirmed.
- The software correction removes only the scanned-band eligibility check.
  WPA2, exact unique SSID, channel 1–14, copied BSSID validity and credential
  limits remain enforced. JOIN independently validates the BSSID and encodes
  the fixed 2.4 GHz band. JOIN acknowledgement is still only `ASSOCIATING`;
  the user-reported five-minute observation above records a later stable
  `ASSOCIATED` state on the previously flashed diagnostic image. Only a
  validated CONNECT callback may make the state `ASSOCIATED`. Numeric AP and
  callback diagnostics omit identifiers and record contents.
- The previous callback log had no sequence or processing phase and used the
  shared nonblocking logger queue; a callback line could be dropped. Early
  callbacks are processed in the JOIN command exchange while state is still
  `STATION`, so a CONNECT/DISCONNECT there is rejected and command processing
  stops before the ACK. During association wait, CONNECT returns immediately;
  later queued events are handled by the link service. This behavior is
  unchanged.
- The JOIN diagnostic now captures up to eight non-scan state/unknown callback
  records in a bounded RAM trace. Records include monotonic sequence, phase,
  event ID/kind, numeric result, validated value length, decision, status and
  before/after states. A record whose log enqueue fails stays in the trace for
  later replay. Periodic counters expose callback sequence, trace count,
  trace overflow and callback log enqueue failures. No serial/BSSID/password
  data or packet bytes are recorded.
- Latest verification after adding callback tracing: native suite **96/96
  passed**. Five builds passed: `rt_spark_wifi_join` 38,104 B RAM / 28,000 B
  flash; `rt_spark_wifi_poc` and `_slow` 37,880 B RAM / 23,660 B flash each;
  `rt_spark_wifi_scan` 37,880 B RAM / 24,852 B flash; `rt_spark` 36,508 B RAM /
  32,468 B flash. The three non-JOIN Wi-Fi builds warn that `join_attempted`
  is unused; JOIN and release builds had no project-source warnings. Figures
  are build output, not hardware measurements. `git diff --check` passed.
- Expected trace line:
  `RW007 cb seq=1 phase=JOIN_WAIT event=3 kind=disconnected rr=0 vl=0 decision=ACCEPTED parse=OK status=OK state=ASSOCIATING>DISCONNECTED`.
  The result is metadata only, not a documented disconnect reason.
- The band eligibility and BSSID-encoder changes remain software changes; the
  five-minute association observation was on an earlier flashed image and did
  not test the newer observer build. Do not infer association from command ACK.
- A bounded post-DISCONNECT observation is now implemented in software only:
  5,000 ms maximum and 32 SPI exchanges, with existing transport and parser
  checks. It logs later callbacks in `POST_DISCONNECT`, keeps state from being
  promoted, and reports `NO_ADDITIONAL_CALLBACKS` if none validate. No command
  or second JOIN is sent; this change has not been tested on hardware.
- Latest software verification: 101/101 native tests passed and all five
  builds passed. RAM/flash: PoC and slow 37,880/23,676 B each; scan
  37,880/24,868 B; JOIN 38,112/28,864 B; release 36,508/32,468 B. The three
  non-JOIN images retain the unused `join_attempted` warning. No upload,
  commit or push was performed.

- Current repository checkpoint: branch `feature/wifi-rw007-poc`, HEAD
  `f0b1c8f` (`feat(wifi): verify RW007 station scan on hardware`), tracking
  `origin/feature/wifi-rw007-poc` with no ahead/behind commits. Session 03
  identification and Session 04 scan are hardware-verified. Session 05 changes
  are uncommitted; no firmware upload, commit or push was performed for JOIN.
- ARM GCC 7.2.1 ABI probe measured `rt_wlan_mode_t` as 1 byte,
  `rt_wlan_info` as 60 bytes, and `rw007_ap_info_value` as 92 bytes. The field
  offsets and explicit wire encoding are documented in [RW007 PoC](wifi/rw007-poc.md).
  The probe mirrors the public RT-Thread v4.0.3 declarations; it does not prove
  which compiler, RT-Thread revision or ABI the installed module uses.
- Added opt-in station-mode request, JOIN serializer, bounded callback parser,
  and read-only scan path. `rt_spark_wifi_scan` requests station mode and one
  bounded scan without JOIN; the separate `rt_spark_wifi_join` environment can
  submit one JOIN only when the ignored local credential file enables it. No
  real credentials are tracked or logged.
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
| AP3216C burst-read problem | Corrected and hardware-verified in three controlled tests. Occasional `mem=N` / `stop=N` diagnostic comparisons and longer-duration behavior remain open. |
| RW007/lwIP core connectivity | Association, link-up, DHCP, ICMP and one local TCP echo transaction are user-verified. Reconnect, DHCP renewal/reconnect, long-duration stability, TLS and backend connectivity remain unverified. |
| CNN training and validation | Step 2A protocol and seed-2026 model selection are frozen; fold-4 results are development metrics only. Independent hardware evaluation remains pending. |
| Independent hardware classifier testing | Capture/UART path verified in four controlled two-second recordings; three recordings still need individual quality review. Evaluation remains pending at least 20 unique unseen cry and 20 unique unseen non-cry board recordings scored under the frozen protocol. Capture verification does not establish classifier performance. |
| Backend | Pending implementation and validation of the service and event path. |
| Android application | Pending implementation and validation of the user interface and event delivery. |
| Firmware integration | Pending classifier/backend/application integration and end-to-end validation; inference remains on the PC first. |

Independent test sources must be absent from training, validation, model/threshold
selection and earlier classifier experiments. Repeated playback, crops or augmented
copies of a source do not count as additional unique clips. Keep this hardware
test set separate from ESC-50 fold 5 and do not tune the classifier on it.

Phase 6B.4 evaluator implementation is complete and tested with synthetic
fixtures. Next, collect and quality-review at least 20 unique unseen cry and
20 unique unseen non-cry board recordings, establish their provenance, and lock
the manifest before one independent evaluation. Keep them separate from prior
experiments and ESC-50 fold 5. Long-duration capture reliability and runtime
heap/stack margins remain open. Networking reconnect and soak checks remain
separate work. The Phase 6B.5 collection procedure is documented in
[phase6b5-board-audio-collection.md](ml/phase6b5-board-audio-collection.md).
The one-file practice command is
`ml/predict_board_practice.py`; its result is informal only and is not part of
the independent set. Three user-reported practice results are recorded above;
do not treat them as independent evaluation evidence. The separate
`ml/analyze_five_window_practice.py` command compares candidate event rules
only on `data/audio/practice_*.wav`; it likewise produces no independent
evaluation evidence.
Do not access fold 5 without separate approval; see
[PROGRESS.md](PROGRESS.md).

Keep secrets, personal paths and private recordings out of tracked documentation.
Use local settings for dataset access; retain manual, bounded, opt-in audio
capture. This is an educational prototype, without medical or certified
safety-monitoring claims.
