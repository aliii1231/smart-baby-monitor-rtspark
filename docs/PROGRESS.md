# Project Progress

## Current phase
Session 03 Stage 1 RW007 identification and the Session 04 read-only station
scan are user-verified on hardware at SPI2 /128 (328125 Hz). The scan completed
with nine parsed AP callbacks and final `STATION`/`OK`. Phase 5 adds an
opt-in, one-attempt-per-boot JOIN path. In the latest user-reported hardware
observation, the previously flashed JOIN diagnostic reported
`RW007 state=ASSOCIATED error=OK` continuously for five minutes; counters were
`cb_seq=1 cb_trace=1 cb_overflow=0 cb_log_drop=0`. This records stable
firmware-reported association state in that observation. It does not verify
DHCP/IP configuration, TCP, TLS or backend connectivity. The newer local
post-DISCONNECT observer build was not the firmware running on the board.
Phase 4 Step 2A remains complete in commit 75ddafa; no further ML work performed.
Next Phase 5 milestone after review: add a bounded bidirectional RW007/lwIP
network interface and DHCP client with separate `ASSOCIATED` and
`IP_CONFIGURED` states, lease timeout/loss handling that clears IP state on
disconnect, and no automatic JOIN loop. Verify DHCP on hardware before a
separate bounded TCP local-server connect/send/receive test.

## Phase 5: opt-in RW007 JOIN (five-minute ASSOCIATED state observed; network unverified)
- New user-reported hardware observation: the board reported
  `RW007 state=ASSOCIATED error=OK` without a state change during five minutes
  of continuous serial monitoring. Counters were `cb_seq=1`, `cb_trace=1`,
  `cb_overflow=0`, and `cb_log_drop=0`. The user confirms the running image was
  the earlier flashed JOIN diagnostic, not the newer post-DISCONNECT observer.
  This is evidence that the firmware's ASSOCIATED state remained stable during
  that run; it does not prove DHCP, TCP, TLS or backend connectivity, nor does
  it show that a newer image was tested.
- Earlier user-reported hardware run: scan `aps=6 overflow=0 unknown=0`, one
  WPA2 target match on channel 6 at RSSI -42; JOIN ACK submit/response
  sequences 681/682; then DISCONNECT callback and final `DISCONNECTED` /
  `REMOTE_ERROR`; the same result had repeated across resets. Another earlier
  run reached `ASSOCIATED`, and the phone hotspot showed one client while
  powered, zero after unplug. These earlier results remain part of the history;
  the five-minute observation is a later, distinct run.
- Callback flow review found early events are synchronously processed in the
  JOIN exchange while state is still `STATION`; CONNECT/DISCONNECT there is
  rejected and ends command processing before the ACK. Accepted state callbacks
  during association waiting return immediately on CONNECT; later pending
  events are handled by the connected-link service. The shared 12-line log
  queue is nonblocking, so callback log lines could be dropped; unknown IDs
  were also rate-limited to the first report.
- JOIN diagnostics now retain up to 8 non-scan state/unknown callback records
  in RAM with monotonic sequence, phase, event ID/kind, numeric result, value
  length, decision, status and before/after state. Unqueued records are retried
  from that bounded trace. `cb_overflow` and `cb_log_drop` expose trace overflow
  and shared logger queue pressure. The logger task remains the only UART writer.
  No credentials, identifiers, or packet contents are recorded.
- Example trace line:
  `RW007 cb seq=1 phase=JOIN_SUBMIT event=1 kind=connected rr=0 vl=0 decision=REJECTED parse=OK status=UNEXPECTED state=STATION>STATION`.
  The numeric callback result remains unclassified; the pinned driver does not
  define it as a disconnect reason.
- Callback-tracing baseline before post-DISCONNECT observation: native **96/96 passed**; all five builds
  passed. PoC and slow: 37,880 B RAM / 23,660 B flash each; scan: 37,880 /
  24,852 B; JOIN: 38,104 / 28,000 B; release: 36,508 / 32,468 B. The three
  non-JOIN Wi-Fi builds retain the unused `join_attempted` warning.
  `git diff --check` passed. No upload, commit or push.
- Preserved the existing verified SPI2 identification and scan paths. The new
  `rt_spark_wifi_join` environment extends the /128 scan PoC. With no ignored
  `include/wifi_credentials.h`, it performs the scan and skips JOIN. The
  tracked `include/wifi_credentials.example.h` contains placeholders only;
  `.gitignore` excludes the local credentials header.
- JOIN selection requires one complete, non-overflowed scan result with an
  exact unique SSID match, WPA2 AES PSK security, channel 1–14 and a valid
  unicast BSSID. Scanned band is retained for diagnostics but is not an
  eligibility gate. The 92-byte encoder explicitly sends band=1, following
  upstream `wlan_join()`, and accepts 8–31 printable ASCII password bytes.
  JOIN is attempted at most once per boot.
- A successful command response means `ASSOCIATING`, not connected. Only a
  structurally validated CONNECT callback with result 0 and empty value changes
  the state to `ASSOCIATED`; CONNECT_FAIL, DISCONNECT, malformed callbacks and
  timeout are handled separately. The association wait is bounded to 15 s;
  there is no automatic JOIN retry. Valid station Ethernet packets are bounded
  and counted, then discarded; DHCP, TCP and TLS are not implemented.
- An earlier hardware run completed a scan with 8 APs, no overflow/unknown
  callbacks, then reported `UNSUPPORTED_BAND`; JOIN was not sent. The newest
  hardware run completed with 7 APs, overflow=0, unknown=0, one target match,
  band=4290693628 (`0xFFBEC9FC`), channel=11, security=`0x00400004`;
  selection returned `UNSUPPORTED_BAND`, JOIN was not sent, and final state was
  `FAULT/BAD_PACKET`.
- Code inspection confirms the 60-byte `rt_wlan_info` ABI offsets and
  little-endian reads: security 0, band 4 (32-bit), channel 12 (16-bit). The
  source band values remain 5 GHz=0, 2.4 GHz=1 and UNKNOWN=`0x7fffffff`, but
  scanned band is diagnostic metadata rather than an eligibility gate. The ARM
  build asserts enum size/alignment, `rt_wlan_info`
  size/alignment and every member offset: security 0, band 4, datarate 8,
  channel 12, RSSI 14, SSID 16, BSSID 50, hidden 56; the struct is 60 bytes
  with tail padding at 57–59. The pinned RW007 scan callback casts and forwards
  the `rt_wlan_info` prefix without translating its fields. The reported band
  is therefore at the expected location under this ABI mirror, but the
  installed module's ABI/population of that field remains unconfirmed. JOIN
  explicitly sends band=1 and validates the copied BSSID; exact SSID, WPA2,
  channel, credential, retry and response checks remain in place. Bounded
  selection diagnostics report security, decimal/hex scanned band and its
  little-endian bytes, datarate, channel and RSSI without identifiers or
  record bytes.
- The parser checks the callback envelope and full 60-byte prefix before field
  access. Parsed SSID/BSSID and numeric fields are copied into the bounded scan
  summary; no pointer into the reused receive buffer is retained. This review
  found no callback-lifetime or summary-copy corruption path.
- Native suite: **93/93 passed**. All five firmware builds passed:
  `rt_spark_wifi_join` 37,884 B RAM / 26,992 B flash;
  `rt_spark_wifi_poc` and `rt_spark_wifi_poc_slow` each 37,880 B RAM /
  23,492 B flash; `rt_spark_wifi_scan` 37,880 B RAM / 24,700 B flash; release
  `rt_spark` 36,508 B RAM / 32,468 B flash. The three non-JOIN Wi-Fi images
  report an existing unused `join_attempted` variable warning; the JOIN and
  release builds emitted no project warnings. No firmware was flashed.
- At the software-only band-correction checkpoint, no JOIN hardware run had
  occurred. The later user-reported JOIN ACK followed by DISCONNECT is recorded
  at the top of this phase; it still does not prove association or establish
  the installed module's full protocol compatibility. AP3216C remains open.
- New user report: the phone hotspot continues to show one client for over a
  minute while firmware is in `FAULT/REMOTE_ERROR`, then shows zero when the
  board is unplugged. This supports possible continued module association but
  does not rule out a cached hotspot display. The pinned command list has no
  explicit association-status query. It does contain command 13 `GET_RSSI`,
  exposed as an integer RSSI getter; its disconnected behavior is unspecified,
  so it is only a possible diagnostic, not proof of link state. In current
  firmware, the accepted DISCONNECT ends association waiting and the worker
  changes state to `FAULT`; subsequent polling runs only while state is
  `CONNECTED`. Thus a later CONNECT callback could remain unprocessed. A
  bounded observation-only drain after DISCONNECT is the smallest diagnostic
  to check for later callbacks while keeping state `FAULT` and making no new
  JOIN attempt. No implementation or hardware change has been made for this
  finding.
- The JOIN diagnostic now performs a bounded post-DISCONNECT observation:
  up to 5,000 ms and at most 32 SPI exchanges, using only existing IRQ/pending
  handling, transport validation and callback parsing. It records callbacks in
  `POST_DISCONNECT`, counts malformed packets and transport errors, and reports
  `NO_ADDITIONAL_CALLBACKS` when none validate. State remains DISCONNECTED until
  the existing caller moves it to FAULT; observation does not promote it or
  send another JOIN. Synthetic coverage includes delayed CONNECT, silence,
  malformed packets, wrap-safe timeout, exchange cap and one-shot JOIN claim.
