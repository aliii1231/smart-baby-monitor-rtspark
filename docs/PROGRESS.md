# Project Progress

## Current phase
Session 03 Stage 1 RW007 identification and the Session 04 read-only station
scan are user-verified on hardware at SPI2 /128 (328125 Hz). The scan completed
with nine parsed AP callbacks and final `STATION`/`OK`. Phase 5 includes an
opt-in, one-attempt-per-boot JOIN path and an isolated lwIP DHCP integration.
The user reports hardware verification of RW007 association, ARP TX/RX, lwIP
link UP, DHCP BOUND, ICMP ping (4/4), and a one-shot TCP echo (17 bytes each
way) with a laptop server. This completes the reported Phase 5 core networking
and TCP echo milestones. DHCP/TCP reconnect, long-duration stability, TLS and
application networking remain unverified. The five-minute JOIN observation
and the newer local post-DISCONNECT observer build remain distinct historical
evidence. Phase 4 Step 2A remains complete; its model was not retrained or
tuned. The separate Phase 6B.4 evaluator status is recorded below.
The AP3216C single-register production read has now passed three user-reported
controlled hardware tests (normal light, dark, and light restored); occasional
bytewise diagnostic mismatches and longer-duration behavior remain open.
The opt-in Phase 6B.2 capture/UART path has since passed four consecutive
user-reported two-second hardware recordings, each with 64,000 PCM bytes and
valid AS2F framing/CRC; all four WAVs were saved. Only the original recording
has been reported audibly clear. Runtime heap/stack margins, quality review of
the other recordings, and long-duration reliability remain open.
Phase 6B.4's separate board-recording evaluator is implemented and software-
tested with synthetic fixtures; the independent board set has not been scored.
At least 20 unique unseen recordings per class still need collection, quality
review and a locked manifest before evaluation. The Phase 6B.5 collection
protocol is documented; independent collection has not started. A separate
practice-only CNN test exercised three user-reported board-microphone/UART/WAV
captures outside the manifest; these results are not independent evaluation
evidence, and the final independent evaluator was not run.
An isolated five-window practice comparison also ran only on those three WAVs;
it preserved the baseline rule and is informal exploratory evidence only.
Phase 6B.6 now has a local, Git-ignored 20+20 collection tracker and validator,
plus an optional PC-side batch capture workflow. The batch manifest requires
40 tracker-backed slots (20 per class) with human-approved provenance and
local source WAVs; occupied candidates are preserved and replaced with a new
sequential slot. The tool plays sources through the Windows default speaker
and saves only validated AS2F audio from the RT-Spark microphone. PC4 remains
the capture trigger. Bounded retries, pause/resume, crash reconciliation,
no-overwrite recording writes and a batch report are implemented. The workflow has only
been exercised with synthetic fixtures: no source set was approved or played,
no batch captures were made, and no board test was performed. Any earlier
local candidate entries remain unchanged and are not batch-accepted evidence.
Phase 6B.6 now also has a PC-side local audio-dataset importer and readiness
report. It accepts a metadata CSV plus local files, converts compatible source
audio to mono 16 kHz PCM16 under the ignored `sources/imported` directory,
rejects missing provenance, duplicate IDs/audio, known local overlaps and
ESC-50 references, and fills only blank manifest slots. License,
independence and label reviews remain pending; converted inputs are not board
recordings and the tracker is not populated by import. The complete CNN/
collection suite passed 66/66 and the AS2F receiver suite passed 11/11;
syntax and `git diff --check` passed. The real readiness command reports zero
prepared sources, 20 source slots and 20 board recordings remaining per class.
No licensed source directory was supplied or imported, and no board capture
was performed.

## Phase 5: RW007 Wi-Fi/IP connectivity (core milestones hardware-verified)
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
| AP3216C | works on board (user-verified in three controlled tests); burst-read problem corrected for those tests. | Production readings tracked individually addressed reads through normal light, darkness and light restoration; the old burst still repeated values. Occasional `mem=N` / `stop=N` comparisons and long-duration stability remain open. |
| Phase 3 Stage A I2S3 + ES8388 bring-up | works on board (user-verified) | ES8388 READY; 50/50 DMA callbacks/s, overrun=0, Fs=16000.600 Hz; quiet floor about +/-100 counts, claps up to +/-6000, R is inverted copy of L. |
| Phase 3 Stage B audio features + WAV dump | works on board (user-verified) | User saved 32000-byte PCM clips for clap, quiet-room, speech, music and cry-phone; quiet per-second RMS about 20-27 counts. |
| Phase 5 RW007 Wi-Fi/IP connectivity | works on board (user-verified) | RW007 association, Ethernet ARP TX/RX, lwIP link UP, DHCP BOUND (`10.179.32.53`, subnet `255.255.255.0`, gateway `10.179.32.89`), ICMP ping 4/4 with 0% loss (20–1163 ms), and one TCP echo transaction passed. Latest separate DHCP runtime snapshot: free heap 23,064 B; worker HWM 406 words; TCP/IP HWM 372 words. DHCP/TCP reconnect, long-duration stability, TLS and application networking remain unverified. |
| Phase 5 local TCP echo | works on board (user-verified) | One connection to laptop TCP/5001 completed; 17 bytes sent and echoed, connected callback=1, error callbacks=0, PCB ownership cleared, and Wireshark confirmed handshake/data/closure. Reconnect and soak behavior remain unverified. |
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

## Phase 5 Step 1: RW007 Ethernet frame codec (software-only)
- Added HAL-free station Ethernet envelope encode/decode helpers for RW007 data
  type 1. The eight-byte envelope stores little-endian frame length and type;
  decode requires an exact packet length and a complete 14-byte Ethernet header.
  The payload is capped at 1,520 bytes (1,528 bytes including the envelope).
- Encoding checks the padded output capacity before writing and clears four-byte
  transfer padding. Decoding validates type, envelope and destination capacity
  before copying; short buffers and malformed packets leave the destination
  unchanged. The prior frame parser now shares these checks. SPI transport, JOIN,
  credentials, and default release source selection are unchanged.
- Native suite: **122/122 passed**, including fixed envelope bytes, padding,
  maximum frame, malformed type/length, minimum/maximum lengths, short-buffer
  canaries, `SIZE_MAX` rejection and in-place decode.
- All five builds passed: `rt_spark_wifi_poc` and `_slow` RAM 37,880 B / flash
  23,700 B each; `rt_spark_wifi_scan` 37,880 B / 24,892 B;
  `rt_spark_wifi_join` 38,180 B / 29,976 B; `rt_spark` 36,508 B / 32,468 B.
  The initial full PoC/slow/scan builds showed the existing unused
  `join_attempted` warning; final incremental builds completed without warnings.
- Software verification only: no Ethernet frame TX/RX was attempted on the
  board. The codec does not establish installed RW007 firmware data-path support.
  DHCP, lwIP, TCP/TLS, board flashing, commit and push remain out of scope.

## Phase 5 Step 1b: Passive RW007 Ethernet RX census (software-only)
- Extended the HAL-free codec tests across every frame length from 14 through
  1,520 bytes, all four transfer-padding residues, overlapping encode/decode
  buffers, and exact versus one-byte-short capacities.
- Added a bounded HAL-free RX census. It counts frame-length ranges, minimum,
  maximum and total bytes, up to eight EtherTypes, canonical zero padding and
  padding inconsistencies. Structurally consistent frames under 60 bytes are
  counted as runts and dropped, assuming the RW007 RX representation omits the
  four-byte Ethernet FCS; that FCS detail remains unverified on hardware. All
  other malformed lengths and padding remain errors.
- Added opt-in `rt_spark_wifi_rx_diag`, derived from the existing JOIN
  diagnostic environment. After a validated CONNECT state, it polls the
  existing receive-only SPI path for up to 60 seconds, services the watchdog,
  and reports bounded aggregate counters after exchanges have released the bus.
  It sends no Ethernet frames and does not change JOIN behavior. The default
  `rt_spark` environment remains unchanged.
- Native suite: **127/127 passed**. All existing firmware environments and the
  new RX diagnostic environment built successfully. Software-only; RW007 RX
  framing and actual Ethernet traffic remain unverified on hardware. No board
  upload, commit or push occurred.

### Passive RX census follow-up
- The census now records EtherTypes on every valid frame of at least 14 bytes,
  including frames below 60 bytes. It also counts non-four-byte frame lengths,
  ARP frames under 60 bytes, minimum/maximum ARP frame length, exact 42/60-byte
  frames, and callback events 1, 2, 3 and other.
- Correctly framed RX envelopes may contain either the exact declared length
  or its four-byte-rounded length with zero padding. Short frames are counted
  and dropped in the associated-link and post-disconnect receive paths. Bad
  padding, malformed envelopes, invalid lengths and over-capacity packets are
  still rejected. Census summaries report the first bad reason, received
  length and advertised length as numbers; `4294967295` means the advertised
  length was unavailable because the received length exceeded the RX buffer.
- Native suite: **131/131 passed**. All six firmware builds passed:
  `rt_spark_wifi_poc` 37,888 B RAM / 23,812 B flash;
  `rt_spark_wifi_poc_slow` 37,888 B / 23,812 B;
  `rt_spark_wifi_scan` 37,888 B / 25,060 B;
  `rt_spark_wifi_join` 38,188 B / 30,128 B;
  `rt_spark_wifi_rx_diag` 38,380 B / 32,364 B;
  `rt_spark` 36,508 B / 32,468 B. The PoC, slow and scan builds retain the
  existing unused `join_attempted` compiler warning; the other three builds
  emitted no warning in their captured output. No firmware was uploaded.
- Software verification only: passive RX framing, zero-padding behavior and
  Ethernet traffic still need a controlled board observation. The usual
  60-byte runt threshold assumes received frames omit Ethernet FCS; that
  representation has not been verified on hardware. No DHCP, lwIP, Ethernet
  transmission, ARP probe, commit or push occurred.

### Passive RX census follow-up: bounded entry probe (software-only)
- The previous 60-second census waited for pending data or a PG11 notification
  before calling `Rw_Exchange`; therefore the observed `exchanges=0` showed that
  this diagnostic had never polled the module, not that its RX queue was empty.
- The census now records PG11, IRQ count, last IRQ tick and
  `transport.pending` at entry and exit. It performs one receive-only
  `Rw_Exchange` with a zero-length host payload at entry, regardless of IRQ or
  pending state. The existing transport attempt, timeout, validation, buffer,
  mutex and CS cleanup rules remain in force. A validated advertised pending
  count continues through the existing bounded drain path.
- Nonempty packets returned while the IRQ count remains unchanged increment
  `packets_without_irq`; the summary distinguishes this from IRQ-associated
  packets. Records are queued only after `Rw_Exchange` returns, outside CS and
  SPI-mutex ownership. The entry probe is claimed once per census, and the
  receive-only exchange does not send an Ethernet payload.
- Native suite: **132/132 passed**, including one-shot probe claiming, the
  zero-payload phase-1 header, and packet/no-packet/IRQ-change accounting.
  All six builds passed: PoC and slow each used 37,888 B RAM / 23,812 B flash;
  scan 37,888 / 25,060 B; JOIN 38,188 / 30,128 B; RX diagnostic 38,388 /
  33,000 B; release `rt_spark` 36,508 / 32,468 B. The PoC, slow and scan builds
  retain the existing unused `join_attempted` warning; no warning appeared in
  JOIN, RX diagnostic or release build output. No firmware was uploaded.
- This is software-tested only. The single probe may show whether module data
  is available without an IRQ edge, but an empty response does not prove the
  network is idle or that the module has no queued packets. Hardware behavior,
  RX framing/FCS assumptions and IRQ-to-queue behavior remain unverified.
  No Ethernet TX, ARP, DHCP, lwIP, credentials access, commit or push occurred.

### Phase 5: one-shot RW007 ARP TX/RX diagnostic (software-only)

Added the opt-in `rt_spark_wifi_arp_diag` environment on top of the existing
slow JOIN diagnostic. Existing environments, the SPI transport and JOIN
serializer are unchanged. A tracked example supplies zeroed local/gateway IP
placeholders; the local `include/rw007_arp_diag_config.h` is Git-ignored and
must be privately configured with the test network's reserved board address
and actual gateway. No gateway is assumed or logged.

The diagnostic obtains the station MAC through the existing MAC_GET command,
then makes one bounded receive-only preflight exchange, drains only validated
pending packets, and requires a valid phase-4 ready flag before sending one
ARP request. It retains the `slave_rx_buf` count for diagnostics only. The
pinned reference header names that count, but its C transfer routine does not
consume it and does not establish its exact semantics. The pinned driver does confirm
IRQ/queued-TX scheduling, SRDY flow control, four-byte transfer rounding and
the follow-up empty read. `Rw_Exchange`, SPI mutex/CS cleanup, buffer bounds,
and bounded retries remain in use. TX data is encoded only after preflight so
the full-duplex clocks of receive-only reads cannot send stale JOIN bytes.

The request is a 42-byte Ethernet/IPv4 ARP message padded to 60 bytes for TX.
The RX matcher accepts the valid 42-byte frame with an exact envelope length,
or its correctly zero-padded four-byte-rounded envelope; it does not impose a
60-byte receive minimum. It validates the ARP fields and matches only a reply
to the configured local/gateway pair. No packet bytes, addresses, MAC values
or credentials are printed. The request is one-shot per boot, with a bounded
two-second response window and 32 receive-exchange ceiling. This does not
implement DHCP or prove TCP/TLS/backend connectivity.

Native tests: **138/138 passed**. All ten firmware environments passed:
`rt_spark` 36,508 B RAM / 32,468 B flash; `rt_spark_ap3216c_debug` 36,508 /
34,744; `rt_spark_audio_debug` 36,508 / 32,540; `rt_spark_audio_wav` 68,536 /
33,492; `rt_spark_wifi_poc` and `_slow` 37,888 / 23,812 each;
`rt_spark_wifi_scan` 37,888 / 25,060; `rt_spark_wifi_join` 38,188 / 30,128;
`rt_spark_wifi_rx_diag` 38,388 / 33,000; and `rt_spark_wifi_arp_diag`
38,212 / 30,916. The ARP image uses 29.2% of the 128 KiB RAM region, including
the configured FreeRTOS heap; no new dynamic allocation was added. Runtime
free-heap margin for this new image is not measured until board testing.

Software verification only. The new ARP image has not been flashed. A
matching reply would demonstrate only the configured local Layer-2 ARP path;
no reply would not distinguish an incorrect IP configuration, unsupported
module TX/RX behavior, or network policy. No DHCP, lwIP, TCP, TLS, commit or
push occurred.

