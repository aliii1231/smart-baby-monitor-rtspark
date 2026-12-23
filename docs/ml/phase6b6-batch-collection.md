# Phase 6B.6: optional batch board-audio collection

This Windows-only PC workflow plays manually approved local source excerpts
through the computer's default speaker and saves **only** the RT-Spark
microphone's validated AS2F stream. It does not download sources, trigger the
board automatically, infer labels, or run the CNN evaluator. The operator
still presses the existing PC4 button once for every attempt.

The manifest, source assets, tracker, report and captured WAVs are under
`data\ml\board_eval\`, which is Git-ignored. Keep them local. ESC-50, practice
recordings and sources used in training or validation are not eligible.

## Combined Phase 6 WAV diagnostic firmware

The separate `rt_spark_phase6_wav_diag` PlatformIO environment retains the
Phase 6 application and enables its existing AS2F two-second microphone
stream. It uses the same microphone DMA, sample rate, and preprocessing path;
it does not enable cry inference. PC4 is owned by the Phase 6 controls task:
a short press and release runs the normal self-test, while a stable
one-second hold requests WAV capture. Once the long-hold action fires, release
does not also run the short-press self-test.

The capture begins after the one-second hold threshold (about 1.03 seconds
after the physical press including the 30 ms debounce), then records the next
two seconds. Start the permitted source playback and hold PC4 at its start;
release after the capture request has fired. Choose a continuous source at
least 3.1 seconds long, with the sound of interest audible during roughly
seconds 1.03 through 3.03. Do not loop or pad a two-second excerpt to fill the
window. The existing batch collector plays only a two-second excerpt, so its
`--run` playback procedure is not aligned for this long-hold firmware; use the
manual receiver below for this diagnostic image. The standalone
`rt_spark_audio_wav` image remains the short-press option for that batch
collector, but it replaces the Phase 6 application while loaded.

Build or upload the diagnostic image only when explicitly intended:

```powershell
py -m platformio run -e rt_spark_phase6_wav_diag
py -m platformio run -e rt_spark_phase6_wav_diag -t upload
```

The upload command is documented for a later manual operation; software
validation does not upload or verify hardware. Before capture, close PlatformIO
Monitor and start the PC receiver:

```powershell
.\.venv-cnn\Scripts\python.exe tools\capture_wav.py `
  --port COM5 --baud 921600 --label phase7a1_diag
```

When the receiver says it is waiting, play the source through the PC speaker
toward the onboard microphone and press-and-hold RIGHT (PC4) at playback
start. Keep holding for at least 1.1 seconds, then release; this covers the
30 ms debounce plus the one-second stable-hold threshold. The receiver saves
the validated two-second capture under `data\audio\`. Text diagnostics are
suppressed on USART1 only while AS2F streaming is active, preventing other
Phase 6 tasks from inserting text between binary frames; networking and other
application work continue. The UART is configured for 921600 baud in this
image. Close the receiver before opening PlatformIO Monitor.

To restore the standard Phase 6 firmware image, build and upload its separate
environment and use its normal 115200-baud monitor setting:

```powershell
py -m platformio run -e rt_spark_phase6 -t upload
```

## Import a local licensed dataset

The PC-side importer accepts a local audio directory and a metadata CSV. It
does not download sources, verify a license automatically, or approve
independence. Obtain rights and provenance evidence first; the license,
independence and label review fields remain `pending` after import.

The CSV must be inside the dataset directory and contain these headers:

```text
filename,original_source_id,label,creator,source_url,license
```

`filename` is a relative path inside the dataset directory; labels must be
`cry` or `non_cry`. `source_title` is optional. Do not invent missing IDs,
creator names, source URLs or license terms. Keep a distinct original source ID
for every recording. The importer rejects duplicate IDs, unreadable/unsupported
audio, exact duplicate audio, sources matching known local practice/board
recordings, tracker source-ID reuse, and ESC-50 references. It does not open
ESC-50 audio or fold metadata. Any remaining source-independence question is
for human review.

Import locally available files with one command:

```powershell
$datasetRoot = Read-Host 'Path to licensed dataset root'
.\.venv-cnn\Scripts\python.exe -m ml.batch_audio_collection `
  --import-dataset $datasetRoot `
  --metadata (Join-Path $datasetRoot 'metadata.csv')
```

Supported decoded source audio is converted to mono, 16 kHz PCM16 WAV under
`data\ml\board_eval\sources\imported\`. Original dataset files are unchanged.
These converted files are playback sources, **not** RT-Spark recordings; the
tracker is not updated during import. Existing manifest rows and output files
are never overwritten. Only available blank slots are filled, up to 20 per
label. Converted source rows retain pending license, source-independence and
label reviews. The ignored `dataset_import_report.json` reports available,
accepted and rejected files, missing provenance, possible overlaps, source
audio checks, and remaining source slots/board recordings.

Check the manifest and collection readiness with one command:

```powershell
.\.venv-cnn\Scripts\python.exe -m ml.batch_audio_collection `
  --validate-readiness
```