- Expected trace example:
  `RW007 cb seq=2 phase=POST_DISCONNECT event=1 kind=connected rr=0 vl=0 decision=REJECTED parse=OK status=UNEXPECTED state=DISCONNECTED>DISCONNECTED`.
  No valid callback yields `status=NO_ADDITIONAL_CALLBACKS`; that only reports
  what was observed during the bounded window.
- Verification after the observer change: native **101/101 passed**; all five
  builds passed. PoC and slow: 37,880 B RAM / 23,676 B flash each; scan:
  37,880 / 24,868 B; JOIN: 38,112 / 28,864 B; release: 36,508 / 32,468 B.
  The three non-JOIN Wi-Fi builds retain the existing unused `join_attempted`
  warning; no new warnings remain. `git diff --check` passed. No board test,
  upload, commit or push was performed.
- Follow-up header repair restored the callback-trace, JOIN-attempt and
  post-DISCONNECT declarations from the verified Phase 5 patch backup. The
  native suite again passed **101/101** and all five firmware environments
  passed; no firmware was flashed, and no commit or push was made.
- The board is still running the earlier flashed `rt_spark_wifi_join`
  diagnostic configuration (SPI2 /128, JOIN/callback diagnostics), according
  to the user. The local `.pio/build/rt_spark_wifi_join/firmware.bin` is the
  later observer build (29,280 bytes; SHA-256
  `6cf7ca3bc78125a1dc6eb0b4e3bfaac551023ace6d731d7edf16828b4c4c9010`), so it
  must not be treated as the board image. No archived copy of the earlier
  flashed binary was found among repository firmware artifacts; its exact
  binary cannot currently be preserved or matched from this checkout.

## Session 04: read-only station scan hardware verified
- User-reported board result: INIT=OK, GET_SN=OK (32 bytes), GET_VSR=OK
  (24 bytes), SET_MODE acknowledged. Scan callbacks parsed with data type 6,
  event 9, value length 124 bytes; known `rt_wlan_info` prefix 60 bytes and
  64 opaque extra bytes. Transport RX length was 144 bytes, outer data_len 136,
  and phase-4 sequence matched the expected exchange sequence.
- Scan completed `aps=9 overflow=0 unknown=0`; final `state=STATION error=OK`.
  JOIN was not attempted. No SSID, BSSID, raw callback data or credentials are
  recorded. This is not evidence of association or network-layer connectivity.
- The preceding scan failure was recorded as BAD_PACKET after a candidate
  144-byte phase-4 response. Its original inner parser failure could not be
  recovered from the header-only log. The diagnostic correction preserved
  parser/transport reasons, validated the packet envelope and known 60-byte
  scan prefix, ignored trailing bytes, and bounded pending-packet draining
  without weakening transport safety checks. The successful run supersedes
  the previous “scan not hardware tested” status; the failure history remains
  documented in `docs/wifi/rw007-poc.md`.
- Verification: 82/82 native tests passed. `rt_spark_wifi_poc` and
  `rt_spark_wifi_poc_slow`: 36,976 B RAM / 22,960 B flash each;
  `rt_spark_wifi_scan`: 36,976 B RAM / 24,060 B flash; `rt_spark`: 36,508 B
  RAM / 32,468 B flash. All four builds passed. `git diff --check` passed.
- The Session 04 milestone was committed locally on `feature/wifi-rw007-poc`;
  it was not pushed. The default `rt_spark` environment and identification
  commands remain unchanged. AP3216C remains open; ML and fold 5 were untouched.
- Next milestone: after separate approval, implement a bounded opt-in JOIN
  diagnostic using a local ignored credential file and tracked example only.
  Distinguish JOIN acknowledgement from CONNECT callback; validate
  CONNECT/CONNECT_FAIL/DISCONNECT, add a bounded timeout, and test one known
  2.4 GHz WPA2-PSK AP. Do not include DHCP, TCP or TLS in that hardware test.

## Session 04: scan BAD_PACKET diagnostic correction
- Hardware reported successful identification, station-mode acknowledgement,
  and scan request, followed by `BAD_PACKET`. Its RX header was
  `00 40 31 00 A2 02 90 00 FE DC BA 98 76 54 32 10`. From the pinned field
  layout this is a phase-4 candidate with ready=0, RX/TX buffer fields 1/3,
  sequence 674, S2M length 144 and matching magic. The report omitted the
  expected drain-exchange sequence, so sequence validity is not established.
- The 144-byte value is within the 1,528-byte cap and would be a complete
  `spi_data_packet`; its outer data length should be 136. The header does not
  reveal data type, callback event, nested length or scan-record fields. The
  exact parser rejection is therefore unknown. The old scan path normalized
  parser errors to `BAD_PACKET`, hiding the failing validation.
- Added status-preserving bounded diagnostics with distinct numeric reasons
  and safely parsed metadata. SCAN_REPORT parsing requires a 60-byte known
  prefix, validates SSID length, and leaves any extension bytes opaque. The
  pinned driver uses a fixed-size `rt_wlan_info` for scan reports; no meaning
  is assumed for the additional bytes. The scan worker drains bounded batches
  only after validated pending indications, drains already-announced packets
  after SCAN_DONE, and fails on timeout with packets still pending. No packet
  payload or network identifier is logged.
- Complete native suite: **82/82 passed**. Builds passed: `rt_spark_wifi_poc`
  and `rt_spark_wifi_poc_slow` each used 36,976 B RAM / 22,960 B flash;
  `rt_spark_wifi_scan` used 36,976 B RAM / 24,060 B flash; `rt_spark` used
  36,508 B RAM / 32,468 B flash. No project-source warnings appeared in these
  build outputs. No board flash, commit or push.
- At this checkpoint, a controlled diagnostic hardware run was still pending;
  the later successful board result above supersedes that next step. Do not
  infer JOIN or Wi-Fi association from scan success.

## Session 04: station-mode protocol and scan support
- The first research-only audit was blocked. Subsequent evidence from RT-Thread
  v4.0.3 `wlan_dev.h`, an independent Rust JOIN-layout reference, and an ARM
  GCC 7.2.1 layout probe established a candidate serializer ABI. The probe
  measured `rt_wlan_mode_t` as 1 byte, `rt_wlan_info` as 60 bytes, and
  `rw007_ap_info_value` as 92 bytes with the field offsets recorded in
  `docs/wifi/rw007-poc.md`. Installed-module compiler/firmware compatibility
  remains unverified.
- Added explicit SET_MODE, JOIN and SCAN serializers, bounded callback parsing
  for station events and scan reports, unknown-event handling, connection
  state helpers, and a 16-AP scan summary cap. JOIN encoder supports open or
  WPA2 AES only and passwords of 8–31 printable ASCII bytes; JOIN is not sent
  by the demo and no credentials are stored or logged.
- Added opt-in `rt_spark_wifi_scan` (SPI2 `/128`), which requests station mode
  then a bounded read-only scan. The regular PoC and default release paths do
  not start scans. At the implementation checkpoint the scan was not yet
  hardware-verified; the user-reported result above now verifies it. JOIN and
  network services remain unverified.
- Validation: native tests **76/76 passed**. `rt_spark_wifi_poc` and
  `rt_spark_wifi_poc_slow` passed at 36,968 B RAM / 22,072 B flash each;
  `rt_spark_wifi_scan` passed at 36,968 B RAM / 22,984 B flash; `rt_spark`
  passed at 36,508 B RAM / 32,468 B flash. Three existing unused-parameter
  warnings were reported in an earlier full build from STM32CubeF4
  `stm32f4xx_hal_flash_ex.c`; the final incremental builds emitted no warnings.
- Baseline `dd2f7ec` was pushed; this worktree retains the three documentation
  edits that were present at task start. No upload, commit or push occurred.
  AP3216C glitch remains open; ML and fold 5 were untouched.
- The next action at this earlier checkpoint was a read-only scan; the newer
  hardware-verified result above supersedes it. Do not infer association from
  scan success.

## Session 03 Stage 1: RW007 identification
- Current branch `feature/wifi-rw007-poc`; the reviewed milestone is committed
  as `dd2f7ec` and pushed to `origin/feature/wifi-rw007-poc`. The isolated PoC remains
  separate from default `rt_spark`; no networking or boot-pin changes were made.
  The /128 image was uploaded and verified in the prior user-authorized upload
  step; this finalization task did not flash firmware.
- Reference remains pinned to 94df57f856bc2e8661022a379aa1c3d6a3bc5149
  (Apache-2.0). Module identity and installed firmware are still unconfirmed.
- Earlier /128 diagnostic evidence: initial phase-1 RX was all zero and
  BAD_HEADER. Active diagnostic poll 1 (sequence 2) returned a valid phase-3
  header with matching magic and sequence field 0. Poll 2 (also sequence 2)
  returned a recognizable phase-4 header echoing 2, while original INIT used
  sequence 1. The polls never performed phase 2; identification failed. This
  evidence is recorded in [wifi/rw007-poc.md](wifi/rw007-poc.md).