### ARP TX readiness gate correction

The preflight TX gate now requires a fully validated phase-4 header (including
magic and sequence) and SRDY only. A zero `slave_rx_buf` value no longer blocks
the one-shot TX; the count remains available in diagnostics. The pinned driver
uses SRDY for master-to-slave transfer sizing and does not inspect
`slave_rx_buf`, so treating that count as a mandatory TX-capacity condition was
unsupported by the reference and could reject a ready response.

Regression coverage verifies SRDY=1 with zero RX buffers is ready, SRDY=0
with a nonzero count is not ready, malformed headers are rejected, and sequence
validation remains active. Native suite: **138/138 passed**. All ten firmware
environments passed; the ARP image used 38,212 B RAM / 30,916 B flash. The
release and diagnostic size figures are unchanged from the preceding ARP
build. `git diff --check` passed with line-ending advisories only. This
correction remains software-only and has not been flashed.

### One-shot zero-sender RW007 gateway ARP probe (software-only)

Added the separate opt-in `rt_spark_wifi_arp_zero_probe` environment; the
existing `rt_spark_wifi_arp_diag` configured-address mode is unchanged. The
new mode builds one 60-byte broadcast RFC 5227-form ARP Probe with the validated
station MAC, SPA `0.0.0.0`, zero THA, and the gateway supplied through the
ignored local ARP configuration. It requires no reserved board IP. It retains
the existing one-attempt-per-boot claim, bounded preflight/drain, two-second
receive window, 32-exchange ceiling, SPI transport, and watchdog servicing.

The new matcher validates the station-Ethernet envelope and padding, ARP
format/opcode, sender MAC consistency, configured gateway sender IP, station
target MAC, and zero target IP. It accepts exact 42-byte replies and valid
four-byte-rounded zero padding. Logs expose only numeric lengths/counters and
TX/RX/validation statuses. The gateway MAC is not known beforehand, so the
response match is diagnostic and does not authenticate gateway identity.

Native tests: **141/141 passed**. All ten prior PlatformIO environments and
the new probe environment built successfully. The new probe image uses
38,232 B RAM and 33,784 B flash. Builds reported existing STM32Cube HAL
unused-`Banks` warnings; PoC/slow/scan also reported the existing unused
`join_attempted` warning. `git diff --check` passed with only Git's
LF-to-CRLF working-copy advisories. This is software-only; no probe was sent and the image has
not been flashed or tested on hardware. A matching gateway response would
exercise this station-Ethernet TX/RX path; no reply remains inconclusive due
to hotspot filtering or RX-delivery behavior. DHCP, TCP and TLS are not part
of this test.

### Zero-probe gateway configuration correction

The first hardware run reported `INVALID_TARGET_CONFIG` because the ignored
local ARP configuration still held its zero gateway placeholder. The
zero-probe build reads `RW007_ARP_GATEWAY_IPV4` from
`include/rw007_arp_diag_config.h`; the ARP builder correctly rejects an
unspecified target IP. The ignored gateway setting now matches the
user-confirmed hotspot gateway. Its private configuration contents are not
recorded here. Native tests passed **141/141** and
`rt_spark_wifi_arp_zero_probe` rebuilt successfully at 38,232 B RAM / 33,784 B
flash. Software-only; no firmware upload or new hardware test was performed.

### Phase 5: RW007 ARP preflight SRDY diagnostics (software-only)

When ARP preflight returns `NOT_READY`, the logger now reports the raw
phase-4 SPI header plus its validated phase, observed/expected sequence,
SRDY, `slave_rx_buf`, `slave_tx_buf`, and phase-4 validation status. These
fields are decoded from the last response retained by the transport; the
existing SRDY transmit gate, SPI timing, JOIN path, ARP framing, and one-shot
transmission flow are unchanged. Native tests passed **141/141**. The
`rt_spark_wifi_arp_zero_probe` firmware built successfully at 38,232 B RAM /
34,032 B flash. No flash or hardware test was performed.

### Phase 5: RW007 receive-only ARP preflight readiness correction (software-only)

The user-reported phase-4 response was valid at sequence 689/689 with SRDY=0,
`slave_rx_buf=4`, and `slave_tx_buf=0`. The preflight uses a zero-length host
payload, so requiring SRDY there was redundant. It now validates the phase-4
header and sequence and drains pending responses without deciding TX readiness.
The actual ARP exchange still requires SRDY from its own validated phase-4
header before the transport clocks any nonempty host payload. The existing
bounded retries reuse the exchange sequence and stop without payload clocks
when SRDY remains clear. Native tests passed **141/141**; the
`rt_spark_wifi_arp_zero_probe` build passed at 38,232 B RAM / 34,032 B flash.
### Phase 5 follow-up: additional RW007 SRDY protocol review (software-only)

The Gemini hypothesis is supported: the pinned driver's SRDY check is in the
phase-4 payload-transfer sizing path, not a prerequisite for a separate
receive-only preflight. Local preflight now accepts a valid phase-4 header
without SRDY while retaining phase/magic/sequence checks. The actual
nonempty-TX exchange independently validates its phase-4 header and refuses
payload clocks when SRDY is clear, retrying within the existing three-attempt
same-sequence bound. Received data from preflight and successful full-duplex
TX exchanges continues through the existing packet-consumption and pending
drain path; no extra polling or SPI timing change was introduced. Revalidation:
native **141/141 passed**, `rt_spark_wifi_arp_zero_probe` built at 38,232 B RAM /
34,032 B flash, and `git diff --check` passed with line-ending advisories only.
No flash or hardware test was performed.

### Phase 5: lwIP/FreeRTOS DHCP integration scaffold (software-only)

- Added the opt-in `rt_spark_wifi_dhcp` PlatformIO environment, isolated from
  the existing firmware and Wi-Fi diagnostic source filters. Its startup
  initializes RW007 and station mode, adds a down Ethernet netif, and starts
  the lwIP TCP/IP thread. DHCP is enabled in lwIP options but is not started;
  this image does not JOIN or access local Wi-Fi credentials.
- Vendored the selected upstream lwIP source subset at
  `af676ca4fc19cdd4f2950a0ec3c8c2828ee7ef75` (`2.2.2-dev`, 2026-12-04), not
  the older STM32CubeF4 2.1.2 or unpatched 2.2.1 release. The compiled subset
  includes IPv4, ARP, UDP, ICMP, DHCP and Ethernet; TCP, IPv6, DNS, raw sockets,
  netconn/sockets and unused applications are disabled or excluded. Upstream
  IPv4/ARP input-length and DHCP option-chain bounds fixes are present.
- Added a bounded FreeRTOS `sys_arch`: one mailbox up to eight entries, one
  semaphore, one thread up to 4 KiB stack, and a 32 KiB FreeRTOS heap. The
  RW007 netif uses a single bounded TX queue and single transport owner, keeps
  TX Ethernet minimum-frame padding and four-byte SPI tail zeroing, validates
  RX envelopes, and transfers pbuf ownership only when `tcpip_input` accepts.
- Added HAL-free frame adapter tests for connected-state gating, padding,
  packet/RX bounds and malformed envelope rejection. Native suite:
  **146/146 passed**. `rt_spark` base build passed at **36,508 B RAM /
  32,468 B Flash**. `rt_spark_wifi_dhcp` build passed at **56,592 B RAM /
  39,728 B Flash** (43.2% of 128 KiB RAM and 3.8% of 1 MiB Flash; +20,084 B
  RAM / +7,260 B Flash versus the base build). The configuration-dependent
  Wi-Fi/ARP diagnostic environment was not built, to avoid reading the local
  private credentials/configuration. Runtime FreeRTOS heap headroom is not
  verified without a board run.
- `LWIP_RAND()` currently maps to the C library `rand()` only while DHCP stays
  inactive; replace it with an appropriate per-device source before enabling
  DHCP. The next milestone must also connect JOIN/disconnect state to netif
  link state and implement lease success/loss handling. No flash, commit,
  push or hardware test was performed.

### Phase 5: RW007-to-lwIP link integration (software-only; DHCP off)

- Kept the DHCP environment isolated and extended its single `wifi-owner`
  task to use the existing bounded scan/selection/JOIN protocol path when the
  local credentials header is available. The worker now dispatches RW007
  callbacks separately from station Ethernet frames and maps validated
  association/disconnect outcomes to lwIP netif link changes. Credential
  values, station MACs and frame bytes are not logged; JOIN payload and
  temporary credential buffers are cleared after use.
- Netif link-state changes are marshalled with `tcpip_callback`. A HAL-free
  requested/applied link-state helper ensures delayed core callbacks apply
  the newest request; TX/RX gates close immediately on disconnect or fault.
  The existing one-frame TX queue, single SPI2 owner, `Rw_Exchange` SRDY check,
  frame bounds, TX padding and pbuf ownership rules remain in place. No SPI
  timing changes or DHCP start were added.
- Replaced the scaffold's libc `rand()` mapping with STM32F407 HAL RNG output.
  HAL RNG is enabled only in `rt_spark_wifi_dhcp`, initialized before lwIP,
  checked for clock/seed errors, and fails closed on failure. DHCP remains
  inactive.
- Added native coverage for callback/Ethernet classification, requested-link
  synchronization, association/disconnect frame gating and the existing
  transport synchronization/error cleanup. Native suite: **149/149 passed**.
  `rt_spark_wifi_dhcp` build passed at **57,548 B RAM / 44,652 B Flash**;
  `rt_spark` passed at **36,508 B RAM / 32,468 B Flash**. The DHCP build uses
  43.9% of 128 KiB linker RAM and 4.3% of 1 MiB Flash. FreeRTOS retains its
  32 KiB heap, 4 KiB worker stack, and 2 KiB TCP/IP stack; actual free/minimum
  heap and stack high-water marks require a board run.
- `git diff --check` passed with only existing LF-to-CRLF working-copy
  advisories. No flash, commit, push or hardware test was performed. First
  DHCP activation remains **BLOCKED** pending one controlled board test of
  JOIN/link transitions, RNG operation and runtime heap/stack headroom, plus
  lease outcome/loss handling.

### Phase 5 checkpoint: prepare lwIP hardware validation (DHCP remained off)

- Added explicit successful RNG initialization and JOIN association logs.
  Association transitions report the requested link change; the periodic
  status now reports the applied lwIP link state separately, avoiding a
  queued-callback log being mistaken for an applied transition.
- Clarified runtime metric units: task stack high-water marks are words, heap
  values are bytes, and worker lateness is milliseconds. DHCP remains
  unstarted; the netif initializes down with zero addresses and the firmware
  has no `dhcp_start()` call.
- Documented the controlled upload and COM5 monitor commands in
  `docs/wifi/lwip-dhcp-scaffold.md`. The upload was not run; no flash, commit,
  push, credential/configuration access, or hardware test occurred.
- Added a focused native regression for requested versus applied link state,
  including a delayed callback update. Confirmed no `dhcp_start()` call exists
  under `src/` or `include/`.
- Validation: `python -m platformio test -e native` passed **149/149**;
  `python -m platformio run -e rt_spark_wifi_dhcp` passed at **57,548 B RAM /
  44,916 B Flash**; `git diff --check` passed with existing LF-to-CRLF
  advisories. At this checkpoint, one controlled user-run hardware test was
  still pending; the later hardware report below supersedes that status.

### Phase 5: IPv4 DHCP lease acquisition (implemented; hardware results below)

- Enabled DHCP after verified Wi-Fi association and applied lwIP link-up. The
  start/stop, lease status and 30-second acquisition deadline run in lwIP core
  context. A bound address is captured for status logging; timeout and
  disconnect stop DHCP and clear IPv4 state. No DHCP retry loop is added.
- DHCP output continues through the existing one-frame TX queue using a
  zero-wait send; only the `wifi-owner` task performs SPI. RX retains bounded
  frame decoding, nonblocking TCP/IP mailbox posting and pbuf ownership rules.
  The existing SRDY, SPI timing, JOIN and ARP behavior were not changed.
- The HAL RNG source remains enabled only in the DHCP environment; its
  synchronous polling call has a 2 ms HAL timeout. The configured lwIP timeout
  pool has eight entries for three cyclic timers and one acquisition timer.
- Added lifecycle/frame regression coverage for association and applied-link
  gating, DHCP Ethernet-frame handling, wrap-safe timeout, lease clearing and
  disconnect. Native tests: **153/153 passed**. Builds: `rt_spark_wifi_dhcp`
  **57,580 B RAM / 46,268 B Flash**; `rt_spark` **36,508 B RAM / 32,468 B
  Flash**. `git diff --check` passed.
- Pre-DHCP hardware baseline: 23,064 B free/minimum FreeRTOS heap, worker HWM
  418 words and TCP/IP HWM 470 words. At this implementation checkpoint,
  post-DHCP stack/heap headroom and the lease outcome still required a board
  test; the subsequent report below supersedes that pending status. No flash,
  commit, push or credential access occurred.

### Phase 5 core Wi-Fi/IP hardware verification (user-reported)

- RW007 association, Ethernet ARP TX/RX and lwIP link-up passed. DHCP reached
  `BOUND` with IPv4 `10.179.32.53`, subnet mask `255.255.255.0`, and gateway
  `10.179.32.89`.
- ICMP ping returned **4/4 replies (0% packet loss)**. Reported latency ranged
  from **20 to 1163 ms**; this is a single test result, not a stability claim.
- Runtime snapshot: FreeRTOS free heap **23,064 B**, worker stack HWM
  **406 words**, TCP/IP stack HWM **372 words**. The report does not include
  minimum-ever heap or a long-duration measurement.
- Core Phase 5 Wi-Fi/IP connectivity is complete for this reported run.
  Long-duration stability, DHCP renewal and reconnect, TCP/TLS, and application
  networking remain unverified. No source was changed, and no flash, commit or
  push was performed for this documentation update.

### Post-Phase 5: opt-in local TCP client test (software-only)

- Added the separate `rt_spark_wifi_tcp_test` environment. It enables only the
  lwIP raw TCP API on top of the existing DHCP/JOIN path; netconn, sockets, TLS,
  DNS and application protocols remain disabled. The TCP client starts once,
  only after association, applied lwIP link-up and DHCP `BOUND`.
- The TCP/IP thread owns all TCP PCB operations through nonblocking
  `tcpip_try_callback` requests. The existing `wifi-owner` remains the sole
  SPI2 owner; TCP Ethernet output uses the existing zero-wait, one-frame queue.
  The test exchanges one fixed bounded message, validates the byte-for-byte
  echo, then closes after peer FIN. Connect/send/receive/close deadlines are
  10/5/10/5 seconds with a 30-second overall cap. No packet contents, target
  address, credentials or MAC address are logged.