The readiness report is written to
`data\ml\board_eval\dataset_readiness_report.json`. A nonzero exit status is
expected until all 40 source files (20 per label) are present, provenance and
human reviews are complete, and all checks pass. Inspect every reported
overlap and source file; a clean technical report is not evidence that a
license or independent origin is valid. `--validate-readiness` does not play
audio, open UART, run CNN inference, or access ESC-50 fold 5.

The existing capture collector remains responsible for playing the selected
two-second excerpts and validating the returned board microphone stream.
AS2F framing/CRC, completeness, board-WAV dimensions, signal level,
near-clipping and duplicate captured PCM are checked during capture; source
conversion does not substitute for those checks. Follow the remaining
calibration and PC4 capture steps below only after the manifest is human
reviewed.

## Prerequisites

1. Use the existing opt-in `rt_spark_audio_wav` firmware, already loaded on
   the board. This workflow does not modify or flash firmware. If that image
   is not loaded, stop and request separate upload authorization.
2. Expose the board microphone and PC4 button. Connect a physical speaker to
   the computer and close PlatformIO Monitor before opening the serial port.
3. Use the CNN virtual environment. The serial dependency is included in
   `ml\requirements-cnn.txt`; if setting up that environment, run:

   ```powershell
   .\.venv-cnn\Scripts\python.exe -m pip install -r ml\requirements-cnn.txt
   ```

## Prepare the 40-source manifest

Initialize once; this command refuses to overwrite an existing manifest:

```powershell
.\.venv-cnn\Scripts\python.exe -m ml.batch_audio_collection --init-manifest
```

The JSON contains exactly 40 rows, 20 `cry` and 20 `non_cry`, with IDs that
must match existing tracker slots and the corresponding class label. The
template starts with `cry_001` through `cry_020` and `non_cry_001` through
`non_cry_020`. For each row, obtain one licensed source and independently
verify its provenance, license, uniqueness from training/validation/practice,
and label. The program does not invent or approve any metadata and does not
download files.

Do not reuse a populated tracker slot for a different source. If a candidate
already occupies a slot but its uniqueness is unresolved, preserve it and
append a new blank tracker row with the next sequential ID (for example
`cry_021`). For the existing `cry_001` candidate, open the ignored tracker:

```powershell
notepad data\ml\board_eval\collection_tracker.csv
```

Append the blank row `cry_021,,,,,,cry,pending,pending`. In the batch manifest,
change the first cry row's `recording_id` from `cry_001` to `cry_021` and set
its `source_file` to `sources/cry_021.wav`. The batch validator checks that
all manifest IDs exist in the tracker, and a preflight refuses source/slot
conflicts before any playback.

Place the unmodified source WAV files in
`data\ml\board_eval\sources\`. Example for a manually obtained cry source:

```powershell
New-Item -ItemType Directory -Force data\ml\board_eval\sources | Out-Null
$sourceWav = Read-Host 'Path to approved source WAV'
Copy-Item -LiteralPath $sourceWav `
  -Destination data\ml\board_eval\sources\cry_021.wav
Get-FileHash -LiteralPath data\ml\board_eval\sources\cry_021.wav -Algorithm SHA256
```

In `data\ml\board_eval\batch_sources.json`, fill that slot's `source_file`
(`sources/cry_021.wav`), `source_sha256` (the hash just printed),
`original_source_id`, `source_url`, `creator`, `license`, and
`excerpt_start_frame`. The source must be uncompressed PCM16 mono or stereo,
8–96 kHz, and contain the selected two-second excerpt. `source_title` is
optional. The start position is in source frames; use `0` to select the
beginning. Keep the source ID stable and distinct for all 40 rows. When using
the importer above, the converted local file is already mono PCM16 at 16 kHz;
the original input remains untouched.

Set `license_review_status`, `independence_review_status`, and
`label_review_status` to `approved` only after a human has checked each item.
Enter `reviewed_by`, `reviewed_on` (`YYYY-MM-DD`), and a useful `review_note`.
Do not treat the tool's technical checks as evidence of a license or
independence. Do not start a batch until all 40 entries and local files pass:

```powershell
.\.venv-cnn\Scripts\python.exe -m ml.batch_audio_collection --dry-run
```

The dry run prints validation errors, approvals, pending source reviews,
rejected sources and remaining recordings. It does not play audio or open the
UART port.

## Calibrate the speaker path

Once one source row is complete and human-approved, test only its playback:

```powershell
.\.venv-cnn\Scripts\python.exe -m ml.batch_audio_collection `
  --calibrate cry_021