- The bounded recovery implementation removes those active diagnostic polls.
  Each logical command allocates one sequence and makes at most three full
  bounded attempts with the same sequence and packet. Later user-provided logs
  confirm successful INIT and GET_SN exchanges using this path. Invalid phase
  3 never proceeds to phase 2; phase 4 must echo the sequence. Payload and
  padded RX lengths, reset sequence and boot selection remain protected.
- Compact phase headers, stage, sequence, HAL status, IRQ snapshots and ticks
  are stored in a fixed three-attempt RAM trace. Failure/retry traces enter the
  USART1 queue only after CS and mutex release; each queue wait is capped at
  20 ms. Trace and queue losses are counted. The initial implementation was
  unflashed at that checkpoint; subsequent user logs confirm INIT, GET_SN and
  GET_VSR. No content bytes are logged.
- Checks for this revision: native suite 52/52 passed. `rt_spark_wifi_poc`,
  `rt_spark_wifi_poc_slow` and `rt_spark` builds passed; see the Wi-Fi report for
  actual memory totals and warnings. No commit or push.
- AP3216C glitch remains OPEN. Sensor/audio/ML implementations are preserved;
  fold 5 and independent classifier hardware evaluation were untouched.

### Final user-verified identification result
- Hardware report at SPI2 /128 (328125 Hz): INIT attempt 1 received an all-zero
  header and returned BAD_HEADER. Attempt 2 succeeded using the same transaction
  sequence; `cmd=0 result=OK submit_seq=1 response_seq=2`.
- GET_SN `cmd=4` returned OK with 32 validated bytes; its contents were not
  logged. GET_VSR `cmd=5` returned OK with 24 bytes.
- Final report: `state=IDENTIFIED error=OK ready=1 IRQ=22 heap=23976 min=23976
  HWM=482 dropped=4 trace_lost=0 trace_overflow=0`.
- `IDENTIFIED` confirms the PoC's bounded identity queries and local response
  validation only. It does not establish Wi-Fi association, DHCP, TCP, TLS or
  internet/backend connectivity. The AP3216C glitch remains open.
- Software checks for this documentation/verification milestone: native suite
  68/68 passed; `rt_spark_wifi_poc`, `rt_spark_wifi_poc_slow`, and `rt_spark`
  builds passed without warnings. Memory: PoC 36,956 B RAM / 21,336 B flash;
  slow PoC same; release 36,508 B RAM / 32,468 B flash. `git diff --check`
  passed. No firmware was flashed during this task.

## Repository handoff and pending work
- Handoff: [PROJECT_HANDOFF.md](PROJECT_HANDOFF.md); Phase 4 Step 1 completed
  in commit 51b4a71, feat(ml): add ESC-50 data pipeline and MFCC baseline.
- feature/ml-pipeline has been successfully pushed to GitHub. At the pre-commit check, the live remote
  branch and origin/feature/ml-pipeline both matched local HEAD at
  51b4a71d27f7d94be5b96f1b77e66a743010b5c6 (0 ahead / 0 behind).
- Working directory was the repository root; worktree clean before the initial handoff draft,
  with no unmerged entries. Final documentation review approved on 2026-12-05
  for a commit and push containing only PROJECT_HANDOFF.md and PROGRESS.md.
  No implementation changes, model training, fold-5 evaluation or board upload.
- Step 1 evidence remains 11 passing unit tests and the recorded fold-4
  baseline metrics below; checks were not rerun for this documentation task.
- Fold 5 stays sealed for evaluation until final model selection, preprocessing,
  threshold and event-rule decisions are frozen. Prior access was limited to
  integrity/count auditing; no held-out predictions or metrics.
- Still open: AP3216C sensor glitch; RW007 DHCP/TCP network testing; CNN result
  review; independent hardware classifier testing; backend; Android application;
  firmware integration. Step 2B requires separate approval; fold 5 remains sealed.
- Independent hardware classifier testing requires at least 20 unique unseen cry
  clips and 20 unique unseen non-cry clips captured through the board, with the
  model and threshold frozen. Sources must be absent from prior training,
  validation and classifier experiments; repeated playback/crops/augmentations
  do not count as unique clips. Keep this set separate from ESC-50 fold 5.

## Status table
| Item | Status (not started / in progress / works on board / blocked) | Evidence |
|---|---|---|
| Stage 1 bring-up | works on board (user-verified) | SYSCLK=168000000 Hz, USART1 log at 115200, PF12 red LED blink at 1 Hz, and uptime counter matched a stopwatch. |
| Stage 2 FreeRTOS | works on board (user-verified) | User verified a 5+ minute soak at 301 s and 426 s: 1000 ticks/s, LED toggles every 500 ms, free/min heap both constant at 10784 B, stack HWM LED=204 and log=312 words. |
| Phase 2 Stage A software I2C probe | works on board (user-verified) | User verified 0x38 ACK, idle SCL=1/SDA=1, SCL half-period=5 us, and transaction duration=126 us. |
| Phase 2 Stage B AHT21 driver | works on board (user-verified) | User verified on the board; firmware build and 6 native tests passed at implementation. |
| ICM-20608-G | works on board (user-verified) | User verified on the board; I2C2 sensor build and 15 native tests passed after AP3216C decoding correction. |
| AP3216C | decoding fixed, channels distinct; OPEN ISSUE: in a closed dark box about half of the samples showed ALS +256 counts, prox +16 and ir +4 together (likely a read/latch problem, unconfirmed). A debug build exists: `pio run -e rt_spark_ap3216c_debug`, not yet flashed. To revisit before final testing. | User reported the paired channel offsets in the closed dark box; raw-register diagnostic build is available but not yet flashed. |
| Phase 3 Stage A I2S3 + ES8388 bring-up | works on board (user-verified) | ES8388 READY; 50/50 DMA callbacks/s, overrun=0, Fs=16000.600 Hz; quiet floor about +/-100 counts, claps up to +/-6000, R is inverted copy of L. |
| Phase 3 Stage B audio features + WAV dump | works on board (user-verified) | User saved 32000-byte PCM clips for clap, quiet-room, speech, music and cry-phone; quiet per-second RMS about 20-27 counts. |
| RW007 SPI / identification, scan and association state | works on board (user-verified) | SPI2 /128 at 328125 Hz; INIT attempt 1 all-zero BAD_HEADER, attempt 2 success using sequence 1; GET_SN=32 bytes; GET_VSR=24 bytes; scan completed with 9 APs. User later observed `ASSOCIATED error=OK` unchanged for five minutes on the previously flashed JOIN diagnostic. DHCP/IP, TCP, TLS and backend connectivity remain unverified. |
| Hardware pin verification | in progress | User-confirmed HW V1.1 and Stage 1 PA9/PA10 USART1 and PF12 red LED behavior; remaining pin mappings are schematic-confirmed, not physically exercised. |
| Hardware documentation | in progress | `docs/hardware-facts.md` records schematic mappings separately from user-confirmed physical facts. |

## Phase 3 Stage A audio bring-up
- I2S3 master TX generates clocks at a calculated 16000.601 Hz (+37.6 ppm
  relative to 16 kHz, excluding HSE tolerance); I2S3ext receives microphone
  data through circular DMA. DMA1 Stream 2 Channel 2 and Stream 5 Channel 0
  use priority 6, which is below the FreeRTOS syscall threshold for safe ISR
  notifications. I2S3 starts before ES8388 initialization.
- ES8388 is configured as an ADC-only slave: differential LINPUT1-RINPUT1,
  +24 dB PGA, 0 dB ADC digital volume, 16-bit I2S, 256x MCLK, and shared
  LRCK. Every register write is read back; mismatches produce AUDIO_FAULT.
  Microphone bias is supplied externally by the board schematic.
- The DMA buffers occupy 2560 B total in normal SRAM (1280 B each for RX and
  silent TX clock data). The audio task discards the first 500 ms after codec
  setup and queues one-second status, callback, overrun, sample-rate,
  per-channel min/max, heap, and stack records for the log task. Stage B adds
  incremental left-channel features after the initial 500 ms settle period.
- User verified on board: ES8388 READY, 50 half and 50 full DMA callbacks per second,
  overrun=0, and Fs=16000.600 Hz. Quiet noise floor was about +/-100 counts;
  claps reached +/-6000 counts. R was an inverted copy of L.
- Status: works on board (user-verified); no upload performed by this task.

## Phase 3 Stage B audio features and WAV dump
- Per-second left-channel features use an incremental accumulator fed from
  each 10 ms DMA half: integer DC mean, peak/RMS after DC removal, and count
  of samples with absolute value >=32700. Accumulator state is reset each
  second; no one-second sample array is used for feature calculation. The log
  keeps min/max for both left and right channels.
- In `rt_spark_audio_wav` only, RIGHT button PC4 uses an internal pull-up and
  30 ms debounce. Each press captures exactly 16,000 left-channel PCM16
  samples (32,000 bytes) into a static SRAM buffer. The log task serializes
  `WAVBEGIN 32000`, raw samples, and `WAVEND` while pausing ordinary USART1
  output. Missed DMA halves abort an in-progress clip rather than writing a
  discontinuous file.