- Added HAL-free lifecycle tests for association/link/DHCP gating, bounded
  phase timeouts, disconnect and PCB ownership cleanup. The Python laptop
  server accepts one connection, binds only the selected interface address,
  limits input to 64 bytes, and exits after one echo.
- Native tests passed **159/159**. The unchanged `rt_spark_wifi_dhcp`
  environment built at **57,580 B RAM / 46,268 B Flash**; the new
  `rt_spark_wifi_tcp_test` environment built at **58,444 B RAM / 68,036 B
  Flash** (+864 B RAM / +21,768 B Flash). No new FreeRTOS task or queue was
  added. The existing DHCP hardware heap/stack measurements are not a runtime
  measurement of this TCP-enabled image.
- `git diff --check` passed. No firmware was uploaded and no TCP hardware test
  was performed. Before a controlled test, copy the example to the ignored
  local config header and set the laptop's current Wi-Fi IPv4; do not reuse the
  previous DHCP address without checking it. Long-duration stability, TCP
  reconnect, TLS and application networking remain unverified.

### TCP connection diagnostics (software validation)

- Added module-scope TCP counters and one `TCP diag:` line after the
  callback-driven transaction reaches `COMPLETE` or `FAILED`. The line reports
  connect call/return, connected/error callback counts, lwIP input and timeout
  counts, and the first linkoutput queue result associated with the connect.
  `syn_tx=0` (`ERR_OK`) represents queue acceptance, not completed SPI
  transmission; `2147483647` means no result was captured.
- Kept the DHCP environment TCP-disabled. Excluded the TCP-only module from the
  default `rt_spark` source filter while retaining it in the opt-in TCP test
  environment; this fixes the default build picking up raw-TCP code with
  `LWIP_TCP=0`.
- Native tests passed **159/159**. Five firmware environments passed:
  `rt_spark` (36,508 B RAM / 32,468 B Flash), `rt_spark_wifi_join`
  (38,188 B / 30,144 B), `rt_spark_wifi_arp_zero_probe` (38,232 B /
  34,032 B), `rt_spark_wifi_dhcp` (57,580 B / 46,268 B), and
  `rt_spark_wifi_tcp_test` (58,476 B / 68,468 B). `git diff --check` passed.
- No firmware was uploaded and no hardware test was performed.

### TCP connect-timeout investigation (read-only)

- Traced the local `CONNECT_TIMEOUT` path and compared the TCP setup with the
  supplied working reference. The local destination port is passed to
  `tcp_connect()` in host byte order and lwIP converts it when building the TCP
  header; no port byte-order defect was found.
- Confirmed the local TCP-test environment uses `NO_SYS=0` and lwIP timers in
  the FreeRTOS TCP/IP thread. The 10-second application timeout shows that the
  timeout callback ran, but does not prove that the SYN reached the laptop.
  `tx_bytes=0` counts acknowledged application payload and does not indicate
  whether the handshake SYN was sent. The reported `err=0` is the application's
  timeout-path value, not evidence that lwIP reported a transport error.
- The supplied failure summary did not include the `TCP diag:` values or a
  packet capture. No implementation defect or network-side cause is therefore
  established. The `syn_tx` diagnostic is linkoutput-level, not proof of an
  on-wire SYN; correlate it with RW007 transport status.
- Recommended one-attempt Windows test: start the existing echo server on the
  laptop's current Wi-Fi address, verify port 5001 is listening, and capture
  `tcp.port == 5001` in Wireshark while collecting the board diagnostic and
  `RW007 netif TX=NOT_SENT/UNCERTAIN` logs. A Windows-hosted hotspot is a useful
  follow-up isolation test if the phone-hotspot path remains suspect. Do not
  assume a fixed interface address or adopt the reference's `NO_SYS=1`
  architecture.
- No firmware, credentials, or private network configuration were changed or
  inspected. No flash, commit, push, or hardware test was performed.

### Phase 5 TCP echo hardware verification (user-reported)

- RW007 was `ASSOCIATED`, lwIP link was `UP`, and DHCP was `BOUND`. The board
  at `10.179.32.53` connected to the laptop at `10.179.32.59` on TCP port 5001.
- The client completed with `failure=NONE`, sent 17 bytes and received the
  exact 17-byte echo. The connected callback count was 1, error callback count
  was 0, and PCB ownership was 0 after completion. The Python server reported
  `rx_bytes=17 tx_bytes=17`; Wireshark confirmed the handshake, data exchange
  and connection closure.
- The earlier `CONNECT_TIMEOUT` was resolved after adding a narrowly scoped
  Windows Firewall inbound rule. This is a user-reported result for this
  network/test, not proof that other firewall or hotspot configurations work.
- Core Phase 5 Wi-Fi/IP and one-shot TCP echo milestones are complete for the
  reported hardware runs. DHCP renewal/reconnect, TCP reconnect, long-duration
  stability, TLS and application networking remain unverified. No TCP-enabled
  image heap/stack measurement was included in this report.

### Phase 6 planning checkpoint (historical; superseded)

- At this checkpoint, the AP3216C burst-read anomaly still awaited hardware
  diagnostics. The later three-test result below supersedes that status and
  verifies the correction for those controlled conditions.
- Step 2A remains a PC-only development result: frozen CNN seed 2026 and
  fold-4 validation; no firmware integration or MCU feasibility claim. Fold 5
  remains sealed. The next proposed scope is the independent audio-classifier
  hardware evaluation specified below, not Step 2B or cloud integration.

### Phase 6A: AP3216C burst-read correction (hardware-verified in controlled tests)

- User's hardware diagnostic showed `burst=Y` with repeated bytes in the
  six-byte read, while `mem=N stop=N` showed that repeated-start and
  STOP-separated bytewise reads agreed and returned distinct register values.
  The production `AP3216C_Read()` had used one six-byte `I2C2_Read()` starting
  at register `0x0A`, so it consumed the demonstrated problematic burst path.
