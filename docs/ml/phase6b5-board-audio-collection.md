# Phase 6B.5: Independent board-audio collection protocol

## Purpose and boundaries

Collect a local, locked set of at least 20 unique `cry` and 20 unique
`non_cry` two-second WAV recordings captured acoustically through the RT-Spark
onboard microphone. These are independent evaluation samples for the frozen
Phase 6B.4 evaluator, not training data.

The evaluator has not been run on this set. This guide does not authorize
running it, retraining or tuning the CNN, changing firmware, or accessing
ESC-50 fold 5. No sample is considered independent merely because it was
played again, captured again, renamed, cropped, or re-encoded. Keep audio and
the provenance ledger local under the Git-ignored `data/` directory; never
commit or upload recordings.

## 1. Choose eligible, licensed source recordings

Use one of these source types:

- **Original recordings made for this collection**, with documented rights
  from the recorder and appropriate informed consent from any identifiable
  speaker. Do not record an infant or child without documented parent/guardian
  permission and a clear privacy basis. Use a non-identifying consent
  reference in the local ledger; do not put names or personal details in Git.
- **CC0 or verified public-domain audio.** Keep evidence of the individual
  file's status, not just the host site's general statement.
- **A specific CC BY 4.0 recording** whose license page permits reuse and
  adaptation. Preserve creator, title, source URL, license URL, and an
  indication that it was re-recorded through the board microphone.
- **A specific CC BY-NC recording only for this non-commercial educational
  use**, after checking that the project use remains non-commercial. Retain
  attribution and exclude it from any commercial use. Prefer CC0 or CC BY
  where possible.