- The feature is manual, compile-time opt-in and bounded to one second per
  press. Audio clips go to the user's PC; `data/` is ignored by Git. No
  automatic or continuous raw audio capture is enabled.
- The WAV environment requests 921600 baud. At the 84 MHz APB2 clock, HAL's
  USART BRR is 91, giving 923076.9 baud (+0.1603%). The 115200 fallback gives
  115226.3 baud (+0.0229%).
- `wav_header.c` builds the 44-byte PCM mono/16 kHz/16-bit header and is tested
  against expected bytes generated with Python's `wave` module. The PC tool is
  `tools/capture_wav.py`; install `pyserial` and close PlatformIO Monitor while
  capturing.
- Status: works on board (user-verified): 32000-byte PCM clips saved for clap, quiet-room, speech, music and cry-phone; quiet RMS about 20-27 counts. No upload performed by this documentation task.

## ES8388 register verification follow-up
- The board's 0x0F readback (`0x20`) is consistent with the datasheet's
  Register 15 / ADC Control 7 definition: bit 5 enables ADC soft-ramp, bit 2
  controls ADC mute, while bit 4 is not assigned in the bitfield table. The
  startup guide's recording sequence writes `0x30` for ADC unmute. Verification
  now masks only the undocumented bit 4 (`0xEF`) and leaves the write value
  unchanged.
- Initialization records write/readback/match for every configured write,
  continues through mismatches, then has the log task print the complete
  table. Release builds fault on mismatches. `rt_spark_audio_debug` reports a
  warning and continues I2S/DMA/stat collection for readback-only mismatches.
- At implementation: code updated, not tested on board; audio Stages A/B subsequently verified by the user. No upload performed by this documentation task.

## Stage 2 implementation session
- What changed: Added FreeRTOS Kernel V10.3.1 under `lib/FreeRTOS-Kernel/`, its configuration and app tasks, reset-cause decoding/clearing, mutex-serialized USART logging, FreeRTOS interrupt-handler mapping, and Stage 2 README instructions.
- Command: `pio run -e rt_spark` (no upload).
- Actual result, last 30 lines:
  ```text
  Compiling .pio\build\rt_spark\FrameworkHALDriver\Src\stm32f4xx_ll_usart.o
  Compiling .pio\build\rt_spark\FrameworkHALDriver\Src\stm32f4xx_ll_usb.o
  Compiling .pio\build\rt_spark\FrameworkHALDriver\Src\stm32f4xx_ll_utils.o
  Compiling .pio\build\rt_spark\src\app_tasks.o
  Compiling .pio\build\rt_spark\src\clock_config.o
  Compiling .pio\build\rt_spark\src\main.o
  Compiling .pio\build\rt_spark\src\stm32f4xx_it.o
  Compiling .pio\build\rt_spark\src\usart1_log.o
  Compiling .pio\build\rt_spark\liba1a\FreeRTOS-Kernel\croutine.o
  Compiling .pio\build\rt_spark\liba1a\FreeRTOS-Kernel\event_groups.o
  Compiling .pio\build\rt_spark\liba1a\FreeRTOS-Kernel\list.o
  Compiling .pio\build\rt_spark\liba1a\FreeRTOS-Kernel\portable\GCC\ARM_CM4F\port.o
  Compiling .pio\build\rt_spark\liba1a\FreeRTOS-Kernel\portable\MemMang\heap_4.o
  Compiling .pio\build\rt_spark\liba1a\FreeRTOS-Kernel\queue.o
  Compiling .pio\build\rt_spark\liba1a\FreeRTOS-Kernel\stream_buffer.o
  Compiling .pio\build\rt_spark\liba1a\FreeRTOS-Kernel\tasks.o
  Compiling .pio\build\rt_spark\liba1a\FreeRTOS-Kernel\timers.o
  Compiling .pio\build\rt_spark\FrameworkCMSISDevice\gcc\startup_stm32f407xx.o
  Compiling .pio\build\rt_spark\FrameworkCMSISDevice\system_stm32f4xx.o
  Archiving .pio\build\rt_spark\libFrameworkCMSISDevice.a
  Indexing .pio\build\rt_spark\libFrameworkCMSISDevice.a
  Archiving .pio\build\rt_spark\liba1a\libFreeRTOS-Kernel.a
  Indexing .pio\build\rt_spark\liba1a\libFreeRTOS-Kernel.a
  Linking .pio\build\rt_spark\firmware.elf
  Checking size .pio\build\rt_spark\firmware.elf
  Advanced Memory Usage is available via "PlatformIO Home > Project Inspect"
  RAM:   [=         ]  13.0% (used 17024 bytes from 131072 bytes)
  Flash: [          ]   1.4% (used 15076 bytes from 1048576 bytes)
  Building .pio\build\rt_spark\firmware.bin
  ========================= [SUCCESS] Took 5.71 seconds =========================
  ```

## Stage 2 hardware verification and reset-log update
- User verified the FreeRTOS behavior on hardware during a 5+ minute soak at 301 s and 426 s. Tick rate remained 1000 ticks/s, LED toggled every 500 ms, free heap and minimum-ever free heap remained 10784 B, and stack high-water marks were LED=204 words and log=312 words.
- The reset observed around 426 s was caused by the user unplugging USB; the user confirmed a USB power cycle, not a firmware fault. The POR reset flag was not observed; see the open item below.
- The boot-decoded reset cause is now retained and appended to each periodic log line as `reset=<cause>`.
- Build command: `pio run -e rt_spark` (no upload).
- Actual result, last 30 lines:
  ```text
  Processing rt_spark (platform: ststm32@20.0.0; framework: stm32cube; board: rt_spark_f407zg)
  --------------------------------------------------------------------------------
  Verbose mode can be enabled via `-v, --verbose` option
  CONFIGURATION: https://docs.platformio.org/page/boards/ststm32/rt_spark_f407zg.html
  PLATFORM: ST STM32 (20.0.0) > RT-Spark STM32F407ZG
  HARDWARE: STM32F407ZGT6 168MHz, 128KB RAM, 1MB Flash
  DEBUG: Current (stlink) External (stlink)
  PACKAGES:
   - framework-stm32cubef4 @ 1.28.3
   - tool-ldscripts-ststm32 @ 0.3.0
   - tool-openocd @ 3.1200.7 (12.0)
   - toolchain-gccarmnoneeabi @ 1.70201.0 (7.2.1)
  LDF: Library Dependency Finder -> https://bit.ly/configure-pio-ldf
  LDF Modes: Finder ~ chain, Compatibility ~ soft
  Found 60 compatible libraries
  Scanning dependencies...
  Dependency Graph
  |-- FreeRTOS-Kernel @ 10.3.1
  Building in release mode
  Compiling .pio\build\rt_spark\src\app_tasks.o
  Compiling .pio\build\rt_spark\src\main.o
  Linking .pio\build\rt_spark\firmware.elf
  Checking size .pio\build\rt_spark\firmware.elf
  Advanced Memory Usage is available via "PlatformIO Home > Project Inspect"
  RAM:   [=         ]  13.1% (used 17120 bytes from 131072 bytes)
  Flash: [          ]   1.5% (used 15248 bytes from 1048576 bytes)
  Building .pio\build\rt_spark\firmware.bin
  ========================= [SUCCESS] Took 3.97 seconds =========================
  ```

## Phase 2 Stage A software I2C probe
- Added `include/swi2c.h`, `src/swi2c.c`, and a temporary once-per-second AHT21 address probe task. The task reports ACK/NACK, idle PE0/PE1 levels, measured SCL half-period, and transaction duration through the existing log queue.
- The bus uses open-drain outputs, DWT cycle-count delays, bounded clock stretching, and suspends/resumes the FreeRTOS scheduler around each transaction. The Stage B retry policy (3 total attempts per cycle, about 50 ms apart) is recorded in a source comment.
- At initial implementation: written, not tested on board. Subsequently verified by the user as recorded below. Build command: `pio run -e rt_spark` (no upload).
- Actual result, last 30 lines:
  ```text
  Compiling .pio\build\rt_spark\FrameworkHALDriver\Src\stm32f4xx_ll_usb.o
  Compiling .pio\build\rt_spark\FrameworkHALDriver\Src\stm32f4xx_ll_utils.o
  Compiling .pio\build\rt_spark\src\app_tasks.o
  Compiling .pio\build\rt_spark\src\clock_config.o
  Compiling .pio\build\rt_spark\src\main.o
  Compiling .pio\build\rt_spark\src\stm32f4xx_it.o
  Compiling .pio\build\rt_spark\src\swi2c.o
  Compiling .pio\build\rt_spark\src\usart1_log.o
  Compiling .pio\build\rt_spark\liba1a\FreeRTOS-Kernel\croutine.o
  Compiling .pio\build\rt_spark\liba1a\FreeRTOS-Kernel\event_groups.o
  Compiling .pio\build\rt_spark\liba1a\FreeRTOS-Kernel\list.o
  Compiling .pio\build\rt_spark\liba1a\FreeRTOS-Kernel\portable\GCC\ARM_CM4F\port.o
  Compiling .pio\build\rt_spark\liba1a\FreeRTOS-Kernel\portable\MemMang\heap_4.o
  Compiling .pio\build\rt_spark\liba1a\FreeRTOS-Kernel\queue.o
  Compiling .pio\build\rt_spark\liba1a\FreeRTOS-Kernel\stream_buffer.o
  Compiling .pio\build\rt_spark\liba1a\FreeRTOS-Kernel\tasks.o
  Compiling .pio\build\rt_spark\liba1a\FreeRTOS-Kernel\timers.o
  Compiling .pio\build\rt_spark\FrameworkCMSISDevice\gcc\startup_stm32f407xx.o
  Compiling .pio\build\rt_spark\FrameworkCMSISDevice\system_stm32f4xx.o
  Archiving .pio\build\rt_spark\libFrameworkCMSISDevice.a
  Archiving .pio\build\rt_spark\liba1a\libFreeRTOS-Kernel.a
  Indexing .pio\build\rt_spark\liba1a\libFreeRTOS-Kernel.a
  Indexing .pio\build\rt_spark\libFrameworkCMSISDevice.a
  Linking .pio\build\rt_spark\firmware.elf
  Checking size .pio\build\rt_spark\firmware.elf
  Advanced Memory Usage is available via "PlatformIO Home > Project Inspect"
  RAM:   [=         ]  13.1% (used 17128 bytes from 131072 bytes)
  Flash: [          ]   1.6% (used 16336 bytes from 1048576 bytes)
  Building .pio\build\rt_spark\firmware.bin
  ========================= [SUCCESS] Took 6.02 seconds =========================
  ```