- In the [Lite-On AP3216C Rev0.86 datasheet](https://github.com/RT-Thread-packages/ap3216c/blob/master/ap3216c_datasheet.pdf),
  the I2C read and combined-read diagrams (printed pages 9-10) describe a
  register command and a single data byte;
  they do not specify sequential register auto-increment for a multi-byte
  read. This agrees with the board evidence. The repeated byte can explain
  readings near 0 or 92 lux: six `0x01` bytes decode ALS as `0x0101` (257
  counts), or 92.52 lux at 0.36 lux/count, although the actual ALS bytes in the
  reported individual-read example were `0x0E 0x00`.
- Production now reads registers `0x0A` through `0x0F` individually through
  `I2C2_Read(..., 1)`. Each transaction continues to use the existing I2C2
  mutex, and the six-byte decoder, public sensor API, bus configuration and
  pin assignments are unchanged. The HAL-free reader propagates the first bus
  error and has native tests for ordered per-register reads, the supplied
  distinct-byte sample, repeated-burst interpretation, and stopping on error.
- Validation: native tests **161/161 passed**;
  `rt_spark_ap3216c_debug` built at **36,508 B RAM / 34,808 B Flash** and
  `rt_spark` built at **36,508 B RAM / 32,516 B Flash**. Both builds emitted
  only the existing STM32Cube HAL `Banks` unused-parameter warnings.
  `git diff --check` passed.
- User now reports three physical tests on the corrected RT-Spark STM32F407:
  **A, normal lighting:** approximately 4.68–5.76 lux and production reads
  agreed with individually addressed register reads; the old burst remained
  repetitive. **B, dark:** readings fell to 0.00 lux and stayed there under
  stable darkness, with `AP=OK` and `dropped=0`. **C, light restored:** readings
  rose from 0.00 through 0.36 to approximately 6.12–7.20 lux and then remained
  reasonably stable.
- Diagnostic comparisons generally reported `burst=N`, `mem=Y`, `stop=Y`.
  Occasional `mem=N` or `stop=N` readings remain unexplained. Across the
  reported tests, audio DMA overrun was 0, available FreeRTOS heap was about
  20,808 bytes, and no recurring false 92–184 lux jumps appeared. These are
  bounded user-reported observations, not a long-duration stability result.
- Mark the original burst-read issue corrected and hardware-verified for these
  three controlled tests; retain the occasional diagnostic mismatches and
  longer-duration validation as open. No firmware or ML files were changed for
  this documentation update; no flash, commit or push occurred.

### Phase 6B recommendation (historical; implementation recorded below)

- The existing project specification calls for at least 20 unique unseen
  positive and 20 unique unseen negative audio captures made through the board,
  then evaluation with the frozen classifier. Keep this set local, independent
  of prior experiments, and separate from ESC-50 fold 5.
- At the time of this recommendation, the smallest next milestone was to freeze
  the capture/evaluation protocol and
  provide a bounded capture path long enough for the existing three-consecutive
  window rule (which spans two seconds), then collect and score the 20+20 set
  with preprocessing, seed, threshold and event rule unchanged. The then-current
  opt-in WAV capture was one second. Phase 6B.2 below implements the bounded
  two-second stream; independent classifier evaluation is still pending. Do not
  train or tune on the independent set, access fold 5, or add cloud services.
- This was a planning-only checkpoint. Hardware validation of longer-duration
  sensor behavior remains a separate open item.

### Phase 6B.2: bounded two-second audio stream (software-verified)

- The opt-in `rt_spark_audio_wav` environment now captures exactly 200
  consecutive 160-sample mono PCM16 blocks (left channel, 16 kHz nominal),
  started by the existing debounced PC4 button. I2S3/I2S3ext, circular DMA,
  and ISR task notifications are unchanged. The DMA callback still only
  notifies the audio task; copying, state validation and queue operations run
  in task context.
- Replaced the one-second 32 KB clip buffer in the opt-in WAV path with a
  four-entry fixed ring (1,296 B for four 324-byte block records). The audio
  task owns producer reservations; the log task owns a queued slot until its
  framed UART transfer finishes. A task notification wakes the log consumer
  on capture start, each queued block and terminal state; ordinary log output
  is deferred while streaming. There is no full 64 KB recording buffer and no
  dynamic allocation in the capture path.
- USART1 carries binary `AS2F` version-1 records with little-endian fields and
  CRC-32: BEGIN (dimensions and sample rate), 200 BLOCK records (sequence,
  count, PCM), then COMPLETE. Failure sends ABORT when UART remains available.
  UART block transmission is bounded to 50 ms; at 921600 baud a 336-byte block
  takes about 3.65 ms on the wire. The host accepts only valid framing, CRC,
  sequence/count, BEGIN dimensions and COMPLETE, and atomically saves a WAV
  only after complete validation. Startup console text is skipped with a
  bounded marker scan. Output remains under ignored `data/audio/`.
- The board aborts on DMA error/overrun, callback coalescing or missed block,
  invalid sequence/block, queue full, incomplete capture after 3 seconds, or
  UART failure. The host rejects malformed, duplicated, missing, oversized,
  CRC-invalid, aborted, incomplete or timed-out streams; no partial WAV is
  written as a valid sample.
- Added HAL-free queue and frame codec tests plus `tools/test_capture_wav.py`.
  Native tests passed **182/182**; host receiver tests passed **8/8**.
  `rt_spark_audio_wav` built successfully at **38,176 B RAM / 35,836 B Flash**;
  the isolated default `rt_spark` build remained **36,508 B RAM / 32,516 B
  Flash**. Build output includes the existing STM32Cube HAL `Banks`
  unused-parameter warnings in a clean WAV build. `git diff --check` passed
  with Git LF-to-CRLF advisories only. Audio output remains Git-ignored.
- Runtime queue occupancy, UART throughput under scheduler load, FreeRTOS
  free/minimum heap, and audio/log task stack high-water marks are **not yet
  measured on hardware**. No board recording, upload, flash, commit or push
  was performed. Phase 6B.2 is software-verified only; do not treat it as
  hardware validation or classifier evidence. The later controlled hardware
  capture and UART-transfer verification is recorded in Phase 6B.3 below.

### Phase 6B.3: controlled two-second capture and UART verification

- User reports four consecutive successful two-second recordings from the
  RT-Spark audio capture path. Each contained exactly **64,000 PCM bytes**;
  AS2F framing and CRC validation passed, and the Python receiver saved all
  four WAV files.
- The original recording was reported audibly clear. The other three have not
  yet been individually reviewed for audio quality. These results verify the
  bounded two-second capture and UART transfer under this controlled run; they
  do not verify CNN performance or general audio quality.
- Runtime FreeRTOS heap/stack margins and long-duration reliability remain
  open. No inference, training, firmware change, flash, commit or push was
  part of this documentation update.
- **Phase 6B.4 recommendation:** implement a separate offline, evaluation-only
  tool for a locked manifest of local board WAVs. Apply the frozen seed-2026,
  epoch-31 checkpoint, saved training normalization, threshold
  `0.2567673921585083`, and unchanged preprocessing/event rule. A two-second,
  16 kHz recording yields three one-second windows at starts 0, 8,000 and
  16,000 samples; emit a clip event only when all three predictions meet the
  threshold. Preserve per-window DC removal and the existing silence rejection
  rule; a discarded/missing window resets the event and no partial window is
  padded. Use the existing 20-positive/20-negative unique unseen recording
  requirement, quality-review and lock labels before scoring, and report
  coverage plus clip-level confusion metrics without tuning or retraining.
  Keep the audio local and ESC-50 fold 5 sealed. `ml/evaluate_cnn.py` remains
  fold-4-only; do not repurpose it by weakening its guard.
- For the next user-controlled hardware validation, build/upload with
  `py -m platformio run -e rt_spark_audio_wav -t upload`, close PlatformIO
  Monitor, then run
  `py tools/capture_wav.py --port COM5 --baud 921600 --label phase6b3_test`.
  Press PC4 once after the receiver reports it is waiting. A valid run should
  yield 200 ordered blocks, 32,000 samples / 64,000 PCM bytes and one
  COMPLETE record; inspect the saved two-second WAV locally. Repeat one
  deliberate interruption to confirm rejection. No classifier, training,
  fold-5 evaluation or dataset labeling is part of this milestone.

### Phase 6B.4: offline board-recording evaluator (implemented; independent set not evaluated)

- Added `ml/evaluate_board_cnn.py`, a separate evaluation-only command pinned
  to the frozen seed-2026, epoch-31 checkpoint, normalization, selection and
  preprocessing artifacts, and threshold `0.2567673921585083`. The fold-4
  guard in `ml/evaluate_cnn.py` remains unchanged.
- The evaluator requires a locked manifest with at least 20 `cry` and 20
  `non_cry` samples. It validates unique IDs and paths, local file containment,
  file hashes, duplicate decoded PCM, and exact mono 16 kHz PCM16 two-second
  WAVs. It reports per-window decisions, per-recording event decisions, and
  window- and event-level confusion matrices, precision and recall. It does
  not write audio, train, tune a threshold or modify model weights.
- Synthetic tests cover manifest and WAV validation, artifact tampering,
  event confirmation, threshold equality, scoring mode and report handling.
  Validation passed: 29 CNN/evaluator tests, 11 preprocessing tests, Python
  syntax compilation, CLI help and `git diff --check`.
- No independent recordings were read or scored, and no fold-5 data was
  accessed. Before evaluation, collect and individually review at least 20
  unique unseen cry and 20 unique unseen non-cry recordings from the board
  microphone, verify provenance/labels, then lock the manifest. Synthetic
  tests do not establish classifier performance on board audio.
- Example usage from the repository root in PowerShell, once the locked
  manifest exists:

  ```powershell
  .\.venv-cnn\Scripts\python.exe -m ml.evaluate_board_cnn `
    --manifest data\ml\board_eval\locked_manifest.json `
    --artifacts data\ml\step2a `
    --output data\ml\board_eval\report.json
  ```

- The output path must not already exist. Preserve runtime heap/stack margin,
  long-duration capture reliability, and review of three Phase 6B.3 recordings
  as open items. Keep ESC-50 fold 5 sealed.

### Phase 6B.5: independent board-audio collection protocol (guide complete; independent collection not started)

- Added [phase6b5-board-audio-collection.md](ml/phase6b5-board-audio-collection.md)
  with a step-by-step protocol for sourcing, licensing, train/validation
  leakage screening, acoustic playback through the RT-Spark onboard
  microphone, use of the existing UART capture path, quality review, labels,
  duplicate prevention, provenance and manifest locking.
- The guide reflects the Phase 6B.4 evaluator's actual requirements:
  `version: 1`, `locked: true`, unique IDs and paths, labels `cry` /
  `non_cry`, WAV-file SHA-256 values, at least 20 samples per class, and
  mono 16 kHz PCM16 with exactly 32,000 samples. It notes that evaluator
  validation cannot establish licensing, consent, label correctness, source
  independence or near-duplicate identity.
- Added `ml/predict_board_practice.py` as a separate single-file command. It
  reuses the frozen artifact loader, preprocessing, threshold and event rule;
  validates the two-second WAV; and marks all output `INFORMAL PRACTICE ONLY`.
  It does not read/write the locked manifest or modify the final evaluator.
- Recommended sources are individually verified CC0/public-domain or
  attribution-compatible recordings, or new consented recordings. The guide
  excludes every ESC-50 source and instructs comparing candidates only against
  frozen training/validation and prior-experiment records; it does not call
  for opening fold 5 or running an all-fold audit.
- **INFORMAL PRACTICE ONLY — not independent evaluation evidence.** The user
  reports successful exercise of the RT-Spark microphone, UART capture, WAV
  generation and PC-based frozen CNN inference on these three clips:

  | Sample | Expected | Predicted |
  |---|---|---|
  | `practice_cry_001` | CRY | NON_CRY |
  | `practice_cry_002` | CRY | CRY |
  | `practice_noncry_001` | NON_CRY | NON_CRY |

- These practice outcomes are not performance metrics and are not in the
  independent manifest. The independent 20+20 collection has not started; the
  final evaluator was not run on these clips. No firmware, training, model
  weights or threshold changed. Keep data local under Git-ignored `data/`;
  fold 5 remains sealed.

### Phase 6B.5: five-window practice comparison (informal; exploratory only)

- Added `ml/analyze_five_window_practice.py`, a separate command that only reads
  `practice_*.wav` files in `data/audio/`. It validates each file as mono,
  16 kHz, PCM16 and exactly two seconds, then uses the frozen seed-2026,
  epoch-31 model, saved normalization, threshold `0.2567673921585083`, and
  unchanged DC removal, silence filter and log-mel preprocessing.
- The experiment scores five one-second windows at starts 0, 4,000, 8,000,
  12,000 and 16,000 samples. It reports the unchanged baseline decision from
  the 0/8,000/16,000 windows and compares four candidates: at least 3 of 5,
  at least 4 of 5, all 5, and any 3 consecutive of 5. No rule was selected,
  tuned or adopted.
- Measured probabilities in window-start order and decisions:

  | Practice WAV | Expected | Five probabilities | Baseline | 3/5 | 4/5 | 5/5 | 3 consecutive |
  |---|---|---|---|---|---|---|---|
  | `practice_cry_001` | CRY | 0.999998, 0.996929, 0.209179, 0.325588, 0.906923 | NON_CRY | CRY | CRY | NON_CRY | NON_CRY |
  | `practice_cry_002` | CRY | 0.626824, 0.999979, 0.999822, 1.000000, 1.000000 | CRY | CRY | CRY | CRY | CRY |
  | `practice_noncry_001` | NON_CRY | 0.094449, 0.008441, 0.001986, 0.000010, 0.000097 | NON_CRY | NON_CRY | NON_CRY | NON_CRY | NON_CRY |

- In `practice_cry_001`, four of five windows were positive, including two
  positive pairs separated by one negative window. The unchanged baseline
  rejected it; 3-of-5 and 4-of-5 accepted it, while all-5 and 3-consecutive-
  of-5 did not. This illustrates how a less-consecutive rule can bridge a
  low-scoring interval, but cannot establish that the interval was a real
  pause or that the event rule is more accurate.
- Tests passed: CNN/evaluator/practice suite **36/36** and preprocessing suite
  **11/11**. All three recordings were explicitly marked informal. Results are
  not independent evidence: only three practice clips were used, overlapping
  windows are correlated, and these observations cannot estimate false-alarm
  or detection rates. A larger locked independent set is required before
  considering any event-rule change. Frozen model, threshold, baseline event
  rule, final evaluator and firmware were unchanged; fold 5 was not accessed.

### Phase 6B.6: independent audio collection preparation (batch workflow implemented; collection not started)

- Added `ml/board_audio_collection.py` to initialize and validate the local
  `data/ml/board_eval/collection_tracker.csv`. Initialization created 20 `cry`
  and 20 `non_cry` blank slots with recording ID, filename, original source ID,
  source URL, creator, license, label, audio-quality status and uniqueness
  status. The tracker path was verified ignored by Git.
- Validation checks required columns and provenance, unique recording/source
  IDs and filenames, valid labels/statuses, local paths, missing files,
  duplicate decoded PCM, explicit practice-name rejection, and exact mono
  16 kHz PCM16 WAV format with 32,000 samples. Eligibility requires approved
  quality and unique status, with at least 20 eligible recordings per class.
  The tracker does not collect audio, download sources, create a locked
  evaluator manifest or run inference.
- Added synthetic tests for tracker initialization/no-overwrite, a complete
  20+20 fixture, missing files, duplicate source IDs, invalid labels,
  malformed-duration WAVs, missing provenance, duplicate WAV/PCM, and practice
  exclusion. Existing Phase 6B.5 instructions now direct collection through
  this tracker; exact commands and the first manual source-screening/capture
  steps are in the [Phase 6B.6 tracker guide](ml/phase6b6-collection-tracker.md).
- Added `ml/batch_audio_collection.py` and the
  [Phase 6B.6 batch guide](ml/phase6b6-batch-collection.md). It requires 40
  existing tracker slots (20 per label), unique source IDs,
  human approval of license/independence/label, local PCM16 source WAVs with
  verified SHA-256, and 20 labels per class. It does not download sources or
  infer that a source is independent.
- The optional Windows workflow plays two-second source excerpts through the
  default speaker while the operator presses the existing PC4 button. It
  opens the existing AS2F receiver, verifies complete framing/CRC/sample
  dimensions, rejects silence and duplicate decoded PCM, reports near-clipping
  for human review, retries at most three times, and writes only board-returned
  PCM. It populates the tracker with provenance but leaves audio quality
  pending. Pause/resume, no-overwrite writes, interrupted WAV/checkpoint
  reconciliation, calibration, dry-run, and accepted/rejected/remaining
  reporting are covered. No firmware or UART command path changed.
- The initialized batch manifest is now synchronized to the local tracker:
  it remains 40 rows (20 per label), while the cry slot previously named
  `cry_001` now uses `cry_021` and `sources/cry_021.wav`. The existing
  `cry_001` tracker entry and recording were preserved; a blank `cry_021`
  tracker row was added with pending review states and no provenance.
  Structural validation confirmed unique IDs and matching labels across the
  manifest and tracker without requiring source WAVs. No source was approved
  and no inference or hardware capture was run.
- Added `pyserial==3.5` to `ml/requirements-cnn.txt` for the batch workflow's
  existing AS2F receiver dependency. Synthetic tests cover manifest and
  provenance gates, source-vs-board audio separation, signal checks, bounded
  retry/no-save behavior, pause/resume, crash recovery and no-overwrite.
- Validation: complete `ml/tests_cnn` suite **56/56 passed**; AS2F receiver
  suite **11/11 passed**; Python compilation passed; `git diff --check` passed.
  No licensed sources were downloaded or approved by this workflow, no batch
  was run, and the board was not tested. Existing local tracker entries were
  preserved and are not upgraded by this batch tool.
- No batch recordings were collected or copied. Practice audio is excluded
  and remains outside the independent dataset. The frozen model, threshold,
  three-window baseline, separate five-window practice experiment and final
  evaluator are unchanged. No final evaluation or fold-5 access occurred.
- Follow-up implementation adds `ml/board_dataset_import.py` and the
  `--import-dataset` / `--validate-readiness` CLI modes. A local metadata CSV
  can prepare source audio as mono 16 kHz PCM16 under ignored
  `sources/imported/`; original files remain unchanged, existing manifest
  entries are preserved, and all three source review statuses remain pending.
  Import rejects missing provenance, duplicate IDs/audio, known local
  practice/tracker/recording overlaps and ESC-50 markers without opening
  ESC-50 files. Readiness reports zero prepared sources in the current local
  manifest and remains blocked, with 20 source slots and 20 board recordings
  needed per class. No dataset was provided or imported.
- Follow-up validation: `ml/tests_cnn` **66/66 passed**; AS2F receiver tests
  **11/11 passed**; Python compilation and `git diff --check` passed. No
  firmware, frozen-model, threshold, evaluation, or capture changes were made.

### Phase 6B.6 follow-up: 20 local cry sources prepared (human review pending)

- Used the existing local Donate-a-cry corpus at
  `C:\Users\Lenovo\Downloads\baby-monitor-test-audio\donateacry-corpus`.
  Its README identifies ODbL 1.0 for the database and Database Contents
  License 1.0 for individual contents. The local Git metadata identifies the
  corpus source as `https://github.com/gveres/donateacry-corpus`. The donor
  files were not modified.
- Generated a metadata CSV from documented filenames/source information and
  copied only 20 selected WAVs into the Git-ignored local staging directory
  `data/ml/board_eval/sources/donateacry_staging/`. Each row uses the original
  filename stem as its source ID, the corpus URL and stated license terms.
  Creator is recorded as an unnamed corpus contributor; no individual creator
  was invented. Filename UUIDs are documented as app-install identifiers,
  not person identifiers. Selected four files from each of the five reason-tag
  folders (`belly_pain`, `burping`, `discomfort`, `hungry`, `tired`), with one
  file per app-install UUID. The five filename reason tags are retained as
  unverified hints; all candidate labels and review statuses remain pending.
- Screening used the importer's decoder and signal checks. All 20 selected
  files passed the minimum two-second signal floor and had no detected near-
  clipping. No exact full-audio or complete two-second-window duplicates were
  found among them. The importer reported no detected local practice/board
  overlap and no source metadata overlap; an additional exact one-second PCM
  comparison against local `data/audio/` WAVs found no match. The importer
  emitted five reference warnings because existing one-second local practice
  WAVs are shorter than its normal two-second fingerprint minimum; the
  one-second comparison covered those files. No ESC-50 fold data was opened.
  The importer does not establish true source independence or verify the
  corpus's contributor labels or legal terms; those reviews remain pending.
- Ran the documented CLI through `ml/batch_audio_collection.py` and its
  `ml/board_dataset_import.py` implementation. Actual result: **20 accepted,
  0 rejected**, 20 cry source slots filled, 20 non-cry slots still blank.
  `cry_021` was filled in its intended replacement-slot role. `cry_001` and
  its existing recording were preserved. The tracker remained byte-for-byte
  unchanged at 41 rows. All 20 manifest rows have license, independence and
  label statuses `pending`; no board recordings were made and no source is
  yet approved for playback or independent evaluation.
- The converted assets are local mono PCM16 WAV at 16 kHz; all 20 files were
  checked after import for presence and minimum two-second dimensions. The
  generated metadata, staging copies, import report and converted sources are
  Git-ignored under `data/`.
- Verification: `.venv-cnn\Scripts\python.exe -m unittest discover -s ml/tests_cnn -q`
  passed **66/66**. No application/firmware code changed,
  no firmware was built or flashed, no final CNN evaluation ran, and fold 5
  remained unopened.
- Next: manually review each source's license terms, provenance, label and
  independence before any playback; identify the separate non-cry sources;
  then continue with the existing PC4-triggered batch capture workflow. Keep
  all review fields pending until that review is complete.

### Phase 6B.6 follow-up: 20 Mini Speech Commands non-cry sources prepared

- The extracted folder contains 16,000 `.wav`-named entries, of which 8,000
  are macOS `._` sidecars, not audio. The remaining 8,000 are organized into
  eight command folders with 1,000 regular WAV files each. The local README
  identifies this as an excerpt of Speech Commands and directs users to the
  original for license information. Google's Speech Commands announcement
  and TensorFlow's mini-dataset tutorial identify CC BY 4.0 and the official
  mini archive; sources are linked in the metadata via the TensorFlow tutorial.
- Generated
  `data/ml/board_eval/sources/mini_speech_commands_staging/metadata.csv` and
  20 exact two-second playback WAVs from 40 one-second original utterances.
  Each playback candidate concatenates two different original recordings;
  no source was repeated and no padding was added. The selection uses 40
  distinct filename speaker IDs across the 20 pairs, five utterances from
  each of the eight command folders. Metadata retains both original relative
  filenames, speaker IDs, utterance indexes, command folders and source PCM
  SHA-256 values. IDs follow the Speech Commands filename convention
  (`speakerid_nohash_utterance`); speaker identity and utterance labels still
  require human review.
- Source screening excluded macOS sidecars, noncanonical/unreadable WAVs,
  unexpected dimensions, near-clipped or silent samples, and duplicate source
  PCM. Of 8,000 regular WAVs, 6,806 passed those technical screens. The
  importer accepted all 20 composites and rejected none. Its report found no
  metadata or local practice/board overlap. Five local one-second practice
  files were below the importer's standard two-second reference limit; an
  additional exact one-second PCM comparison against local `data/audio/`
  files found no matches. These checks do not prove independent origins or
  compare against every ESC-50 training recording; independence reviews
  remain pending. No ESC-50 fold data was opened.
- Imported **20 non-cry candidates, 0 rejected** into the existing blank
  `non_cry` source slots. All 20 previously imported cry slots were checked
  against their retained source metadata and remain populated. `cry_001` and
  its WAV remain unchanged. The 41-row tracker remained byte-for-byte
  unchanged. All 40 source entries have license, label and independence
  reviews pending. The generated metadata, playback inputs, converted WAVs
  and reports are ignored under `data/`.
- The readiness function ran and reported 20 available sources per class,
  zero source slots remaining, zero manifest validation errors, 40 human
  reviews pending, and 20 board recordings still needed per class. It is not
  ready for capture until the human reviews are complete; no board audio was
  captured. ESC-50 fold 5 remained unopened and no CNN inference ran.
- Verification: `.venv-cnn\Scripts\python.exe -m unittest discover -s ml/tests_cnn -q`
  passed **66/66**. Imported non-cry WAVs were checked for
  SHA-256 agreement and exact mono PCM16 16 kHz / 32,000-sample dimensions.
- Preservation note: the existing batch CLI's `--import-dataset` branch does
  not forward its `--report` argument to the importer. This run therefore
  replaced the previous ignored `dataset_import_report.json`; a copy of the
  current Mini Speech Commands report is saved as
  `dataset_import_report_mini_speech.json`. The manifest, tracker and source
  recordings were not overwritten. No application code was changed to fix
  this CLI behavior in this data-preparation task.

### Phase 6B.6: 40-source review triage (human approvals still required)

- Read-only validation matched all 40 manifest source IDs to the two 20-row
  metadata CSVs. Required attribution/source/license fields were present; all
  source WAVs exist and match recorded SHA-256 values. The 40 prepared inputs
  are mono PCM16, 16 kHz, and at least two seconds. The 40 Mini Speech
  Commands originals also exist and match their PCM hashes; each is one second,
  and the 40 filename-derived speaker IDs are distinct. No structural
  validation errors or review rejections were reported.
- The Donate-a-Cry README states ODbL 1.0 for the database and DbCL 1.0 for
  its contents. ODbL governs database rights; DbCL grants content copyright
  use subject to ODbL conditions. The source's uploader identities, clip-level
  rights and reason tags are not independently verified. The Mini Speech
  Commands tutorial identifies the mini archive as part of Speech Commands,
  collected by Google and released under CC BY; each two-second candidate
  combines two distinct one-second originals, with both original filenames,
  speaker tokens and PCM hashes retained. Attribution adequacy and rights in
  the selected recordings still require human confirmation.
- Automated checks found distinct local source files and no checked local
  practice/board PCM matches. This does not prove Donate-a-Cry UUIDs represent
  distinct people, confirm clip labels, establish independence from all
  training/practice material, or make each Mini composite an accepted
  independent candidate. Human listening and provenance/overlap review remain
  required for all 40 candidates.
- Readiness: 20 sources per class, zero source slots remaining, zero
  validation errors, 40 source reviews pending; 20 accepted board recordings
  per class still needed. **No source is currently eligible for batch capture**
  because license, label and independence statuses remain pending. No reviews
  were approved automatically. Manifest, metadata, tracker and audio were
  preserved; tracker remains 41 rows and `cry_001` remains approved for quality
  with uniqueness pending. No tests were rerun for this read-only review; the
  preceding import run recorded 66/66 CNN tests passing. No capture, inference,
  fold-5 access or firmware action occurred.
- License references checked: [ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/),
  [DbCL 1.0](https://opendatacommons.org/licenses/dbcl/1-0/),
  [TensorFlow Speech Commands tutorial](https://www.tensorflow.org/tutorials/audio/simple_audio),
  and [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).

### Phase 6B.6: interactive source-label review workflow

- Added `ml/review_audio_sources.py` and the
  [source-review guide](ml/phase6b6-source-review.md). It displays the
  recording label, original ID, source details, creator/attribution, license,
  URL, review statuses and automated consistency/overlap findings, then plays
  the prepared two-second WAV on Windows. The operator can approve/reject the
  displayed label, skip it, or stop.
- Reused the batch manifest/audio validator, Windows WAV playback, and dataset
  readiness overlap scan. The offline license check compares each manifest row
  with its local metadata CSV and known Donate-a-Cry or Speech Commands license
  statement; it reports consistency only and never approves rights or
  attribution. License and independence fields are left unchanged. Label
  decisions alone update `label_review_status` plus the shared reviewer/date/
  note fields; the tracker is read-only.
- Updates are atomic and compare the manifest hash before saving. Source WAV
  hashes are checked around playback; concurrent manifest changes cause the
  review to stop instead of overwriting. The readiness check writes to a
  temporary report path. It checks only known local overlap references and
  ESC-50 markers; it does not access ESC-50 fold data or prove external source
  independence.
- Validation: `ml/tests_cnn` passed **70/70**; Python compilation, CLI help,
  and `git diff --check` passed. A no-save preflight against the real manifest
  checked all 40 metadata/license statements (40 matched), found zero known
  local overlap records, and confirmed the manifest and tracker hashes stayed
  unchanged. That smoke run used a no-op playback callback and quit before any
  label decision; it did not play audio through a speaker.
- Run the human review from repository-root PowerShell with
  `\.venv-cnn\Scripts\python.exe -m ml.review_audio_sources --reviewer "Your Name"`.
  The existing 40 source rows still need actual listening and separate license
  and independence review; no actual label, rights, or independence status was
  approved by this implementation or its smoke run. No capture, CNN inference,
  fold-5 access or firmware action occurred.

### Phase 6B.6: cry-label audio playback repair and rejected-source reassessment

- Current manifest label status is **13 approved cry, 7 rejected cry, 0 approved
  non-cry, and 20 rejected non-cry**. The 7 cry entries are the only cry rows
  selected by the new `--label cry --rejected-only` review filter. A no-save
  preflight exercised one temporary playback copy and confirmed the filter
  selects 7; manifest and tracker hashes remained unchanged.
- The old reviewer passed the prepared WAV directly to Windows playback at its
  native 16 kHz level. All current prepared WAVs validate as mono PCM16 at
  16 kHz. The 7 rejected cry files have zero near-clipped samples; their
  measured peak range is about -34.6 to -1.6 dBFS. This does not establish
  whether any remaining crackle is in the recording or speaker output. Review
  playback now creates a temporary 48 kHz PCM16 copy, peak-limited to -9 dBFS
  with at most 12 dB gain; it reports source peak/RMS and near-clipping, and
  leaves the original WAV unchanged.
- Rejected sources can be replayed with `p` and reassessed. `u` records a
  human-declared unusable audio source with a required reason; `r` rejects the
  label without asserting that the audio is unusable. Previous review notes are
  retained and appended. License and independence states remain untouched, and
  no label is automatically approved. No replacement was made because no cry
  candidate has yet been confirmed unusable after the repaired playback.
- Run only the remaining rejected cry candidates with
  `\.venv-cnn\Scripts\python.exe -m ml.review_audio_sources --label cry --rejected-only --reviewer "Your Name"`.
  Current count remains 13/20 approved cry labels, leaving a gap of 7 labels to
  resolve; those may be reassessed and approved or, if explicitly found
  unusable, replaced later using unused Donate-a-Cry provenance with review
  states pending.
- Validation: `ml/tests_cnn` passed **74/74**; playback-copy format/level,
  replay, rejected-only filtering, history preservation, unusable marking,
  manifest race protection and tracker preservation are covered. Python
  compilation, CLI help and `git diff --check` passed. No speaker playback,
  capture, training, inference, fold-5 access, firmware action, commit or push
  occurred.

### Phase 6B.6: replacement of rejected cry candidates (2026-12-09)

- Replaced only `cry_014` and `cry_020` with two distinct unused Donate-a-Cry recordings. The existing importer accepted 2 candidates and rejected 0. The new source IDs are `7b0e160e-0505-459e-8ecb-304d7afae9d2-1437486974312-1.7-m-04-dc` (6.90 s) and `d6cda191-4962-4308-9a36-46d5648a95ed-1431159262344-1.7-m-04-bp` (6.82 s). Both originals are mono 8 kHz and were converted to mono PCM16 16 kHz; neither showed clipped or near-clipped samples, and both first-two-second signals were above the importer floor.
- Metadata records the corpus source URL, contributor attribution (not individually identified), unverified filename/folder tags, and the README terms: Open Database License 1.0 for the database and Database Contents License 1.0 for individual contents. The two source IDs and app-installation UUIDs differ. Importer and readiness overlap checks found no exact local practice, tracker-recording, or manifest overlap. License, independence, and label reviews remain pending; distinct app-installation UUIDs do not establish distinct people or global source independence.
- Each replacement row preserves the complete rejected manifest row in `replaced_source_history`; both old WAVs remain present with their original hashes. All other manifest rows are unchanged. The 41-row capture tracker and its SHA256 are unchanged.
- Label status is now 18 approved cry, 2 pending cry, 0 approved non-cry, and 20 rejected non-cry. Readiness remains blocked for human source reviews; manifest validation reports no errors and no detected overlaps.
- Review only the pending cry labels with `\.venv-cnn\Scripts\python.exe -m ml.review_audio_sources --label cry --reviewer "Your Name"`. The pending cry filter currently selects these two replacements. No label, license, or independence review was approved automatically. No CNN evaluation, ESC-50 fold access, firmware action, commit, or push occurred.

### Phase 6B.6: provenance review and audio attribution (2026-12-09)

- Added `ml/review_source_provenance.py` and extended the existing license
  consistency check to include both Donate-a-Cry metadata CSVs, including the
  replacement rows. The grouped review requires a rationale and exact typed
  confirmation per dataset and review kind; it writes only the chosen license
  or independence status, appends per-source history, preserves label history,
  and checks manifest/tracker hashes around atomic updates. No review decision
  was made in this task.
- Expanded `docs/attribution.md` with the separate Donate-a-Cry ODbL 1.0
  database / DbCL 1.0 contents declarations and Mini Speech Commands CC BY 4.0
  attribution, transformations, original-ID treatment, and the remaining
  rights/independence limits. The source-review guide now documents the
  confirmation workflow and optional folds-1-to-4-only raw comparison.
- Read-only provenance audit: 40/40 metadata/license statements matched (20
  Donate-a-Cry, including both replacements; 20 Mini Speech Commands); all 40
  original manifest IDs are distinct. Mini Speech Commands has 40/40 distinct
  underlying source clips and 40/40 distinct speaker IDs. Donate-a-Cry has
  20/20 distinct source IDs and installation UUIDs; UUID uniqueness is not
  evidence of distinct people. There were zero known local practice/board exact
  overlaps and zero source-ID matches against the 398 saved fold-4 validation
  clips. An additional one-second exact-window scan covered 18 local WAVs; it
  found no matches among fingerprintable audio, while 8 references could not
  yield an eligible one-second window. The existing readiness scan reports five
  local WAVs below its two-second minimum. `ESC50_ROOT` is unset, so raw
  training/validation audio comparison was unavailable. Fold 5 was not accessed.
- Readiness remains **blocked**: 40 sources have pending human reviews (license
  and independence), source supply is 20/20 per class with no remaining source
  slots, there are zero validation errors and zero detected overlaps, and 20
  accepted board recordings per class remain to be captured. Cry and non-cry
  labels remain as previously human-reviewed; this task changed no label
  status. The 41-row tracker SHA256 remains
  `a351e16075e3a8d80e477d872cf76f07748197aaf92a76d39f02c5216f34c384`; source
  manifest SHA256 remains
  `a3f2b32f41d05492ffea00f83b9afeac4c35692166e90427d3fe07b1417b4414`.
- Preview the decisions without writes using
  `\.venv-cnn\Scripts\python.exe -m ml.review_source_provenance --reviewer "Your Name" --audit-only`.
  Start the guided human decisions by omitting `--audit-only`; with raw ESC-50
  audio unavailable, independence approval requires explicit acknowledgment of
  the limited comparison scope. No CNN evaluation, fold-5 access, board capture,
  firmware action, commit or push occurred.

### Phase 6B.6: final source-independence comparison (2026-12-09)

- Located ESC-50 at
  `C:\Users\Lenovo\Downloads\ESC-50-master\ESC-50-master`. Compared all 40
  current manifest WAVs against 1,600 WAVs in folds 1-4 (400 per fold). The
  comparison used project-resampled mono 16 kHz PCM: full two-second samples
  and one-second candidate segments at 0, 0.5 and 1 second were searched as
  exact contiguous matches at any offset. Matches: **0**; unreadable fold-1-to-4
  WAVs: **0**. Fold 5 was not enumerated or opened.
- The available local practice/board scan reported zero exact overlap findings;
  saved fold-4 source-ID matches remain 0/398. The one-second scan covered 18
  local WAVs with no matches among those yielding eligible windows; 8 could not
  yield such a window, and the standard readiness scan has five references
  below its two-second minimum. This leaves an exact-comparison limitation for
  those references and does not rule out transformed, cropped, or re-recorded
  overlaps.
- No source review was changed. Labels and licenses are approved 20/20 per
  class; independence is pending 20/20 per class. Final readiness is blocked
  only on those 40 pending independence rows, with zero validation errors and
  zero detected overlaps; source slots remaining are zero and 20 board
  recordings per class remain to be captured. The manifest SHA256 remained
  `a08f295e5349520674e22ff63efd5ecfdbb47b5ebaccc4931a814523498d9325`; the
  41-row tracker SHA256 remained
  `a351e16075e3a8d80e477d872cf76f07748197aaf92a76d39f02c5216f34c384`.
- To record the human decisions after considering these results, run
  `\.venv-cnn\Scripts\python.exe -m ml.review_source_provenance --reviewer "Your Name" --kind independence --esc50-root "C:\Users\Lenovo\Downloads\ESC-50-master\ESC-50-master"`.
  The command rechecks folds 1-4, prompts separately for both dataset groups,
  and does not approve automatically. It requires acknowledgment of the local
  reference scan limitation before an independence approval. No training,
  fold-5 access, flash, commit or push occurred.

### Phase 6B.6: interactive board-capture quality review (2026-12-09)

- Inspected `batch_report.json` and the collection tracker. The report is
  `complete` with 40 technical capture passes, zero rejected captures, zero
  remaining slots, and 40 captures pending human review. The tracker has 41
  rows: the 40 batch captures are pending quality review and marked unique;
  `cry_001` remains outside this batch and unchanged.
- Added `ml/review_board_captures.py`. It reuses the source manifest validator,
  Windows WAV playback and the existing level-limited 48 kHz temporary playback
  copy. It checks the capture report, source metadata, tracker and PCM hashes;
  asks a human to confirm label/content, audibility, severe distortion and
  unintended playback/room contamination; and exposes approval only when all
  criteria pass. Rejections require a reason. It updates only
  `audio_quality_status`; decisions append to the separate local
  `capture_quality_review_history.json`. It does not modify WAVs, provenance,
  labels, uniqueness, batch report or non-batch tracker rows.
- Added the PowerShell workflow to the batch collection guide. Read-only
  `--audit-only` preflight passed: 40 matching report/tracker/WAV entries, 20
  cry and 20 non-cry; no playback or writes were performed. Current accepted
  reviewed captures are 0/20 per class; all 40 remain pending.
- Independent CNN evaluation is not ready. The current tracker validator also
  reports the preserved `cry_001` row as quality-approved while uniqueness is
  still pending, and `locked_manifest.json` does not exist. The reviewer prints
  these results after the human review; it does not lock a manifest or run the
  evaluator. No tests, CNN evaluation, training, fold-5 access, firmware,
  hardware, commit or push action occurred.
- Start listening from repository-root PowerShell with
  `\.venv-cnn\Scripts\python.exe -m ml.review_board_captures --reviewer "Your Name"`.

### Phase 6B.6: PC4-timing capture retake preparation (2026-12-09)

- Archived all 41 existing board WAVs and snapshots of `batch_sources.json`,
  `collection_tracker.csv`, `batch_report.json`, and
  `capture_quality_review_history.json` under
  `data/ml/board_eval_capture_archives/pc4_timing_retake_20261209T045934Z_593f9e14`.
  The archive index records SHA-256 and byte length for every archived file;
  all 45 indexed files verified. The archive is outside `board_eval/recordings`
  and is not referenced by the capture tracker.
- Reset only the five explicitly rejected recordings `cry_004` through
  `cry_008`: their old WAVs remain in the archive, their active files were
  removed to permit fresh captures, tracker provenance/capture fields are
  blank with audio quality and uniqueness pending, and their batch results are
  `remaining` with a fresh three-attempt allowance. The 41-row tracker remains
  intact. All other active recordings, including approved `cry_001`,
  `cry_002`, and `cry_003`, remain in place. The approved source manifest and
  seven-event review history are byte-for-byte unchanged.
- Updated the collector prompt and capture guide to say: press PC4 exactly
  once after playback starts and before it ends; do not press after playback
  finishes. Resume preserves the existing technical-capture review status for
  retained recordings so the capture reviewer can still validate the full
  active batch after the five retakes.
- Readiness checks: source preparation reports ready, with all 40 source
  reviews approved, no source validation errors, and no detected overlaps.
  Capture/evaluation readiness remains incomplete: two batch captures
  (`cry_002`, `cry_003`) are approved and unique, leaving 18 cry and 20 non-cry
  recordings to approve. `cry_001` remains blocked by pending uniqueness.
  `ml.board_audio_collection --validate` correctly fails while the five reset
  slots have no active WAV/provenance and the class minimums are unmet. The
  source dry-run and source readiness commands pass; no CNN evaluation or
  training, fold-5 access, hardware action, commit, or push occurred.
- Resume the five missing captures from repository-root PowerShell with
  `\.venv-cnn\Scripts\python.exe -m ml.batch_audio_collection --run --resume --port COM5 --baud 921600 --max-attempts 3`.

### Active inference cry confirmation update (2026-12-10)

- The active `predict_board_practice` inference path now confirms cry when
  either adjacent pair is positive: `(W1 AND W2) OR (W2 AND W3)`. Positives
  still mean score `>= 0.2567673921585083`. Three-window segmentation, silence
  filtering, log-mel features, normalization and CNN weights are unchanged.
  A sample-position gap or filename boundary resets adjacency, so skipped
  silent/discarded windows and separate recordings cannot form a pair.
- Fold-4 evaluation, locked-board evaluation and the five-window experiment's
  baseline call `confirmed_clips_three_consecutive` explicitly. Their
  historical three-consecutive rule and saved results remain reproducible.
- Focused tests passed: **43/43** across `test_cnn`, `test_board_practice`,
  `test_board_evaluation` (synthetic fixtures), and `test_five_window_practice`.
  `git diff --check` passed.
- SHA-256 comparison passed for all 69 protected files checked: 41 original
  board WAVs, the locked manifest, `cnn_evaluation_final.json`, and all files
  under `data/ml/step2a`. No evaluation was run on the locked recordings. The
  previously cited 10% retrospective recall projection was not recalculated;
  it remains a projection, not new independent evaluation evidence or a
  complete solution. Fold 5 was not accessed; no training, commit or push
  occurred.

### Standalone pretrained YAMNet-derived inference (2026-12-10)

- Added `ml/pretrained_cry_inference.py` as a development-only LiteRT path for
  the pretrained INT8 model. It uses YAMNet-compatible 16 kHz log-mel patches,
  runtime input quantization parameters, and output-logit dequantization before
  softmax and summing class probabilities 19 and 20. The input contract is a
  mono 16 kHz PCM16 WAV; automatic resampling/channel mixing is not provided.
- Added isolated tests for frontend shape and range, PCM scaling, padding,
  quantization, output interpretation, fake-interpreter tensor behavior, and
  actual LiteRT inference with a generated synthetic 440 Hz WAV. Result:
  **8/8 passed** using `.venv-cry`.
- The new score is not an accuracy result. No locked board recordings, ESC-50,
  original CNN, active event-confirmation code, or historical evaluation report
  were accessed or changed. The pretrained model artifact was read-only during
  synthetic inference. No training, hardware action, commit, or push occurred.

### Pretrained cry model: ESC-50 development evaluation (2026-12-10)

- Added a fold-limited WAV converter and development evaluator. Only ESC-50
  folds 1-3 audio paths are opened; 44.1 kHz mono WAVs are converted in a
  temporary directory to 16 kHz PCM16 using the SciPy polyphase resampler.
  Existing standalone model preprocessing and weights are unchanged.
- Before dataset scoring, the model's actual INT8 output was independently
  dequantized with its output scale/zero point, softmaxed over 521 logits, and
  classes 19+20 summed. This matched `ml.pretrained_cry_inference` exactly on a
  synthetic patch (absolute score delta 0.0). The documented output contract is
  521 raw INT8 logits with this class-probability sum as the cry score.
- Folds 1-2 supplied 800 threshold-selection clips (16 cry, 784 noncry). Their
  maximum-F1 candidate was 0.50. Metadata inspection found two source IDs shared
  with fold 3 (`131943`, `134049`); the corrected run excluded those fold-3 WAVs
  before opening them. The source-disjoint fold-3 set contains 398 clips (8 cry,
  390 noncry across 49 negative categories). The per-file CSV has 1,198 rows.
- On fold 3, the pre-listed 0.10 candidate yielded TN=381, FP=9, FN=0, TP=8
  (F1=0.640, recall=1.000). The folds-1/2-selected 0.50 threshold yielded
  TN=390, FP=0, FN=7, TP=1 (F1=0.222, recall=0.125), showing threshold
  instability. Fold 3 is held out by ESC-50 source ID from threshold selection,
  but cross-dataset overlap with AudioSet/private model sources is unverified;
  this is not a strict independent accuracy estimate or board validation.
- Results and attribution are in
  `reports/pretrained_cry_dev/esc50_folds1-3_20261210T032355Z/`. The earlier
  1,200-row run is retained with a correction note because it included the two
  shared-source fold-3 clips. ESC-50 CC BY-NC 3.0 terms and individual clip
  attribution are recorded; no WAVs are copied into the report.
- Focused tests: **14/14 passed**, including the existing standalone inference
  tests, score interpretation, candidate-threshold confusion matrices, fold
  gating and source-ID exclusion. `git diff --check` passed. The locked board
  recordings, manifest, original CNN evaluation report, fold 4/5 audio, active
  event rule and model artifact were not modified. No training, firmware,
  hardware, commit or push occurred.

### Phase 6 application coordination (2026-12-10)

- Audited the current default firmware and separate RW007 DHCP diagnostic. The
  default image already starts AHT21, AP3216C/ICM20608, microphone DMA/features,
  logging and status LED tasks. The DHCP image was a separate `main()` and had
  no reconnection loop or application event transport. The firmware has no
  CNN/YAMNet runtime, LCD driver, buzzer task or general button task.
- Split `AppTasks_Create()` from scheduler startup so an opt-in
  `rt_spark_phase6` build can start the existing sensor/audio/log/LED tasks and
  the existing RW007/lwIP owner under one FreeRTOS scheduler. The existing
  `rt_spark` and standalone Wi-Fi diagnostic profiles remain available.
- Added a 16-entry fixed RAM event buffer for sensor/audio/Wi-Fi state changes.
  When full it discards the oldest entry and increments a visible drop counter;
  consumers must peek and acknowledge only after delivery. No network protocol
  was added, so this buffer currently retains events but does not transmit them.
- Added a provider-based cry-inference interface that remains disabled unless
  an implementation is installed and explicitly marked approved. There is no
  embedded classifier provider, no classifier-to-alert path is active, and no
  alert can be generated from an unapproved provider. The existing adjacent-two
  event-confirmation rule and Python ML files were not changed.
- Expanded runtime diagnostics to include stack high-water marks for all five
  app tasks, minimum/free heap, logger and audio-stat queue drops, and event
  buffer occupancy/drops. The health line also reports maximum sensor/audio
  queue delay and event residence time through acknowledgement. Sensors,
  audio, Wi-Fi, and logging continue as separate tasks; network operations
  remain in the lower-priority Wi-Fi owner.
- Verification: `python -m platformio test -e native` passed **187/187**;
  `python -m platformio run -e rt_spark` passed (36,828 B RAM, 33,428 B flash);
  `python -m platformio run -e rt_spark_phase6` passed (61,012 B RAM,
  65,300 B flash); the standalone `rt_spark_wifi_dhcp` compatibility build
  passed (57,580 B RAM, 46,268 B flash). PlatformIO emitted only existing
  unused-parameter warnings
  from the STM32 HAL flash driver. Build success does not establish runtime
  heap headroom or board behavior; neither image was flashed.
- Remaining Phase 6 blockers: Wi-Fi auto-reconnect after link loss is not
  implemented; application-level event transport and its security/protocol
  remain undecided; the embedded cry classifier is unavailable/unvalidated;
  display, buzzer, and UI button tasks are absent; integrated scheduling,
  memory headroom, and sensor/audio behavior still require board testing. No
  locked recordings, manifest, ESC-50 audio, ML evaluation reports or model
  weights were read or changed. No training, flash, commit or push occurred.

### Phase 6 network event delivery (2026-12-10)

- Added an opt-in FreeRTOS sender task for the existing 16-entry application
  event buffer. It waits for RW007 link and DHCP readiness, sends one fixed-size
  HTTP POST at a time over the existing lwIP raw-TCP stack, and acknowledges
  only the matching queue head after complete HTTP response headers with a 2xx
  status. Connection errors, non-2xx replies, malformed/oversized responses,
  and timeouts leave the event queued.
- Request size is capped at 320 bytes and response parsing at 256 bytes. The
  sender uses a 5-second default deadline (configurable up to 30 seconds),
  retries after 1, 2, and 4 seconds, then uses a 30-second retry cooldown.
  Retries continue at that capped interval so events remain eligible after a
  prolonged outage. The task has priority 1 and a 320-word stack; it does not
  run in microphone or sensor task context.
- Backend IPv4 address, port, path, and timeout are set through the ignored
  local `include/network_event_config.h`, copied from
  `include/network_event_config.example.h`. Delivery is disabled by default.
  Added a small Python development receiver at `tools/network_event_receiver.py`;
  it returns HTTP 204 and deduplicates sequence IDs in memory for its process
  lifetime. This transport is plain HTTP with no authentication or TLS.
- Verification: `python -m platformio test -e native` passed **194/194**;
  `python -m unittest tools.test_network_event_receiver` passed **2/2**.
  `rt_spark` built at 36,828 B RAM / 33,428 B flash;
  `rt_spark_wifi_dhcp` built at 57,580 B / 46,268 B;
  combined `rt_spark_phase6` with delivery disabled built at 61,796 B /
  81,196 B; the enabled sender compile with a temporary documentation-only
  placeholder endpoint built at 62,792 B / 87,640 B. The enabled build adds
  996 B of statically reported RAM; its task requests another 1,280 B stack
  plus the FreeRTOS task control block from heap at runtime. The temporary
  ignored configuration was removed. PlatformIO build success does not verify
  runtime heap headroom or backend communication.
- The user-reported prior sensor, microphone, FreeRTOS, RW007 association,
  DHCP, and event-buffer hardware results remain the baseline; this new sender
  has not been flashed or hardware-tested. Remaining checks are board heap
  measurement with delivery enabled, end-to-end delivery against a reachable
  development receiver, outage/reconnect behavior, and backend idempotency.
  Delivery is at-least-once if the receiver accepts an event but its response
  is lost; production TLS/authentication and durable storage are not provided.
  No sensor/audio/ML code or rules, recordings, manifests, or historical
  evaluations were changed. No commit or push occurred.

### Phase 6 Wi-Fi and DHCP recovery (2026-12-10)

- Updated the existing `wifi_worker` to keep draining RW007 protocol exchanges
  while disconnected, accept a new JOIN only after finalizing the prior attempt,
  and retry scans/association with 1, 2, 4, 8, 16, then capped 30-second
  backoff. Initial JOIN failures and later hotspot outages now return to the same
  recovery path without resetting the MCU, recreating the netif, or adding a
  FreeRTOS task.
- Added lwIP-core DHCP retries for `START_FAILED` and `TIMED_OUT` using the
  existing netif and TCP/IP callback/timer context. Retry and acquisition timers
  are cancelled on disconnect or DHCP BOUND, and the lifecycle prevents duplicate
  retry scheduling. Existing event queue and success-only acknowledgement
  behavior are unchanged.
- Added native cases for initial/second JOIN, disconnect cycles, stale callbacks
  while no JOIN is active, retry deadlines/backoff, DHCP start failure/timeout,
  and event retention until successful acknowledgement.
- Verification: `python -m platformio test -e native` passed **197/197**;
  `python -m platformio run -e rt_spark_phase6` succeeded at **62,808 B RAM**
  and **89,060 B flash**. Compared with the enabled network-event build before
  this change, linker-reported static RAM increased 16 B and flash increased
  1,420 B. The reconnect logic adds no FreeRTOS task, queue, or dynamic
  FreeRTOS-heap allocation; DHCP timers use lwIP's existing timeout pool. The
  configured FreeRTOS heap remains 32 KiB. Runtime heap and recovery behavior
  still require board verification.
- No board upload or hardware test was performed. The RW007 callback wire format
  contains no JOIN generation token, so the firmware rejects stale CONNECT
  callbacks while no attempt is active; a callback delayed until a later
  ASSOCIATING attempt cannot be distinguished from that attempt using the
  current protocol. No recordings, manifests, ML models, or historical reports
  were accessed or changed. No commit or push occurred.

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
  they were not independently exercised in this session.

### Phase 6 LCD integration investigation (2026-12-10)

- Read-only inspection of the ST7789V3 reference confirmed an 8-bit parallel
  interface through FSMC bank 3 (NE3), with A18/PD13 selecting command versus
  data at 0x68000000 and 0x68040000. Its generic RGB565 drawing primitives are
  potential starting points; its storage-product `SAFE`/`RISK` screens must
  not be reused for cry-monitor status.
- The current STM32CubeF4 1.28.3 PlatformIO package contains the SRAM/FSMC HAL
  driver, but the project HAL configuration does not enable `HAL_SRAM_MODULE_ENABLED`
  or include its header. No LCD driver or display task is currently in the
  Phase 6 source set.
- The schematic LCD pins listed in `docs/hardware-facts.md` do not overlap the
  current sensor buses, I2S3/I2S3ext, RW007 SPI2, USART1, or SDIO pins. The
  reference `board_pins.h` also contains a PA7 LED-matrix mapping that differs
  from this project's documented PA8 mapping; its pin header must not be copied.
  The reference FSMC init additionally configures unused PD7, and its comment
  points to a separate `board_lcd_fsmc.c` that is absent from that repository.
- Proposed integration: enable the HAL SRAM module in the Phase 6 build; add a
  single-owner ST7789 driver and a priority-1 display task; feed it bounded
  sensor/audio/Wi-Fi status events; redraw only dirty rows at a capped rate;
  use no framebuffer. Show `CRY DETECTION UNAVAILABLE` until an approved
  inference provider is active. Keep LCD initialization failure non-fatal.
- Remaining hardware checks: verify panel reset/backlight polarity and visible
  orientation, command/data offset, RGB/BGR order, panel row offset, FSMC write
  timing against the actual panel, and audio/network behavior during repeated
  bounded display updates. The reference repository is MIT-licensed; any port
  must retain its attribution and permission notice.
- No firmware code, tests, board state, or build configuration changed during
  this investigation. No build, flash, commit, or push was performed; the plan
  awaits approval before implementation.

### Phase 6 LCD integration software implementation (2026-12-10)

- Added an ST7789V3 8-bit FSMC bank-3 driver using only the LCD pins listed in
  `docs/hardware-facts.md`. The adapted Lab 4 FSMC setup and command/window
  operations retain their MIT attribution and notice. The display uses RGB565,
  the NE3/A18 command and data addresses, and conservative asynchronous timing
  values (address setup 4, address hold 2, data setup 12 HCLK cycles).
- Enabled the STM32Cube SRAM HAL only in the Phase 6 LCD build. The low-priority
  DisplayTask is the sole LCD owner and updates at a fixed one-second period
  with `vTaskDelayUntil()`. It draws only changed text rows and uses no
  framebuffer. Initialization waits yield to other tasks; LCD init failure
  leaves the rest of the application running.
- LogTask remains the sole consumer of existing sensor/audio queues and
  publishes one latest-value status snapshot through a length-one overwrite
  queue. Wi-Fi transitions update a short critical-section-protected status
  value. Existing sensor queues, Wi-Fi/DHCP recovery, HTTP delivery, and event
  buffering logic are otherwise unchanged. Optional display allocation occurs
  after the Wi-Fi worker is created. It is skipped below 7 KiB free heap,
  budgeting up to 3 KiB for display allocation and preserving a 4 KiB reserve.
  The display task stack is 384 words (1,536 bytes).
- The LCD shows temperature, humidity, ambient light, Wi-Fi state, audio
  monitoring state, and `CRY DETECTION` / `UNAVAILABLE`. Invalid and stale
  readings have explicit states; the UI does not report a normal or safe
  condition.
- Software verification: `python -m platformio test -e native` passed
  **205/205 tests**; `python -m platformio run -e rt_spark_phase6` succeeded at
  **62,936 B RAM / 92,856 B flash**. Relative to the preceding recorded Phase 6
  build, this is +128 B image RAM and +3,796 B flash. Runtime display task and
  queue storage use the FreeRTOS heap and will be measured by the existing
  heap log and display task high-water mark after board testing.
- No board flashing or hardware test was performed. Before accepting LCD
  operation, check visible orientation/color order and row offset, reset and
  backlight polarity, FSMC write timing on the panel, and audio/sensor/Wi-Fi
  behavior during display updates. No commit or push occurred.

### Phase 6 local LED, buzzer, and button controls (2026-12-11)

- Replaced the blink-only output task in `rt_spark_phase6` with a single
  controls task that owns PF11/PF12 and PB0. Outputs are initialized inactive
  before output mode is enabled; the common-anode LEDs are written active-low
  and the active buzzer active-high. Non-Phase-6 profiles retain the prior LED
  task.
- Added the HAL-independent `local_controls` state machine. NORMAL requires
  fresh, valid AHT21, AP3216C, ICM20608 and audio status, plus RW007 association,
  lwIP link-up and DHCP BOUND. Failed, unknown, missing or stale measurements,
  audio warning/overrun/fault, disconnected Wi-Fi, DHCP failure or stale
  connectivity status select FAULT. ALERT is supported only for an explicit
  unique validated event ID; no current producer supplies one, and no cry
  inference or fabricated alert is connected. The display continues to report
  `CRY:UNAVAILABLE`.
- Buttons use one 10 ms polling owner, 30 ms stable-input debounce, one action
  per press, and release-to-rearm. A button held at startup is ignored until
  released, including the optional WAV long-press action. LEFT acknowledges
  only the current alert ID, DOWN toggles audible
  mute, RIGHT starts a bounded nonblocking LED/buzzer self-test, and UP is
  reserved. Faults and alerts override self-test output; mute and acknowledge
  leave visual indicators active.
- The optional `rt_spark_audio_wav` profile retains its standalone PC4 capture
  behavior. If WAV dumping is enabled together with Phase 6 controls, the
  controls task owns PC4: a short RIGHT press runs self-test and a one-second
  hold requests WAV capture from AudioTask, avoiding concurrent GPIO polling
  and buzzer contamination during a capture.
- Extended the existing status snapshot with ICM and DHCP/link readiness plus
  local state/mute. LogTask remains the snapshot publisher and DisplayTask the
  only LCD writer. No sensor queues or event-buffer semantics changed.
- Software verification: native suite **221/221 passed**;
  `rt_spark_phase6` built at **63,072 B RAM / 94,892 B flash**;
  `rt_spark_audio_wav` built at **38,500 B RAM / 36,772 B flash** and baseline
  `rt_spark` at **36,828 B RAM / 33,428 B flash**. A temporary Phase 6 + WAV
  build also passed at **64,736 B RAM / 97,904 B flash**; its temporary
  PlatformIO environment was removed after verification. Relative to the
  preceding Phase 6 LCD build, the Phase 6 image increased 136 B RAM and
  2,036 B flash. The controls task uses the existing 256-word (1,024-byte)
  output-task stack allocation. No task or queue was added; the existing
  length-one display mailbox item grew by 32 bytes. The loop performs no
  dynamic allocation. Runtime free-heap and stack watermark remain board
  measurements. Builds reported only existing unused-parameter warnings in
  the STM32Cube HAL flash driver.
- No firmware was flashed or hardware-tested. Verify LED polarity/color,
  buzzer sound and mute, button debounce/actions, self-test cancellation, and
  PC4 behavior on the applicable WAV-debug image. No ML artifact, dataset,
  classifier, Wi-Fi recovery behavior, credential, commit or push was changed.

### Phase 6 LCD, local controls, and network hardware validation (user-reported, 2026-12-11)

- The user reports that the ST7789V3 physically displayed readings. RIGHT
  (PC4) triggered the red/blue LED and buzzer self-test, and DOWN (PC1) muted
  and unmuted the buzzer.
- During a Wi-Fi outage, the red and blue fault LEDs alternated. Reconnecting
  Wi-Fi restored the normal LED state without resetting the board. The RW007
  associated and DHCP assigned an address.
- The development HTTP receiver printed 12 event records with contiguous
  sequence numbers 0 through 11. RT-Spark reported `events=0/0` after delivery.
- At approximately 600 seconds uptime, free heap was 9,384 bytes. Audio DMA
  reported zero overruns; log and audio queues reported zero drops.
- These observations validate the listed LCD, local-control, reconnection,
  DHCP, and event-delivery behaviors in that run; they do not establish that
  every Phase 6 requirement is complete. LEFT (PC0) acknowledgement with a
  real alert has not been physically verified. Cry inference remains disabled
  and unavailable. Long-duration reliability testing is not complete.

### Phase 7A.1 combined Phase 6 + WAV diagnostic profile (2026-12-11)

- Added the opt-in `rt_spark_phase6_wav_diag` PlatformIO environment by
  extending `rt_spark_phase6` and adding the existing AS2F stream/frame/queue
  sources, `AUDIO_WAV_DUMP=1`, and USART1 at 921600 baud. The original
  `rt_spark_phase6` section and its configuration remain unchanged. The new
  profile retains Phase 6 sensing, microphone DMA, display, local controls,
  RW007/lwIP, DHCP, and HTTP event-delivery code. No sampling or DMA settings
  changed; cry inference remains disabled.
- Reused the existing PC4 controls logic: a short press/release starts the
  self-test; a one-second debounced hold requests WAV capture exactly once,
  and release after that action does not start the self-test. Existing native
  tests cover short/long presses and startup-held behavior. In the diagnostic
  build only, USART1 text logs are suppressed while the AS2F stream is active
  so text cannot split the receiver's binary frame sequence. Network and
  application tasks continue; text diagnostics occurring during the bounded
  capture can be omitted.
- Documented capture timing: the two-second WAV begins about 1.03 seconds
  after physical press (30 ms debounce plus the one-second hold threshold and
  polling interval). A source for aligned manual capture must continue for
  about 3.1 seconds, with the target sound during the two seconds after the
  trigger. The existing batch collector plays a fixed two-second excerpt, so
  that playback procedure is not aligned for this combined image; manual
  `capture_wav.py` capture is documented. The standalone WAV profile remains
  available for its original short-press batch workflow and does not retain
  the Phase 6 application.
- Static WAV queue and UART frame storage add **1,664 B** of linker-reported
  RAM versus Phase 6; flash increases by **3,028 B**. The WAV block queue is a
  four-slot static buffer (160 PCM samples per slot) and the UART frame buffer
  is static. No FreeRTOS task, RTOS queue, task stack, or repeated runtime heap
  allocation was added; the existing 32 KiB FreeRTOS heap configuration and
  existing task stacks are unchanged (Log and Audio: 512 words each; Controls:
  256 words). Runtime heap headroom and serial behavior still require board
  measurement.
- Software validation: `python -m platformio test -e native` passed
  **221/221**; `python -m platformio run -e rt_spark_phase6` succeeded at
  **63,072 B RAM / 94,892 B flash**; and
  `python -m platformio run -e rt_spark_phase6_wav_diag` succeeded at
  **64,736 B RAM / 97,920 B flash**. The first full firmware builds emitted
  only the existing unused-parameter warnings in the STM32Cube flash HAL.
  PlatformIO needed access to its existing user-level cache for the test and
  builds. No firmware was uploaded or hardware-tested. No model, dataset,
  locked recording, or evaluation artifact was accessed or changed; no commit
  or push occurred.

### Phase 7A.1 first microphone capture domain comparison (2026-12-11)

- Compared only the supplied ESC-50 `4-167077-A-20.wav` (fold 4,
  `crying_baby`, source ID 167077) and
  `data/audio/phase7a1_diag_20261211_112000.wav`. The source is fold-4
  validation/model-threshold-selection material, so this paired diagnostic is
  development-only and is not independent evidence.
- The source is mono PCM16, 44.1 kHz, 5.0 s; the RT-Spark WAV is mono PCM16,
  16 kHz, 2.0 s. Neither contains full-scale samples. Full-file peak/RMS are
  -0.44/-20.00 dBFS (source) and -8.62/-27.22 dBFS (board). The existing
  `mono_16k` and `log_mel` preprocessing, saved normalization, and frozen
  seed-2026 epoch-31 checkpoint were used without changes.
- PCM and standardized log-mel alignment peaks agree at a source offset of
  about 1.772 s (2.25 ms disagreement; absolute PCM correlation 0.556, signed
  -0.556; log-mel correlation 0.951). No playback/button timestamps were
  recorded; this offset is about 0.74 s later than the expected 1.03 s if the
  press had coincided with playback start.
- At the frozen threshold `0.2567673921585083`, all three exactly aligned
  board/source one-second windows are NON_CRY. Board scores are 0.000235,
  0.000350 and 0.000144; aligned source scores are 0.011457, 0.008123 and
  0.002419. The original file also has positive windows outside the exact
  aligned starts (0.953 at 1.0 s, 0.411 at 1.5 s, 0.999940 at 3.5 s and
  0.999985 at 4.0 s); the two-second board capture does not contain a complete
  one-second source window at those offsets.
- The matched segment has RMS -28.78 dBFS on source versus -27.22 dBFS on
  board (+1.57 dB), but its mel-band differences are substantial: mean
  absolute 7.87 dB, with -20.40 dB near 127 Hz and +13.91 dB near 774 Hz.
  This is evidence of end-to-end playback/room/microphone/codec domain shift,
  but does not isolate the microphone response. No matched-window decision
  disagreement was shown; a full cry-positive segment still needs a controlled
  capture to assess classifier transfer.
- Results and repeatable script are under the ignored
  `data/ml/phase7a1_domain_comparison/` directory. No training, threshold
  tuning, event-rule change, firmware action, fold-5 access, historical locked
  board recording access, commit, or push occurred.

### Phase 7B cry-detection model improvement plan (2026-12-11)

- Planning only. The frozen Step 2A CNN, its selected checkpoint, normalization,
  threshold, training artifacts, and historical reports remain the reproducible
  baseline. No training, threshold selection, firmware change, or classifier
  activation was performed for Phase 7B.
- Phase 7A.1 observed an end-to-end playback/room/microphone/codec acoustic
  mismatch. Its effect on cry-positive detection is unconfirmed: the captured
  pair did not contain a complete aligned cry-positive window, and the source
  came from fold 4, which had already been used for model and threshold
  selection. No further source-to-board recordings are planned at this stage.
- Candidate data sources for a separately approved development run are the
  existing Donate-a-Cry corpus (ODbL 1.0 for the database and DbCL 1.0 for
  individual contents; retain attribution and audit contributor-tagged labels)
  and BABYCRY-UJM-AXA (Zenodo lists CC BY 4.0; 81 GB, with sensitive neonatal
  metadata that should be minimized and reviewed before access/use). CryCeleb
  is CC BY-NC-ND 4.0 and gated; it is not a default training source until its
  access and derivative-model implications are reviewed. See the Phase 7B
  plan sources: [Donate-a-Cry license/readme](https://github.com/gveres/donateacry-corpus/blob/master/donateacry_corpus_cleaned_and_updated_data/README.md),
  [BABYCRY-UJM-AXA record](https://zenodo.org/records/19205929), and
  [CryCeleb2023 dataset card](https://huggingface.co/datasets/Ubenwa/CryCeleb2023).
- Proposed experiments keep the 40x97 feature pipeline and CNN architecture
  fixed first, compare the frozen baseline with source-disjoint data-diversity
  and training-only acoustic-augmentation arms, and group every split by infant,
  source recording, and session before windowing. Exact and near-duplicate
  checks, label/rights review, train-only normalization, and per-run source/hash
  manifests are required. Fold 4 may be reported only as historical development
  reference; fold 5 and historical locked board WAVs remain inaccessible.
- Candidate selection must predeclare a false-alert budget and optimize cry
  event sensitivity subject to it, with class-wise clip/event metrics, grouped
  confidence intervals, multi-seed reporting, and false positives on varied
  non-cry hard negatives. Preserve the historical Step 2A event protocol for
  reproduction and separately report the unchanged active adjacent-two-of-three
  rule. Freeze candidate hashes, preprocessing, threshold, and rule before any
  future independent board evaluation. Awaiting approval before implementation.

### Phase 7 Milestone 1: local SQLite event backend

- Added a FastAPI `POST /events` endpoint that accepts the existing STM32 JSON
  fields `sequence`, `timestamp_ticks`, `type` and `value`. Input checks reject
  extra/missing fields, non-integer values, out-of-range values, unknown event
  types, non-JSON content and request bodies over 256 bytes. Successful replies
  use HTTP 204 only after SQLite commits. Storage failures return HTTP 503 with
  a one-second retry hint.
- Exact duplicate four-field payloads are safely acknowledged without another
  row. A reused sequence with different fields is stored as a separate event.
  The current board payload has no device or boot ID, so reliable identity
  across board restarts requires adding both identifiers in a later protocol
  change.
- Added backend installation/run/test and restart-verification instructions in
  `backend/README.md`. The local development service binds to `127.0.0.1` by
  default and has no authentication while the STM32 client uses plain HTTP.
  Wider network exposure requires authenticated device identity, TLS,
  rate-limiting, firewall configuration and secure deployment settings.
- Backend tests passed **17/17** on Python 3.14.0 with FastAPI 0.168.4,
  including event persistence, exact retries, sequence reuse, strict payload
  rejection, request-size and content-type errors, restart persistence and a
  retryable database failure response. The test run emitted one upstream
  Starlette deprecation warning about its current HTTPX-backed test client.
- No firmware, ML code, datasets, credentials or submission artifacts were
  changed. No firmware build/flash, commit or push occurred.

### Phase 7 Milestone 2: backend monitoring APIs

- Added chronological `GET /events` history with bounded `limit` and `offset`,
  total count, and persistent acknowledgement timestamps. Added idempotent
  `POST /events/{id}/ack` with 404 for an unknown database event ID.
- Added `GET /status` with the newest stored event, latest record for each
  current event type, server receive time as `last_seen_at`, and explicit
  `freshness_state=unknown`, `stale=null`, `offline=null`. Existing firmware
  state-change events do not act as heartbeats, so an old event alone does not
  mark the device stale or offline.
- Startup now performs a transactionally protected additive migration of the
  Milestone 1 database, adding `acknowledged_at_utc` and lookup indexes without
  removing existing rows. The LocalAppData database was exercised with both
  monitoring GET endpoints. Its existing event fields and receive timestamp
  remained unchanged. The new acknowledgement column was present and null.
- Backend suite passed **28/28** tests, including chronological pagination,
  persistent/idempotent acknowledgement, unknown/stale state behavior,
  existing-schema migration, and 503 responses for database failures. Python
  compilation and `git diff --check` passed. The run still emits one upstream
  Starlette deprecation warning for the HTTPX-backed test client.
- Proposed future board status: send a type-7 aggregate health snapshot every
  30 seconds, with existing local-control fault bits in `value`, plus stable
  device and per-boot IDs for grouping and reboot-safe deduplication. The
  backend could initially call a device stale after 90 seconds without a
  snapshot, subject to board testing. This message and threshold are proposals
  only; firmware and POST validation were not changed.
- No firmware, ML code, datasets or credentials were changed. No hardware
  flash, commit or push occurred. Backend exposure remains local-development
  only, with no authentication and plain HTTP.

### Phase 7 Milestone 2B: partial backend acknowledgement restriction

- Existing event types are status records, so the acknowledgement endpoint now
  returns 409 for those records and 404 for unknown IDs. Existing stored
  acknowledgement timestamps and all event records remain unchanged.
- Backend tests passed 28/28, with one upstream Starlette deprecation warning.
- The existing native suite passed 221/221. Builds succeeded: rt_spark used
  36,828 B RAM and 33,428 B flash; rt_spark_phase6 used 63,072 B RAM and
  94,892 B flash. These results are for the existing firmware.
- Telemetry storage, firmware transmission, status freshness and alert creation
  are still outstanding. No hardware was flashed; Milestone 2B is not complete.

### Phase 7 Milestone 2B: telemetry implementation (software only)

- Added a bounded telemetry endpoint and additive SQLite table keyed by
  device ID, boot ID and sequence, and freshness from server receive time.
  The legacy event request remains unchanged. Legacy event acknowledgement
  remains unavailable because no validated alert producer exists.
- Added opt-in rt_spark_phase6_telemetry profile: LogTask captures sensor
  snapshots; the existing network task sends them every 30 seconds with
  board RNG boot identity. Sensor and audio tasks do not wait for networking.
  Set a device ID and backend address in the ignored local config.
- Backend tests 33/33 and native tests 222/222 passed. Builds passed: rt_spark
  36,828 B RAM / 33,428 B flash; rt_spark_phase6 63,072 B / 94,892 B;
  rt_spark_phase6_telemetry 64,032 B / 96,664 B. The telemetry network task
  stack uses an additional 1,280 B of the FreeRTOS heap versus Phase 6.
- No board was flashed or tested. Actual stack watermark, heap headroom,
  telemetry correctness, reconnection and persistence require board testing.
  Telemetry HTTP has no authentication or encryption. Milestone 2B is not
  complete until the user reports hardware results.

### Phase 7 Milestone 2B: manual hardware verification (user-reported)

- The user reports live RT-Spark telemetry reached FastAPI and SQLite and
  automatic periodic updates passed. Wi-Fi recovery occurred without resetting
  the board. A board reboot produced a new boot ID while retaining the device
  identity.
- The user reports the fault mask changed from 16 to 0 as the fault cleared,
  and the backend displayed online, stale and offline freshness states.
- Saved telemetry remained available after restarting FastAPI. These results
  are user-reported hardware observations; no raw serial log or API capture
  was included with the report.
- Still unverified: exact sensor values against independent instruments,
  repeated and long-duration reconnect behavior, runtime free-heap and network
  task stack watermark under telemetry, multi-device behavior, authentication
  or encryption, and an alert producer/acknowledgement flow. No real alert
  source is enabled. Android integration has not started.
- Milestone 2B passed for the reported hardware scenarios. The listed
  integration and endurance items remain open. No commit or push.

### Phase 7 Milestone 3: Android dashboard implementation

- Added a Kotlin/Jetpack Compose Android project under `mobile/`. The dashboard
  uses a repository and ViewModel, fetches `/status` and `/events`, polls every
  10 seconds only while visible, and provides manual refresh and editable
  backend host, port and device ID settings. Cry detection is labelled
  unavailable. Cleartext HTTP is enabled only in the debug source set.
- Android unit test passed (1/1); `testDebugUnitTest` and `assembleDebug`
  succeeded. APK: `mobile/app/build/outputs/apk/debug/app-debug.apk`. Android
  Studio/JDK/SDK were present locally; no device was attached and no APK was
  installed. Physical Realme 8i validation is pending.
- App limitations: telemetry history charts and notifications are deferred.
  Current Android tests cover backend freshness label normalization; UI and
  live API behavior on the phone still require device testing. No CNN, firmware
  or backend source was changed for Milestone 3. No commit or push.

### Phase 7 Milestone 3: Realme 8i hardware test (user-reported)

- The user reports the app displayed live readings and correctly showed ONLINE,
  STALE and OFFLINE while connected to the backend. Backend connection errors
  were observed when FastAPI was unavailable.
- Follow-up review found the dashboard could retain the last ONLINE label while
  a connection error was visible. The UI now gives backend reachability
  precedence and labels retained sensor readings `Last known values` until a
  successful request resumes. The Android unit tests passed 3/3 and the debug
  APK rebuilt successfully after this correction.
- The user-reported test covered readings, freshness and connection failure;
  exact sensor calibration, long duration and alert workflow remain unverified.
  No commit or push.
- Follow-up hardware result (user-reported): after FastAPI became reachable
  again, the Realme 8i dashboard recovered its backend communication and
  resumed showing current status/readings. This confirms recovery in the
  reported test session; repeated outage cycles and long-duration behavior
  remain unverified.

### Phase 7 Milestone 4: cry detection integration assessment (planning only)

- The project requirement is local cry classification as part of the intended
  educational product, but the original BCA182 assignment brief/rubric is not
  present in the repository, so exact grading requirements remain unverified.
- Existing host-side choices are the frozen Step 2A project CNN and the
  separate INT8 pretrained YAMNet-derived score tool
  (`ml/pretrained_cry_inference.py`). The latter accepts mono 16 kHz PCM16 WAV,
  computes its fixed 96-frame by 64-band patches, and prints a cry score; it
  does not create validated alerts or integrate with the API. The project CNN
  has a frozen preprocessing/normalization/threshold and tested event logic,
  but only fold-4 development evidence and no independent board-performance
  evidence. No cry alert is enabled.
- Smallest proposed path: use the existing RT-Spark bounded WAV capture over
  UART, feed the saved board-microphone WAV to an existing laptop inference
  tool, and display a score as development-only output. First select one model
  and freeze its model hash, preprocessing, threshold and window/event rule;
  do not combine the two models or tune decisions on the test recordings.
  This gives an end-to-end board-audio-to-inference demonstration without
  adding MCU inference or changing sensor/audio task timing. A later live
  laptop bridge would need its own approved bounded serial transport and
  latency/recovery design.
- No implementation, inference run, model tuning, dataset download, firmware
  change, or cry alert activation was performed for this assessment.

### Phase 7 Milestone 4: bounded development cry inference prototype

- Added the laptop runner `ml.run_board_cry_pipeline` around the existing
  single-recording practice predictor. It accepts the existing exact two-second
  mono 16 kHz PCM16 WAV, verifies the frozen Step 2A artifacts, uses the saved
  normalization and threshold, and applies the existing adjacent-two-of-three
  development confirmation rule. It displays each window score, the maximum
  accepted window score, prediction and model version. It posts metadata and
  the WAV SHA-256 only; PCM/WAV is not uploaded.
- Added `POST /development/cry-results` and
  `GET /development/cry-results/latest?device_id=...` with bounded strict
  validation, idempotent result IDs, additive SQLite storage and retryable
  database failure responses. Existing events and telemetry endpoints are
  unchanged. Android fetches and displays the latest development score,
  prediction, model version and receive time. The UI labels production cry
  alerts `DISABLED`.
- Automated results: backend **44/44 passed**; CNN software suite **86/86
  passed**; Android unit tests **4/4 passed** and `assembleDebug` succeeded.
  A separate end-to-end smoke run generated a synthetic WAV, ran the actual
  frozen CNN, POSTed to a temporary local FastAPI/SQLite instance, then read
  back the saved result. The temporary WAV and database were removed. The
  smoke prediction is not an accuracy result. Backend tests retain one
  upstream Starlette/httpx deprecation warning.
- The initial software verification used synthetic audio only. A subsequent
  user-reported hardware test is recorded below. Model performance on board
  audio remains insufficiently established, so no production alert path is
  enabled. No datasets were downloaded, no model was retrained, no locked
  recordings or fold-5 audio were accessed, and no firmware was flashed. No
  commit or push.

### Phase 7 Milestone 4: manual hardware test (user-reported)

- The RT-Spark captured a validated two-second WAV. The frozen laptop CNN
  processed it and saved a development result to FastAPI; the Realme 8i
  displayed that result.
- The user reports the crying-baby sample was classified `NON_CRY` with score
  **0.057491299**, below the frozen threshold **0.2567673921585083**. This is a
  model miss for that sample, not an accuracy validation. No independent
  accuracy test was performed.
- The telemetry firmware was restored afterward, and the phone dashboard
  returned to ONLINE. Production cry alerts remain disabled.

### Phase 7 Milestone 4: follow-up hardware run (user-reported, 2026-12-23)

- On the first board capture, every window score was below threshold and the
  development result was `NON_CRY`.
- On the retry capture, window 1 scored **0.999996901** and was `CRY`.
  Windows 2 and 3 were `NON_CRY`; because the frozen adjacent-window rule did
  not confirm a cry event, the final development result was `NON_CRY`.
- The development result reached FastAPI and appeared in the Android app.
  Telemetry firmware was restored afterward and the dashboard returned online.
  Production cry alerts remain disabled.
- These observations do not show that cry detection passed and do not
  constitute an independent accuracy test.
