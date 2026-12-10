# Phase 6B.6: independent board-audio collection tracker

## Scope

This prepares the local tracker for the Phase 6B.4 evaluator. It does not
collect or copy audio automatically, lock a manifest, or run the CNN evaluator.
Keep the frozen three-window baseline unchanged; the five-window practice
experiment is separate and is not part of this collection protocol. Never use
practice recordings or any ESC-50 source as an independent sample.

An optional PC-side playback/capture workflow is documented in the
[Phase 6B.6 batch collection guide](phase6b6-batch-collection.md). It uses a
separate source manifest and still requires the operator to press PC4 for each
attempt; this manual tracker procedure remains available as an alternative.

The tracker and recordings belong under `data/ml/board_eval/`, which is
Git-ignored. Do not copy them outside the local machine or commit them.

## 1. Initialize and verify local storage

From the repository root in PowerShell:

```powershell
.\.venv-cnn\Scripts\python.exe -m ml.board_audio_collection --init
git check-ignore -v data\ml\board_eval\collection_tracker.csv
git check-ignore -v data\ml\board_eval\recordings\cry_001.wav
```

Initialization creates 20 `cry` and 20 `non_cry` slots and refuses to overwrite
an existing tracker. The CSV columns are:

```text
recording_id,filename,original_source_id,source_url,creator,license,label,audio_quality_status,uniqueness_status
```

Create the recording directory and open the tracker for manual editing:

```powershell
New-Item -ItemType Directory -Force data\ml\board_eval\recordings | Out-Null
notepad data\ml\board_eval\collection_tracker.csv
```

Before recording a candidate, fill its `original_source_id`, `source_url`,
`creator`, `license`, and `label`. Use stable IDs such as `cry_001`, exact
labels `cry` or `non_cry`, and a unique source ID for every original recording.
For consented locally recorded material, `source_url` may be a non-identifying
`local-consent:<reference>`. Start both status fields as `pending`.
If a candidate is rejected, retain its local provenance details and append a
new sequential ID row when more than 20 candidates are needed for that class;
do not overwrite an already approved row.

## 2. Select and screen one source

Follow the [Phase 6B.5 source and licensing protocol](phase6b5-board-audio-collection.md).
Use only a clearly licensed, independently sourced recording or a consented
local recording. Exclude all ESC-50 sources and anything used in training,
validation, earlier classifier experiments, or practice. Compare original
source IDs and provenance before capture; repeated playback, alternate crops,
re-encodes and multiple takes from one source do not create unique samples.

Keep the source asset ID, URL, creator and license evidence in local provenance
records. The tracker checks that the required fields are present and that
source IDs are not duplicated; it cannot establish rights, consent, true
source independence, or the correctness of a human label.

## 3. Capture through the board microphone

Use the already verified `rt_spark_audio_wav` capture firmware. If that image
is not already loaded, stop and obtain separate authorization before flashing;
this milestone does not flash firmware. Close PlatformIO Monitor before opening
the serial port. Adjust `COM5` only if Windows assigned a different port.

For the first cry recording, with a licensed source already screened and its
provenance entered in the `cry_001` tracker row:

```powershell
py tools/capture_wav.py --port COM5 --baud 921600 --label cry_001
```

Wait until the receiver says it is waiting, play one suitable contiguous
two-second section through an external speaker toward the board's onboard
microphone, then press PC4 once during the target sound. The receiver accepts
only complete AS2F framing and saves the WAV under `data/audio/`. Use the
receiver's printed saved path to copy the validated capture without conversion:

```powershell
$capturedWav = Read-Host 'Paste the Saved validated capture path'
Copy-Item -LiteralPath $capturedWav `
  -Destination data\ml\board_eval\recordings\cry_001.wav
```

Repeat with the next unused tracker ID, for example:

```powershell
py tools/capture_wav.py --port COM5 --baud 921600 --label cry_002
```

Use `non_cry_001`, `non_cry_002`, etc. for negative samples. Do not loop or
concatenate audio to fill the window. A timeout, interruption or invalid UART
stream is not a sample. Review every board-captured WAV locally; reject unclear,
clipped, distorted, very quiet, noisy, incomplete or incorrectly labeled
recordings. Only after listening and provenance/duplicate review, set
`audio_quality_status=approved` and `uniqueness_status=unique`. Mark rejected
or duplicate candidates accordingly and do not count them toward 20 per class.

## 4. Validate collection progress

After updating the tracker, run:

```powershell
.\.venv-cnn\Scripts\python.exe -m ml.board_audio_collection --validate
```

The validator checks required columns, at least 20 eligible rows per class,
unique recording IDs, unique original source IDs and filenames, required
provenance, local recording paths, missing files, duplicate decoded PCM,
practice-file exclusion, and WAV format (mono 16 kHz PCM16, exactly 32,000
samples). An incomplete tracker is expected to fail with actionable row
errors. The validator does not download sources, record audio, infer labels,
or create the locked evaluator manifest.

Keep additional collection/setup details in the local provenance ledger
described in the Phase 6B.5 guide. Once at least 20 reviewed unique recordings
per class are present, stop before evaluation: a separate authorization is
required to lock the manifest and run the final evaluator.

## First collection step

Screen one eligible cry source against prior source IDs and experiment records,
then fill the `cry_001` row's source ID, source URL (or local consent
reference), creator, license and `cry` label **before** starting playback.
Only then run the first capture command above.