## Phase 2 Stage A hardware verification and Stage B implementation
- User verified Stage A on the board: address 0x38 ACK, idle SCL=1 and SDA=1, measured half-period 5 us, and transaction duration 126 us.
- Stage B adds the AHT21 driver, hardware-independent CRC/frame conversion and signed temperature formatting, an 8-record sensor queue with retries/fault recovery, and native unit tests. At implementation: written, not tested on board; AHT21 subsequently verified by the user.
- The retry policy is 3 attempts total per cycle, about 50 ms apart. After a failed cycle the task reports SENSOR_FAULT and retries every 10 s until recovery.
- Native tests: `pio test -e native`; all 6 tests passed:
  ```text
  test\test_aht21\test_main.c:107: test_python_reference_frame [PASSED]
  test\test_aht21\test_main.c:108: test_bad_crc_is_rejected [PASSED]
  test\test_aht21\test_main.c:109: test_busy_frame_with_valid_crc_is_rejected [PASSED]
  test\test_aht21\test_main.c:110: test_zero_raw_values [PASSED]
  test\test_aht21\test_main.c:111: test_maximum_raw_values_are_bounded [PASSED]
  test\test_aht21\test_main.c:112: test_negative_temperature_and_minus_zero_format [PASSED]
  ================== 6 test cases: 6 succeeded in 00:00:01.621 ==================
  ```
- Firmware build: `pio run -e rt_spark` (no upload), successful last 30 lines:
  ```text
  Processing rt_spark (platform: ststm32@20.0.0; framework: stm32cube; board: rt_spark_f407zg)
  --------------------------------------------------------------------------------
  Verbose mode can be enabled via `-v, --verbose` option
  CONFIGURATION: https://docs.platformio.org/page/boards/ststm32/rt_spark_f407zg.html
  PLATFORM: ST STM32 (20.0.0) > RT-Spark STM32F407ZG
  HARDWARE: STM32F407ZGT6 168MHz, 128KB RAM, 1MB Flash
  DEBUG: Current (stlink) External (stlink)
  PACKAGES:
   - framework-stm32cubef4 @ 1.28.3
   - tool-ldscripts-ststm32 @ 0.3.0
   - tool-openocd @ 3.1200.7 (12.0)
   - toolchain-gccarmnoneeabi @ 1.70201.0 (7.2.1)
  LDF: Library Dependency Finder -> https://bit.ly/configure-pio-ldf
  LDF Modes: Finder ~ chain, Compatibility ~ soft
  Found 61 compatible libraries
  Scanning dependencies...
  Dependency Graph
  |-- FreeRTOS-Kernel @ 10.3.1
  Building in release mode
  Compiling .pio\build\rt_spark\src\aht21.o
  Checking size .pio\build\rt_spark\firmware.elf
  Advanced Memory Usage is available via "PlatformIO Home > Project Inspect"
  RAM:   [=         ]  13.1% (used 17168 bytes from 131072 bytes)
  Flash: [          ]   1.7% (used 17796 bytes from 1048576 bytes)
  ========================= [SUCCESS] Took 1.86 seconds =========================

  Environment    Status    Duration
  -------------  --------  ------------
  rt_spark       SUCCESS   00:00:01.858
  ========================= 1 succeeded in 00:00:01.980 =========================
  ```

## Stage 1 bring-up session summary
- What changed (files added/modified): Added `platformio.ini`, `board/rt_spark_f407zg.json`, `include/stm32f4xx_hal_conf.h`, `include/clock_config.h`, `include/usart1_log.h`, `src/clock_config.c`, `src/stm32f4xx_it.c`, `src/usart1_log.c`, and `src/main.c`; updated `README.md` and this file.
- Commands I ran or you asked me to run: `pio run -e rt_spark` (twice; the first attempt reported missing `url` and `vendor` in the custom board JSON, which were added before the successful build).
- Actual results (paste real build/flash/serial output, do not summarize or invent):
  First build attempt (local absolute path redacted):
  ```text
  UserSideException: Please specify name, url and vendor fields for
  [repository root]\board\rt_spark_f407zg.json
  PIO_EXIT_CODE=1
  ```
  Successful build, last 30 lines:
  ```text
  Compiling .pio\build\rt_spark\FrameworkHALDriver\Src\stm32f4xx_ll_fmpi2c.o
  Compiling .pio\build\rt_spark\FrameworkHALDriver\Src\stm32f4xx_ll_fsmc.o
  Compiling .pio\build\rt_spark\FrameworkHALDriver\Src\stm32f4xx_ll_gpio.o
  Compiling .pio\build\rt_spark\FrameworkHALDriver\Src\stm32f4xx_ll_i2c.o
  Compiling .pio\build\rt_spark\FrameworkHALDriver\Src\stm32f4xx_ll_lptim.o
  Compiling .pio\build\rt_spark\FrameworkHALDriver\Src\stm32f4xx_ll_pwr.o
  Compiling .pio\build\rt_spark\FrameworkHALDriver\Src\stm32f4xx_ll_rcc.o
  Compiling .pio\build\rt_spark\FrameworkHALDriver\Src\stm32f4xx_ll_rng.o
  Compiling .pio\build\rt_spark\FrameworkHALDriver\Src\stm32f4xx_ll_rtc.o
  Compiling .pio\build\rt_spark\FrameworkHALDriver\Src\stm32f4xx_ll_sdmmc.o
  Compiling .pio\build\rt_spark\FrameworkHALDriver\Src\stm32f4xx_ll_spi.o
  Compiling .pio\build\rt_spark\FrameworkHALDriver\Src\stm32f4xx_ll_tim.o
  Compiling .pio\build\rt_spark\FrameworkHALDriver\Src\stm32f4xx_ll_usart.o
  Compiling .pio\build\rt_spark\FrameworkHALDriver\Src\stm32f4xx_ll_usb.o
  Compiling .pio\build\rt_spark\FrameworkHALDriver\Src\stm32f4xx_ll_utils.o
  Compiling .pio\build\rt_spark\src\clock_config.o
  Compiling .pio\build\rt_spark\src\main.o
  Compiling .pio\build\rt_spark\src\stm32f4xx_it.o
  Compiling .pio\build\rt_spark\src\usart1_log.o
  Compiling .pio\build\rt_spark\FrameworkCMSISDevice\gcc\startup_stm32f407xx.o
  Compiling .pio\build\rt_spark\FrameworkCMSISDevice\system_stm32f4xx.o
  Archiving .pio\build\rt_spark\libFrameworkCMSISDevice.a
  Indexing .pio\build\rt_spark\libFrameworkCMSISDevice.a
  Linking .pio\build\rt_spark\firmware.elf
  Checking size .pio\build\rt_spark\firmware.elf
  Advanced Memory Usage is available via "PlatformIO Home > Project Inspect"
  RAM:   [          ]   0.2% (used 304 bytes from 131072 bytes)
  Flash: [          ]   0.7% (used 7820 bytes from 1048576 bytes)
  Building .pio\build\rt_spark\firmware.bin
  ========================= [SUCCESS] Took 9.23 seconds =========================
  ```
  No upload or serial output: not run. The successful build also emitted three non-fatal `-Wunused-parameter` warnings for `Banks` in the cached STM32CubeF4 `stm32f4xx_hal_flash_ex.c`.

## Verified vs unverified
- VERIFIED on hardware by user: Board silkscreen HW V1.1; onboard microphone, LED matrix, LCD, and Wi-Fi module are physically present. Stage 1 is works on board (user-verified): SYSCLK reported 168000000 Hz, USART1 boot/reset log observed, PF12 red LED blinked at 1 Hz, and the uptime counter matched a stopwatch.
- Stage 1 serial output recorded from the user:
  ```text
  RT-Spark Stage 1 boot | SYSCLK=168000000 Hz | HAL=0x01080500
  Reset cause flags: RCC_CSR=0x1E000000
  uptime=1 s ... uptime=20 s
  ```
