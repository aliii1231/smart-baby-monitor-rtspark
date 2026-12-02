# Project Progress

## Current phase
0 Setup

## Status table
| Item | Status (not started / in progress / works on board / blocked) | Evidence |
|---|---|---|
| Firmware/build setup | not started | Tracked files contain no `platformio.ini`, `src/`, or firmware/test files. |
| Hardware pin verification | blocked | The hardware facts document has multiple pins and LCD details marked VERIFY; no physical-board confirmation has been provided. |
| Hardware documentation | in progress | Root-level `# RT-Spark (Spark-1) Hardware Facts.md` documents the target board and pin map, with unresolved VERIFY items. |

## Last session summary
- What changed (files added/modified): Added `docs/PROGRESS.md`.
- Commands I ran or you asked me to run: `git status --short; Get-ChildItem -Force; Get-ChildItem -Force .github -ErrorAction SilentlyContinue`; `git ls-files; git status --short --branch; git log -1 --oneline`; `git diff --check; git status --short; git diff -- docs/PROGRESS.md`.
- Actual results (paste real build/flash/serial output, do not summarize or invent): No build, flash, or serial command was run; output is unknown.

## Verified vs unverified
- VERIFIED on hardware by user: unknown; no hardware test confirmation was provided.
- WRITTEN but NOT yet tested on hardware: Board target, interfaces, and pin assignments are documented in the root-level `# RT-Spark (Spark-1) Hardware Facts.md`; this is documentation evidence only.
- Assumptions you made: Phase `0 Setup` is inferred from the initial repository contents and absence of firmware/build files. No documented hardware fact is treated as physically verified.

## Open questions / blockers
- The requested `.github/copilot-instructions.md` and `docs/hardware-facts.md` paths are absent; corresponding files are currently named `Copilot -instructions.md` and `# RT-Spark (Spark-1) Hardware Facts.md` at the repository root.
- The physical board revision and all hardware facts marked VERIFY need confirmation before using those pins/details in drivers.
- The PlatformIO firmware project has not yet been set up.

## VERIFY pins still unconfirmed
- Software I2C: which of PE0 and PE1 is SCL versus SDA.
- AP3216C interrupt: PG13; ICM-20608 interrupt: PG12.
- RW007: CS PF10, WIFI_INT PG11, WIFI_RST PG15.
- W25Q128 flash CS: PB12; microSD card-detect: PF3.
- LCD data address `0x68040000`, LCD_RST and LCD_TE pins.
- Status LED pins.

## Decisions made (and why)
- Use `0 Setup` as the current phase because no firmware/build setup is present in the tracked repository.
- Treat the hardware-facts file as documentation, not proof of board behavior; unresolved VERIFY items remain unconfirmed.
- Update this progress log at the end of each task, as requested.

## Next recommended step
Confirm the physical board revision and resolve the listed VERIFY items against the schematic before starting hardware drivers; then set up the PlatformIO firmware project.