[Freesound's license FAQ](https://freesound.org/help/faq/#licenses) describes
its per-recording CC0, CC BY and CC BY-NC choices and attribution duties. Check
the license on each sound's own page: the site warns that uploads are
user-contributed and can be incorrectly licensed. [Creative Commons CC0
1.0](https://creativecommons.org/publicdomain/zero/1.0/) and [CC BY
4.0](https://creativecommons.org/licenses/by/4.0/) are the canonical license
deeds. These links are guidance, not legal advice; a copyright license does
not automatically clear privacy or publicity rights.

Reject sources with no clear reuse permission, platform-only streaming
permissions, unclear ownership, a retired/ambiguous license, or unresolved
privacy/consent issues. Do not use YouTube/TikTok clips, commercial music or
film audio without explicit rights for this use. Do not use any ESC-50 audio
or source recording, regardless of fold. This avoids overlap without opening
or querying fold 5.

## 2. Screen for independence before capture

The frozen CNN was trained using ESC-50 folds 1-3 and validated/selected using
fold 4. The independent set must also be separate from earlier classifier
experiments and any previously used board audio.

For each candidate, record its original source identity before making a board
capture: original asset ID and URL (or a local, non-personal recording ID),
creator/source, source-file SHA-256 when a source file exists, and any source
recording/session identifier. First, exclude all ESC-50-origin audio: the
frozen model used only ESC-50 folds 1-3 for training and fold 4 for
validation/selection, so excluding the dataset avoids direct overlap without
examining its files. Also compare candidate source IDs and hashes against the
inventory of prior classifier/board-audio experiments. If a candidate may be
a mirror/re-host of previously used audio, compare its source ID/hash against
the **existing frozen training and validation membership records only** and
reject a match or uncertain match. Reject any candidate whose origin cannot
be established. Do not run an all-fold dataset audit, load ESC-50 audio, or
inspect fold-5 metadata. If a needed membership record is unavailable, stop
and resolve that record without accessing fold 5.

Use at most one final sample from any underlying source recording. Different
segments, replays, re-recordings, channels, resampling, or filename changes
from one source do not increase the unique count. Favor different original
recordings and creators/sessions rather than collecting many sounds from one
recording source.

## 3. Prepare the capture workspace and acoustic setup

1. Keep original licensed source files, captures, the collection tracker,
   supplementary provenance ledger and manifest under local
   `data/ml/board_eval/` (or keep source files outside the repository). The
   UART receiver initially writes captures to `data/audio/`; accepted WAVs can
   then be copied, unchanged, to `data/ml/board_eval/recordings/`.
2. Before capture, verify that a representative destination is ignored:

   ```powershell
   git check-ignore -v data\ml\board_eval\recordings\cry_001.wav
   ```

   Do not proceed if Git does not report an ignore rule.
3. Keep the tested `rt_spark_audio_wav` firmware and UART framing unchanged.
   The existing opt-in upload command, when separately authorized, is:

   ```powershell
   py -m platformio run -e rt_spark_audio_wav -t upload
   ```

   Close PlatformIO Monitor before opening the serial port. No firmware
   change is needed for this collection protocol.
4. The existing firmware captures the left microphone channel as mono PCM16
   through the ES8388/I2S3 receive path. Play each source from a separate
   computer/phone speaker into the board's onboard electret microphone (M1);
   do not use an electrical line input in place of the microphone. Identify
   the physical microphone location from the board itself; do not infer a
   location or pin from this guide. Keep the board, speaker, orientation,
   measured separation, playback level and room setup consistent and log
   them. Disable notifications and other playback. Use a comfortable level;
   do not expose a child to loud or repeated playback.
5. Prepare one contiguous two-second excerpt from each eligible source, with
   the target sound present and enough surrounding context to label it. Do not
   concatenate sounds, loop a short sound to fill two seconds, denoise,
   normalize, EQ, or otherwise enhance the source. If the source cannot yield
   a clear two-second excerpt, reject it.

## 4. Capture one candidate at a time

Use a unique provisional label such as `cry_001` or `non_cry_001`. From the
repository root in PowerShell, start the existing host receiver:

```powershell
py tools/capture_wav.py --port COM5 --baud 921600 --label cry_001
```

The host prints that it is waiting. Cue the source to the selected section,
start playback, and press the board's PC4 button (RIGHT) during the target
sound. The capture lasts two seconds; accept it only if the resulting WAV
contains the intended sound and its beginning/end are useful for labeling.
A longer source may be cued to a single suitable section; do not loop or
concatenate audio inside the captured window. Use the current virtual COM
port if it is not COM5.

The receiver saves only a complete AS2F stream as a two-second, mono, 16 kHz,
PCM16 WAV (32,000 samples / 64,000 PCM bytes) under `data/audio/`. A timeout,
interruption or malformed stream is rejected and is not a valid sample.
Copy an accepted file without conversion to its stable destination name. Paste
the exact path printed by the receiver when prompted:

```powershell
$capturedWav = Read-Host 'Paste the Saved validated capture path'
Copy-Item -LiteralPath $capturedWav `
  -Destination data\ml\board_eval\recordings\cry_001.wav
```

If another capture from the same source is needed for technical quality,
retain only one final candidate from that source and discard the rest; retries
do not count as additional unique samples.

## 5. Review quality and assign labels without model output

Review each **board-captured WAV**, not only the source played on the speaker.
Use ordinary local playback. Do not view model scores while labeling, and do
not change labels to improve expected metrics.

- `cry`: a clearly audible infant-cry vocalization is present in the
  two-second recording.
- `non_cry`: the recording is clearly audible and contains no infant-cry
  vocalization. Prefer varied, realistic non-cry sounds rather than silence.
- Reject ambiguous cases, speech that masks the target, playback artifacts,
  clipping/distortion, very low level, heavy room noise, wrong duration,
  missed/cut-off target sound, or a corrupted/incomplete file. Do not force a
  label to meet the quota.

Record a quality decision and a short reason in the local provenance ledger.
If two reviewers disagree, reject the item or resolve the label before locking
the set. Count only reviewed, usable files with confirmed labels. Continue
until there are at least 20 unique source recordings in each class; retain any
rejected items outside the manifest and do not count them.

## 6. Prevent duplicates and leakage

Before locking:

- Confirm each sample ID and source recording ID is unique. Check the original
  source URL/asset ID and source-file hash, not just the board WAV filename.
- Compute SHA-256 for every final WAV and compare the results. The evaluator
  also rejects exact duplicate decoded PCM, but it cannot detect every
  near-duplicate, alternate crop, analog re-recording, or shared original
  source.
- Listen for repeated/near-identical audio and compare the provenance ledger.
  If two files derive from the same original recording, keep one at most even
  if their WAV hashes differ.
- Cross-check the candidates against frozen training/validation membership
  and previous classifier/board-audio experiment records as described above.
  Exclude all ESC-50 sources rather than inspecting any held-out fold.
- Do not create extra samples by relabeling, replaying, cropping, resampling,
  remixing, or changing the room/speaker setup for the same source.
- Keep the candidate WAVs and source files local and ignored by Git. Do not
  upload raw audio to cloud tools or commit either source or re-recorded audio.

The evaluator can enforce exact manifest IDs/paths, WAV hashes, format,
duration and duplicate decoded PCM. It cannot verify consent, licensing,
source independence, human labels or near-duplicate provenance; those are
collection responsibilities.

## 7. Record provenance and lock the manifest

Initialize and validate the primary collection tracker with
`.\.venv-cnn\Scripts\python.exe -m ml.board_audio_collection --init` and
`.\.venv-cnn\Scripts\python.exe -m ml.board_audio_collection --validate`.
It has one row for each of
20 cry and 20 non-cry slots and tracks recording ID, relative filename,
original source ID, source URL, creator, license, label, audio-quality status
and uniqueness status. It remains local under the ignored
`data/ml/board_eval/collection_tracker.csv`; see the
[Phase 6B.6 tracker guide](phase6b6-collection-tracker.md) for exact
PowerShell commands and recording steps.

Keep a supplementary local `provenance.csv` alongside the tracker for
additional per-candidate capture/review details, including rejected candidates:

```text
sample_id,label,status,source_type,source_title,creator_or_recorder,source_url_or_local_id,source_asset_id,source_license,license_url,access_date,source_file_sha256,excerpt_start_seconds,recorded_date,playback_device,speaker_setup,room_setup,reviewer_code,quality_reason,consent_reference
```

Use a non-identifying reviewer/consent reference. For self-recorded sources
without a separate source file, state that explicitly and keep any consent
record privately. Preserve attribution details for CC BY/CC BY-NC sources.
Record the capture's SHA-256 after copying it to its final path:

```powershell
Get-FileHash data\ml\board_eval\recordings\cry_001.wav -Algorithm SHA256
```

Create `data/ml/board_eval/locked_manifest.json` only after all quality,
label, license, uniqueness and leakage reviews pass. The evaluator requires
this exact structure and at least 20 entries for each label:

```json
{
  "version": 1,
  "locked": true,
  "samples": [
    {
      "id": "cry_001",
      "label": "cry",
      "file": "recordings/cry_001.wav",
      "sha256": "<64-character SHA-256 of the complete WAV file>"
    },
    {
      "id": "non_cry_001",
      "label": "non_cry",
      "file": "recordings/non_cry_001.wav",
      "sha256": "<64-character SHA-256 of the complete WAV file>"
    }
  ]
}
```

This is an illustrative excerpt, not a sufficient 20+20 manifest. Include
every accepted sample; use unique IDs, the exact labels `cry` / `non_cry`,
manifest-relative paths, and hashes of the final unchanged WAV files. Keep
provenance fields in the separate ledger: the evaluator does not interpret
them.

After review, freeze the WAVs, ledger and manifest; set the manifest read-only
as a convenience and record its SHA-256 in the private collection notes:

```powershell
attrib +R data\ml\board_eval\locked_manifest.json
Get-FileHash data\ml\board_eval\locked_manifest.json -Algorithm SHA256
```

Read-only status is not a security boundary. Any change to a WAV, label,
sample list or manifest creates a new set: repeat the reviews, update hashes
and record a new manifest hash. The evaluator refuses to overwrite an existing
report. Running it is a separate, later authorized task; it is not part of
collection or locking.

## Completion checklist

- [ ] At least 20 reviewed, unique `cry` source recordings and 20 reviewed,
      unique `non_cry` source recordings.
- [ ] Every retained two-second board WAV is mono 16 kHz PCM16 and was
      transferred as a complete UART capture.
- [ ] Source rights, attribution, consent/privacy basis, source IDs and
      capture setup are documented locally.
- [ ] No candidate overlaps frozen training/validation, previous experiments,
      prior board audio, another source in this collection, or ESC-50.
- [ ] Labels were assigned from board-captured audio before seeing model
      output; unclear or poor-quality items were rejected.
- [ ] All WAV and manifest hashes were recorded; manifest says
      `"version": 1` and `"locked": true`.
- [ ] Audio and provenance remain local and Git-ignored; fold 5 remains sealed.