- Unverified: remaining hardware peripherals and mappings; the Wi-Fi module remains assumed RW007 per schematic.
- Remaining assumptions: schematic values and untested peripheral mappings match this board; the Wi-Fi module remains assumed RW007 per schematic.

## Open questions / blockers
- POR reset flag not observed on board (USB replug reports PIN; likely ST-Link toggles NRST or the 3.3 V rail does not drop long enough). Decoder code covers POR; not hardware-tested.
- Three non-fatal unused-parameter warnings originate in the cached STM32CubeF4 HAL flash-extension source.
- Wi-Fi module identity and behavior are still unconfirmed.

## Resolved items
- Reset cause reporting: decoded POR, PIN, SFT, IWDG, WWDG, BOR and LPWR flags are cleared after capture. The reset seen around 426 s was caused by the user unplugging/replugging USB, not an unexplained firmware reset. This does not verify the POR flag.

## VERIFY pins still unconfirmed
- LCD data address `0x68040000` remains computed and must be verified with a display test.

## Decisions made (and why)
- Use a Spark-1-specific board definition rather than a different vendor board profile.
- Pin the PlatformIO platform and cached framework/tool packages in `platformio.ini`.
- Keep FreeRTOS out of Stage 1; TIM6 supplies the HAL tick, leaving SysTick unused.
- Do not upload or mark hardware behavior verified without user confirmation.
- Keep `.github/copilot-instructions.md` and `docs/hardware-facts.md` as the instruction and hardware-facts paths.

## Next recommended step
After separate approval, implement a dedicated opt-in JOIN milestone using
the existing explicit 92-byte encoder. Use a verified ignored local credential
file and tracked example only, preserve the scan callback handler, and
distinguish JOIN acknowledgement from a validated CONNECT callback. Handle
CONNECT_FAIL, DISCONNECT and a bounded timeout without automatic retry loops.
Keep DHCP, TCP and TLS out of the association test. The scan result above does
not establish association or network connectivity. AP3216C remains open; no
ML work, Step 2B or fold-5 evaluation is authorized.

## Phase 2 Stage 2 I2C2 sensors implementation
- Added the shared 100 kHz I2C2 bus on PF0/PF1 AF4, 50 ms mutex timeout, bounded transfers, and recovery with up to nine SCL pulses, STOP, I2C2 peripheral reset, HAL re-init, and AF4 restoration.
- Added AP3216C reset/configuration and ALS range readback, burst read of IR/ALS/proximity registers, and explicit IR overflow status. Lux uses range 1 at 0.36 lux/count. ICM-20608-G checks WHO_AM_I=0xAF, logs an unexpected actual value, configures +/-2 g and +/-250 dps, and reads a 14-byte burst beginning at 0x3B.
- Added a combined 100 ms polling task (ICM each cycle; AP3216C every fifth), publishing an 8-record queue every 500 ms with board-motion latch and drop count. PG12/PG13 are unused. Missing or invalid sensor data remains a fault status.
- At implementation: written, not tested on board. ICM-20608-G subsequently verified by the user; AP3216C dark-box glitch remains open. No upload was performed.
- Native command: `pio test -e native`; all 10 tests passed:
  ```text
  test\test_aht21\test_main.c:107: test_python_reference_frame [PASSED]
  test\test_aht21\test_main.c:108: test_bad_crc_is_rejected [PASSED]
  test\test_aht21\test_main.c:109: test_busy_frame_with_valid_crc_is_rejected [PASSED]
  test\test_aht21\test_main.c:110: test_zero_raw_values [PASSED]
  test\test_aht21\test_main.c:111: test_maximum_raw_values_are_bounded [PASSED]
  test\test_aht21\test_main.c:112: test_negative_temperature_and_minus_zero_format [PASSED]
  test\test_sensor_math\test_main.c:56: test_tilt_reference_vectors [PASSED]
  test\test_sensor_math\test_main.c:57: test_zero_vector_is_invalid [PASSED]
  test\test_sensor_math\test_main.c:58: test_lux_range_one_upper_bound [PASSED]
  test\test_sensor_math\test_main.c:59: test_movement_trigger_and_hysteresis_clear [PASSED]
  ================= 10 test cases: 10 succeeded in 00:00:02.978 =================
  ```
- Firmware command: `pio run -e rt_spark` (no upload), successful last 30 lines:
  ```text
  Processing rt_spark (platform: ststm32@20.0.0; framework: stm32cube; board: rt_spark_f407zg)
  --------------------------------------------------------------------------------
  Verbose mode can be enabled via `-v, --verbose` option
  CONFIGURATION: https://docs.platformio.org/page/boards/ststm32/rt_spark_f407zg.html
  PLATFORM: ST STM32 (20.0.0) > RT-Spark STM32F407ZG
  HARDWARE: STM32F407ZGT6 168MHz, 128KB RAM, 1MB Flash
  DEBUG: Current (stlink) External (stlink)
  PACKAGES:
   - framework-stm32cubef4 @ 1.28.3
   - tool-ldscripts-ststm32 @ 0.3.0
   - tool-openocd @ 3.1200.7 (12.0)
   - toolchain-gccarmnoneeabi @ 1.70201.0 (7.2.1)
  LDF: Library Dependency Finder -> https://bit.ly/configure-pio-ldf
  LDF Modes: Finder ~ chain, Compatibility ~ soft
  Found 61 compatible libraries
  Scanning dependencies...
  Dependency Graph
  |-- FreeRTOS-Kernel @ 10.3.1
  Building in release mode
  Compiling .pio\build\rt_spark\src\app_tasks.o
  Compiling .pio\build\rt_spark\src\i2c2_sensor_task.o
  Compiling .pio\build\rt_spark\src\i2c2_sensors.o
  Linking .pio\build\rt_spark\firmware.elf
  Checking size .pio\build\rt_spark\firmware.elf
  Advanced Memory Usage is available via "PlatformIO Home > Project Inspect"
  RAM:   [=         ]  13.2% (used 17264 bytes from 131072 bytes)
  Flash: [          ]   2.2% (used 23308 bytes from 1048576 bytes)
  Building .pio\build\rt_spark\firmware.bin
  ========================= [SUCCESS] Took 2.46 seconds =========================
  Environment    Status    Duration
  -------------  --------  ------------
  rt_spark       SUCCESS   00:00:02.458
  ========================= 1 succeeded in 00:00:02.458 =========================
  ```

## AP3216C register decode correction and heap increase
- Datasheet review found IR is 10-bit: `IR=(IR_H<<2)|(IR_L&0x03)` from 0x0A/0x0B, with IR_OF at 0x0A bit 7. ALS is 16-bit little-endian from 0x0C/0x0D; the prior ALS byte order was correct. PS is 10-bit: `PS=((PS_H&0x3F)<<4)|(PS_L&0x0F)` from 0x0E/0x0F. The prior code treated IR as a full little-endian 16-bit word and used PS flag/reserved bits as measurement data. Overflow flags are recognized at 0x0A bit 7 and 0x0E/0x0F bit 6. The datasheet marks IR/PS invalid; ALS is also suppressed on overflow per the projectâ€™s requested fail-closed behavior.
- Moved AP3216C raw-byte decoding into HAL-free `SensorMath_DecodeAP3216C`; added distinct-channel, overflow, maximum, and zero-frame tests. Extended tilt, lux, movement-trigger, and movement-clear boundary tests.
- Raised `configTOTAL_HEAP_SIZE` from 16 KiB to 32 KiB. Firmware reports RAM 33,648 / 131,072 bytes (25.7%) and flash 23,372 / 1,048,576 bytes (2.2%).
- Native command: `pio test -e native`; all 15 tests passed:
  ```text
  test\test_aht21\test_main.c:107: test_python_reference_frame [PASSED]
  test\test_aht21\test_main.c:108: test_bad_crc_is_rejected [PASSED]
  test\test_aht21\test_main.c:109: test_busy_frame_with_valid_crc_is_rejected [PASSED]
  test\test_aht21\test_main.c:110: test_zero_raw_values [PASSED]
  test\test_aht21\test_main.c:111: test_maximum_raw_values_are_bounded [PASSED]
  test\test_aht21\test_main.c:112: test_negative_temperature_and_minus_zero_format [PASSED]
  test\test_sensor_math\test_main.c:146: test_tilt_reference_vectors [PASSED]
  test\test_sensor_math\test_main.c:147: test_zero_vector_is_invalid [PASSED]
  test\test_sensor_math\test_main.c:148: test_lux_range_one_upper_bound [PASSED]
  test\test_sensor_math\test_main.c:149: test_ap3216c_distinct_channels_and_byte_order [PASSED]
  test\test_sensor_math\test_main.c:150: test_ap3216c_overflow_marks_channels_invalid [PASSED]
  test\test_sensor_math\test_main.c:151: test_ap3216c_maximum_channel_values [PASSED]
  test\test_sensor_math\test_main.c:152: test_ap3216c_all_zero_registers [PASSED]
  test\test_sensor_math\test_main.c:153: test_tilt_extreme_inputs_do_not_overflow [PASSED]
  test\test_sensor_math\test_main.c:154: test_movement_trigger_and_hysteresis_clear [PASSED]
  ================= 15 test cases: 15 succeeded in 00:00:02.755 =================
  ```
