# Phase 6B.6: listen and review imported source labels

Run from the repository root in PowerShell after the two source metadata CSVs
and prepared WAVs are in `data\ml\board_eval\`:

```powershell
.\.venv-cnn\Scripts\python.exe -m ml.review_audio_sources --reviewer "Your Name"
```

To replay only the currently rejected cry candidates:

```powershell
.\.venv-cnn\Scripts\python.exe -m ml.review_audio_sources `
  --label cry --rejected-only --reviewer "Your Name"
```

The command checks the current manifest with the batch collector, verifies each
prepared WAV's recorded SHA-256, and runs the existing local readiness/overlap
checks. It uses a temporary report file, so it does not replace the saved
readiness report. The checks cover manifest duplicate IDs/audio, tracker source
IDs, known local practice and board WAVs, and ESC-50 source markers. The tool
does not read ESC-50 fold files and does not establish independence from every
external training set.

For each source whose label review is still pending, the tool displays its
recording ID, current label, original source ID, source details, creator /
attribution, license statement, source URL, previous review note, review states,
license consistency result, and known local overlap findings. Playback uses a
temporary 48 kHz PCM16 copy with a -9 dBFS peak ceiling and at most 12 dB of
gain for quiet clips. It reports source peak/RMS and near-clipped sample count.
The conversion and gain affect only the temporary playback copy; the prepared
WAV is hash-checked and left unchanged. After listening, choose:

- `a` - approve the displayed label;
- `r` - reject the displayed label, with an optional reason;
- `u` - reject and mark the audio unusable; enter a required reason;
- `p` - replay the same clip before deciding;
- `s` - leave the label review pending and continue;
- `q` - stop the session.

The documented-license check is an offline consistency check: it compares the
manifest against the matching local metadata CSV and expected statements for
the Donate-a-Cry ODbL 1.0 / DbCL 1.0 pair or Speech Commands CC BY 4.0. A match
is not a rights decision. The command never approves or rejects the license or
independence review fields. Those require a separate human review when the
available evidence does not settle the question.

Each explicit label decision is written atomically to the existing source
manifest, with reviewer, date and a label-only note. The tool checks for
concurrent manifest edits and source-file changes before saving; if either is
detected, it stops without overwriting the changed file. It does not write to
the collection tracker, source WAVs, or board recordings. Already reviewed
labels are skipped by default. Add `--include-reviewed` to listen to and decide
them again. Previous notes are appended to, so reassessment history remains in
the manifest. A `u` decision records the human's unusable finding; it does not
replace a source automatically.

Afterward, inspect remaining readiness with the existing command:

```powershell
.\.venv-cnn\Scripts\python.exe -m ml.batch_audio_collection --validate-readiness
```

Readiness remains blocked while license or independence reviews are pending,
and until eligible board recordings have been captured and reviewed.

## Phase 6B.6: license and source-independence review

Run the grouped provenance review from repository-root PowerShell:

```powershell
.\.venv-cnn\Scripts\python.exe -m ml.review_source_provenance --reviewer "Your Name"
```

It shows the source IDs, attribution, license statement, metadata consistency,
local overlap results and the evidence limitations, then asks separately for a
license and an independence decision for each dataset group. A group decision
is applied only to that dataset's displayed rows. Use `--dataset donateacry` or
`--dataset mini_speech_commands` and `--kind license` or `--kind independence`
to review one group/decision at a time. Add `--audit-only` to display the
automated checks without prompting or writing. Pending rows are selected by
default; `--include-reviewed` permits an explicit reassessment of earlier
approved or rejected provenance decisions.

Approvals and rejections require a rationale and exact typed confirmation.
License approval is unavailable if metadata does not match the documented
dataset statement. Independence approval is unavailable when a known exact
overlap, validation-ID overlap, or duplicate source ID is found. With no raw
ESC-50 root available or with local WAV references that cannot be compared,
approving independence also requires typing `ACCEPT LIMITED INDEPENDENCE
EVIDENCE`; this records the scan limitation. The local scan includes exact
one-second windows for short references. If `ESC50_ROOT` is configured or
`--esc50-root` is supplied, the command compares only files matching ESC-50
folds 1-4. It never lists or opens fold 5. Neither this command nor the
readiness scanner can establish that no transformed or cropped overlap exists
in every external dataset.

The Donate-a-Cry check matches both the original and replacement metadata CSVs.
The corpus README's ODbL 1.0 database / DbCL 1.0 contents statement is shown
with the fact that uploaders are not individually identified or verified. The
Mini Speech Commands check shows the documented CC BY 4.0 statement and the
required attribution. These are evidence for your decision, not automatic
rights approvals.

Each confirmed decision updates only the selected license or independence
field, appends a per-source event to `provenance_review_history`, and appends a
note to `review_note`. Label decisions/history, WAV files and the capture
tracker are preserved. Writes use a manifest hash check and atomic replacement;
the tracker hash is checked before and after the write. Run readiness afterward:

```powershell
.\.venv-cnn\Scripts\python.exe -m ml.batch_audio_collection --validate-readiness
```