```

This can be done while other manifest slots are still blank. It plays one
two-second excerpt through the Windows default audio device and asks whether
the intended speaker was audible. It makes no recording and is not a board
audio-quality test. Repeat with `non_cry_001` if the speaker setup changes.

## Run or resume collection

Check the COM port in Device Manager, then confirm the speaker, exposed mic,
comfortable playback level and reachable PC4 button:

```powershell
.\.venv-cnn\Scripts\python.exe -m ml.batch_audio_collection `
  --run --port COM5 --baud 921600 --max-attempts 3
```

For each pending slot:

1. Press Enter when prompted. The tool opens the UART and starts playback.
2. After playback has started and before it ends, press PC4 exactly once.
   Do not press after playback finishes. Capture is sent by the existing
   firmware as AS2F records; the receiver validates sequence, CRC, exact
   sample count and COMPLETE before returning PCM.
3. The WAV is made from those board-returned PCM bytes—not from the source
   WAV—and saved without overwriting an existing file.
4. The tool retries capture/quality failures at most three times. Press PC4
   for each attempt. `P` pauses between recordings; `Q` stops the batch.
   Ctrl+C during an active capture stops playback and saves a paused report.

To continue a paused or interrupted batch, keep the same manifest, report and
tracker, reconnect the same board, then run:

```powershell
.\.venv-cnn\Scripts\python.exe -m ml.batch_audio_collection `
  --run --resume --port COM5 --baud 921600 --max-attempts 3
```

The report is `data\ml\board_eval\batch_report.json`. A matching WAV/checkpoint
left by interruption is reconciled into the tracker. If a destination exists
without a matching checkpoint or tracker entry, the workflow pauses and
refuses to overwrite it; inspect it manually rather than deleting it. Existing
recordings are reported separately from new technical capture passes.

## Review and validate captured files

The tracker is populated from the preapproved manifest, but every new capture
starts with `audio_quality_status=pending`. Automatic checks report the AS2F
completion, sample dimensions, silence floor, decoded-PCM duplicates and
near-clipping. Near-clipped samples are flagged for human review, not
automatically approved. Listen to every board WAV and verify the source label,
audibility, distortion, noise and clipping. Compare provenance and duplicate
sources manually; the program cannot prove independent origin.

Only after manual review should the tracker row be changed to
`audio_quality_status=approved` and `uniqueness_status=unique`. Mark failures
rejected or duplicates accurately. Then check the local files remain ignored:

```powershell
git check-ignore -v data\ml\board_eval\collection_tracker.csv
git check-ignore -v data\ml\board_eval\recordings\cry_001.wav
git check-ignore -v data\ml\board_eval\sources\cry_021.wav
```

### Interactive board-capture quality review

The batch report has 40 technical captures, but those captures still need a
person to listen to them. Start the Windows reviewer from repository-root
PowerShell:

```powershell
.\.venv-cnn\Scripts\python.exe -m ml.review_board_captures --reviewer "Your Name"
```

It processes only the capture IDs in the completed batch report whose tracker
quality status is pending; `cry_001` and other non-batch tracker rows are left
alone. For each WAV it displays the expected label, source ID and provenance,
technical capture metrics, then plays a temporary 48 kHz, level-limited copy.
The captured WAV itself is hash-checked and never changed.

After listening, answer whether the audible content matches the expected label,
whether the expected sound is clear, whether severe distortion/crackling/clipping
is present, and whether unintended playback/room sound dominates. Approval is
available only when the first two answers are yes and the last two are no. You
can replay, skip and leave a row pending, or stop the session. A rejection needs
a reason. No audio-quality status is set automatically.

Confirmed decisions update only `audio_quality_status` in the tracker;
provenance, labels, uniqueness status, batch report and recordings are
preserved. Decisions append to
`data\ml\board_eval\capture_quality_review_history.json`. The reviewer checks
the source manifest, batch report, tracker and WAV hashes before writing and
uses atomic tracker/history updates. Add `--include-reviewed` only to replay and
reassess earlier decisions. Use `--audit-only` to check the report, tracker and
WAVs without playback or writes.

At the end it reports accepted captured recordings by class, tracker
validation, and whether a valid locked manifest exists. It does not create or
lock that manifest and does not run the CNN evaluator; those remain separate
steps.

The batch report is not the locked evaluation manifest. Do not lock a manifest,
run `evaluate_board_cnn.py`, retrain, tune the threshold, or use ESC-50 fold 5
as part of this collection workflow.

## First manual collection step

Screen one licensed cry source against the training, validation and practice
source records. Use the first unused blank cry slot. If `cry_001` is already
occupied by the existing candidate, preserve it and append/use `cry_021`.
Copy the unmodified source WAV to
`data\ml\board_eval\sources\cry_021.wav`, calculate SHA-256, then fill and
human-review the `cry_021` manifest row. Run the calibration command above
before starting the first PC4-triggered capture.