- Firmware command: `pio run -e rt_spark` (no upload), successful output:
  ```text
  Processing rt_spark (platform: ststm32@20.0.0; framework: stm32cube; board: rt_spark_f407zg)
  --------------------------------------------------------------------------------
  Verbose mode can be enabled via `-v, --verbose` option
  CONFIGURATION: https://docs.platformio.org/page/boards/ststm32/rt_spark_f407zg.html
  PLATFORM: ST STM32 (20.0.0) > RT-Spark STM32F407ZG
  HARDWARE: STM32F407ZGT6 168MHz, 128KB RAM, 1MB Flash
  DEBUG: Current (stlink) External (stlink)
  PACKAGES:
   - framework-stm32cubef4 @ 1.28.3
   - tool-ldscripts-ststm32 @ 0.3.0
   - tool-openocd @ 3.1200.7 (12.0)
   - toolchain-gccarmnoneeabi @ 1.70201.0 (7.2.1)
  LDF: Library Dependency Finder -> https://bit.ly/configure-pio-ldf
  LDF Modes: Finder ~ chain, Compatibility ~ soft
  Found 61 compatible libraries
  Scanning dependencies...
  Dependency Graph
  |-- FreeRTOS-Kernel @ 10.3.1
  Building in release mode
  Checking size .pio\build\rt_spark\firmware.elf
  Advanced Memory Usage is available via "PlatformIO Home > Project Inspect"
  RAM:   [===       ]  25.7% (used 33648 bytes from 131072 bytes)
  Flash: [          ]   2.2% (used 23372 bytes from 1048576 bytes)
  Building .pio\build\rt_spark\firmware.bin
  ========================= [SUCCESS] Took 2.01 seconds =========================
  Environment    Status    Duration
  -------------  --------  ------------
  rt_spark       SUCCESS   00:00:02.013
  ========================= 1 succeeded in 00:00:02.013 =========================
  ```

## AP3216C raw-read diagnostics (written, not tested on board)
- Added `AP3216C_DEBUG_MODE` (default `AP3216C_DEBUG_OFF`) and the opt-in `rt_spark_ap3216c_debug` environment. Its full diagnostic mode logs system register 0x00, interrupt status 0x01 before/after the sample, and raw bytes 0x0A..0x0F. It also compares two consecutive six-byte burst reads with six individual register reads using repeated-start and six STOP-separated reads. Sensor decoding is unchanged.
- Datasheet notes: the 0x0A..0x0F map and flag bits are in the [AP3216C Rev0.86 register map, page 12](https://openhacks.com/uploadsproductos/datasheet_my.pdf#page=12); normal mode 0x03 takes about 112.5 ms in aggregate ([page 14](https://openhacks.com/uploadsproductos/datasheet_my.pdf#page=14)); reading low data latches the matching high byte ([pages 16–17](https://openhacks.com/uploadsproductos/datasheet_my.pdf#page=16)); and the documented combined read uses a repeated START ([page 10](https://openhacks.com/uploadsproductos/datasheet_my.pdf#page=10)). The datasheet does not explicitly promise sequential register auto-increment for a multi-byte read.
- `pio test -e native`: 15/15 tests passed. `pio run -e rt_spark`: succeeded (RAM 33648/131072 bytes, flash 23372/1048576 bytes). `pio run -e rt_spark_ap3216c_debug`: succeeded (RAM 33648/131072 bytes, flash 25668/1048576 bytes). No upload; the diagnostic image is not yet tested on the board.

## Phase 4 Step 1: PC data pipeline and MFCC baseline
- Implemented on feature/ml-pipeline using Python 3.14.0 and a local .venv-ml;
  ml/requirements.txt is pip freeze output from the installed environment.
  ESC50_ROOT is a process environment setting; no personal path or dataset copied
  into tracked files. Outputs are under ignored data/ml/step1/.
- Audited all 2000 ESC-50 clips. Found two original validation/held-out src_file
  overlaps (209698, 234879). With user approval, excluded their two fold-4 clips;
  all effective split overlaps are zero. No duplicate WAV or decoded PCM hashes.
- Train folds 1-3 use all 49 noncry classes: 9850 retained windows (214 cry,
  9636 noncry). Fold 4: 3336 retained windows (68 cry, 3268 noncry).
  Silence threshold RMS <0.0001 full scale after DC removal; all per-class
  silent/incomplete drops and counts are in docs/ml/step1/counts.csv.
- Fold-4-only threshold 0.989038348197937: confusion matrix [[3231,37],[34,34]]
  (noncry/cry order), precision 0.4788732394, recall 0.5, F1 0.4892086331, FPR 0.0113219094.
  Full evidence, limitations and confusers: docs/ml/step1-results.md.
- Checks: python -m unittest discover -s ml/tests -v: 11 tests passed;
  python -m pip check: no broken requirements; python -m ml.step1: completed.
- Fold 5 received integrity/count auditing only; no predictions, model selection,
  training or threshold selection. Step 2 awaits user approval. No board upload.

## Phase 4 Step 2A: CNN development complete, awaiting review
- Base checkpoint da70cd3 on feature/ml-pipeline; no commit or push for this task.
- Separate Python 3.14.0 .venv-cnn, PyTorch 2.15.0+cpu; installation, imports,
  forward/backward and pip check passed. Actual dependencies frozen in
  ml/requirements-cnn.txt. Existing .venv-ml and baseline experiment unchanged.
- All 11 baseline tests passed in both environments; all 20 new CNN tests passed.
  A 64-window folds-1-3-only smoke run passed; smoke weights were deleted.
- Frozen 11705-parameter CNN, seeds 42/137/2026: 49/44/43 epochs, best epochs
  37/32/31, durations 480.858/495.582/466.426 s. Formal run total 1502.462 s.
- Selected seed 2026, threshold 0.2567673921585083. Fold-4 window matrix
  [[3231,37],[26,42]], precision 53.1646%, recall 61.7647%, F1 57.1429%,
  FPR 1.1322%, AP 0.419402. Baseline F1 48.9209%; seed variability remains large.
- Three-consecutive-window rule: clip matrix [[388,2],[2,6]], precision/recall/F1
  75%; 6/8 cry clips detected, 2 false-positive and 2 false-negative clips.
- PC model median/p95 0.333400/0.495365 ms; preprocessing plus model
  1.533750/2.072985 ms, below the 500 ms hop. These are not STM32 timings.
  Checkpoint 51109 bytes, parameter payload 46820 bytes. Backend stays default.
- Saved artifact replay reproduced scores/metrics exactly; 25 SHA-256 hashes
  verified under ignored data/ml/step2a/. No dataset/model/environment tracked.
- Protocol: docs/ml/step2a-plan.md; full metrics, all confusers, tests, benchmark,
  estimates and limitations: docs/ml/step2a-results.md. Results need review;
  no extra experiments were run to improve them.
- Fold 5 stayed sealed: no audio loading, features, predictions or evaluation.
  No independent hardware test-set access, firmware edits, upload or Step 2B.
- AP3216C glitch and RW007 proof of concept remain unresolved. Independent
  hardware classifier testing still requires 20 unique unseen cry and 20 unique
  unseen noncry clips; backend, Android and firmware integration remain pending.

## Step 2A final verification and commit approval
- Verified feature/ml-pipeline at expected HEAD da70cd3 before staging.
- Baseline tests: 11 passed in .venv-ml (0.038 s), 11 in .venv-cnn (0.031 s).
  CNN tests: 20 passed (17.851 s). pip check passed in both environments.
- Confirmed exactly 11705 trainable parameters, training folds 1-3, validation
  fold 4, both approved exclusions, training-only normalization/augmentation,
  and event resets at recording boundaries and missing windows.
- All three checkpoints reproduced saved fold-4 scores and metrics exactly;
  all 25 artifact hashes and experiment source hashes matched. Installed
  pip freeze matched ml/requirements-cnn.txt. No retraining was performed.
- Reviewed all Step 2A files; firmware and baseline implementation unchanged.
  LF/CRLF notices do not indicate whitespace errors; no bulk conversion done.
- User approved commit feat(ml): implement CNN training and fold-4 validation
  and push to origin/feature/ml-pipeline after passing final checks.
- Fold 5 and independent hardware testing remain sealed; AP3216C and RW007
  remain unresolved. No additional tuning, firmware changes, upload or Step 2B.

## Session 03: GET_SN response-parser diagnostics
- User-reported hardware evidence: INIT attempt 1 returned an all-zero phase-3
  header and BAD_HEADER; attempt 2 completed phase 3 and phase 4 with sequence 1,
  then cmd 0 returned OK (0 bytes, stage 5). GET_SN cmd 4 then returned
  BAD_LENGTH (0 bytes, stage 5, reported sequence 4). Its phase-4 header
  advertised 52 bytes; the GET_SN destination capacity at that time was 24.
  A later user-provided parser log confirmed reason 7: outer length 44, type 5,
  command 4, nested value length 32, remote result 0, submit sequence 3 and
  response sequence 4.
- Added stable numeric parser reason codes and a parsed-fields mask, with safe
  bounds checks before reading nested response fields. Rejections still return
  the existing status and copy no partial value. The next capacity-fix entry
  records the new 32-byte GET_SN limit. PoC logs distinguish command-submission
  and response-exchange sequences. Serial-number bytes, MAC addresses and
  response payload bytes are not logged.
- Native tests: **60/60 passed**, including the synthetic consistent 52-byte
  response with 32 value bytes, capacity rejection/canary checks, malformed
  outer/nested/minimum lengths, unavailable-field indicators, exact-capacity
  acceptance, and transport padding at 51/52/53 bytes.
- Builds passed: `rt_spark_wifi_poc` RAM 36,956 B / flash 21,272 B;
  `rt_spark_wifi_poc_slow` RAM 36,956 B / flash 21,272 B; `rt_spark` RAM
  36,508 B / flash 32,468 B. The PoC and release builds reported three unused
  `Banks` parameter warnings in cached STM32Cube HAL flash-extension source;
  no RW007 project-source warnings. The slow incremental build showed no
  warnings.
- The parser diagnostic above was tested on hardware; at that checkpoint the
  32-byte capacity correction below was **not yet tested on hardware**.
  Subsequent user-provided output confirms INIT and GET_SN success; GET_VSR is
  the current unresolved command. No upload, commit, push, networking work, ML
  modification or fold-5 evaluation occurred. AP3216C glitch remains open.

## Session 03: GET_SN 32-byte capacity correction
- Pinned protocol review: GET_SN is command 4 and `rw007_resp` stores `cmd`,
  `len`, `result` then a variable-length value. The observed 52-byte packet
  consists of the 8-byte transport envelope, 12-byte response metadata and
  32-byte value. The upstream `rw007_sn_get(char sn[24])` API and
  `spi_get_data` copy without a destination-capacity check, so the 24-byte API
  buffer is not treated as proof that 32 bytes fit safely.
- The prior PoC worker had `value[25]` and passed capacity 24; its extra byte
  was only enough for a terminator, not the observed value. It now uses an
  opaque 32-byte `uint8_t` destination. `RW_CMD_SN_MAX_VALUE_SIZE=32` is based
  on the confirmed response and enforced inside the parser; values over 32 are
  rejected with reason 11 even if a caller supplies a larger buffer. Values
  are not treated as C strings or printed. Transport maximum and packet checks
  remain 1,528 bytes; phase/sequence checks and bus behavior are unchanged.
- Native suite: **62/62 passed**. New independent fixtures verify the 52-byte
  response with 32 nonzero, non-NUL-terminated bytes, exact-capacity acceptance,
  rejection with a 31-byte destination, rejection of a 33-byte GET_SN value,
  malformed outer/nested lengths, and canary preservation/no partial copy.
- Builds passed: `rt_spark_wifi_poc` RAM 36,956 B / flash 21,288 B;
  `rt_spark_wifi_poc_slow` RAM 36,956 B / flash 21,288 B; `rt_spark` RAM
  36,508 B / flash 32,468 B. Final incremental builds produced no warnings.
- At that checkpoint the capacity correction was written but not tested on
  hardware. Subsequent user-provided output confirms the 32-byte GET_SN success.
  No firmware upload, commit or push occurred at that checkpoint. Full
  identification and networking are not claimed; AP3216C remains open.

## Session 03: GET_VSR capacity and networking roadmap (pre-verification checkpoint)
- User hardware evidence: INIT command 0 succeeded; GET_SN command 4 succeeded
  with a 32-byte value. GET_VSR command 5 returned `BAD_LENGTH reason=7` for a
  structurally consistent 44-byte response: outer length 36, value length 24,
  remote result 0, and caller capacity 16. SPI exchanges and the two-phase
  handshake were working in that run. No response payload was logged.
- Software correction defines `RW_CMD_VERSION_MAX_VALUE_SIZE=24`, based only
  on that observed module response. The physical destination remains 32 bytes;
  command 5 passes a logical capacity of 24. The parser rejects values above
  24 before copying. Version-text validation checks the complete explicit
  length, allows printable ASCII and an optional final NUL, and rejects
  embedded NUL/nonprintable bytes. GET_SN's 32-byte behavior and the generic
  1,528-byte packet bounds are unchanged. At this checkpoint, the correction
  had not yet been hardware-tested; the later verification below supersedes it.
- Added native fixtures for exact 24-byte command-5 acceptance, capacity 23,
  25-byte rejection, non-NUL-terminated binary bytes, text validation,
  malformed outer/nested lengths, no partial copy and canary preservation.
  Existing GET_SN and INIT tests remain in the suite.
- The pinned-reference audit identifies SET_MODE=1, optional SCAN=6, JOIN=7,
  DISCONNECT=9, callback packets, and station Ethernet data type 1. The source
  does not specify portable JOIN/SET_MODE payload layouts, fixed scan callback
  lengths, or a link-status query. DHCP and TCP belong on a host stack such as
  lwIP; backend traffic needs host-side authenticated TLS. No networking code
  was added. See `docs/wifi/rw007-poc.md` for the command audit and roadmap.
- Status at this checkpoint: INIT and GET_SN were hardware-verified; GET_VSR acceptance,
  full module identification, Wi-Fi association, IP configuration, TCP/TLS and
  reconnect behavior remain unverified. AP3216C glitch remains open. No board
  flash, commit, push, ML change or fold-5 evaluation occurred.
- Next action at this checkpoint: review the software-only correction, then
  perform one controlled hardware run for GET_VSR. The final user-verified
  result and current networking milestone are recorded at the top of this file.
- Verification output: native tests **68/68 passed**. `rt_spark_wifi_poc`
  passed with RAM 36,956 B / flash 21,336 B; `rt_spark_wifi_poc_slow` passed
  with the same sizes; `rt_spark` passed with RAM 36,508 B / flash 32,468 B.
  No warnings were emitted by these runs. `git diff --check` passed. PlatformIO
  was invoked as `py -m platformio` because `pio` was not on this shell's PATH;
  the existing cached CLI was used, with no package installation or upload.

## Phase 5 follow-up: bounded JOIN callback attempt tracking (software-only)
- Implemented a HAL-free `RwJoinAttempt` tracker. JOIN enters `ASSOCIATING` and
  opens the attempt before command submission, so callbacks processed before the
  ACK are handled by the same rules. A successful ACK starts the original
  wrap-safe 15,000 ms deadline once; callbacks do not extend it. A failed ACK
  forces `FAULT` and closes the attempt.
- Before any successful CONNECT, DISCONNECT is recorded as `PROVISIONAL`,
  increments its counter, and leaves the state `ASSOCIATING`. CONNECT with
  result 0 establishes `CONNECTED`; nonzero CONNECT and CONNECT_FAIL fail the
  attempt. DISCONNECT after CONNECT is a real link loss. Callbacks without an
  open attempt, after the deadline, duplicates, and unsupported events are
  counted as stale and do not fail command packet processing. The existing
  bounded pre-submit drain ignores pending callbacks. No second JOIN or
  reconnect path was added.
- Callback traces now include attempt ID and the provisional decision. Timeout
  output includes the provisional count and elapsed time of the first
  post-ACK provisional DISCONNECT when available. Post-DISCONNECT observation
  runs only after a real link loss following CONNECT. The prior test that
  expected `ASSOCIATING + DISCONNECT -> DISCONNECTED` was deliberately changed
  to assert a provisional DISCONNECT and remain `ASSOCIATING`.
- Native tests: **115/115 passed**, including the new attempt-state, ordering,
  duplicate/stale, one-shot-claim, timeout and tick-wrap cases.
- All five firmware builds passed: `rt_spark_wifi_poc` 37,880 B RAM / 23,688 B
  flash; `rt_spark_wifi_poc_slow` 37,880 B / 23,688 B;
  `rt_spark_wifi_scan` 37,880 B / 24,880 B;
  `rt_spark_wifi_join` 38,180 B / 29,960 B; `rt_spark` 36,508 B / 32,468 B.
  The three PoC/slow/scan builds report the existing unused `join_attempted`
  variable warning; JOIN and release builds report no project warnings.
- These changes are software-tested only. They do not establish that the RW007
  firmware is defective or that the new callback behavior works on hardware.
  No board upload occurred. AP3216C remains unresolved; DHCP/TCP/TLS remain
  unimplemented and unverified.

### Phase 6 Wi-Fi recovery and event delivery hardware verification

- The user reports successful RT-Spark hardware tests of automatic RW007
  reconnection without resetting the board, lwIP link recovery, and DHCP
  recovery after the hotspot returned.
- Eight queued HTTP events were delivered after reconnection. The final event
  buffer reported 0 pending and 0 dropped. Sensors and microphone processing
  continued during the outage and recovery.
- Software verification remains `python -m platformio test -e native` at
  **197/197 passed** and `python -m platformio run -e rt_spark_phase6` at
  **62,808 B RAM / 89,060 B flash**. Hardware outcomes above are user-reported;
