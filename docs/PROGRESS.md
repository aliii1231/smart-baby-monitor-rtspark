# Project Progress

## Current phase
0 Setup

## Status table
| Item | Status (not started / in progress / works on board / blocked) | Evidence |
|---|---|---|
| Firmware/build setup | not started | Tracked files contain no `platformio.ini`, `src/`, or firmware/test files. |
| Hardware pin verification | in progress | Requested MCU pin-net mappings are marked OK (schematic) in `docs/hardware-facts.md`; physical-board revision and operation remain unverified. |
| Hardware documentation | in progress | `docs/hardware-facts.md` records the target board and pin map, distinguishing schematic evidence from physical-board verification. |

## Last session summary
- What changed (files added/modified): Updated `docs/hardware-facts.md` with schematic-confirmed pin mappings and `docs/PROGRESS.md` with the corrected repository paths and current status.
- Commands I ran or you asked me to run: No build, flash, or serial commands were run.
- Actual results (paste real build/flash/serial output, do not summarize or invent): `pio run`, flashing, and serial testing were not run; no build/flash/serial output is available.

## Verified vs unverified
- VERIFIED on hardware by user: unknown; no hardware test confirmation was provided.
- WRITTEN but NOT yet tested on hardware: The schematic page 3/sheet 5 pin mappings in `docs/hardware-facts.md`; physical-board revision and operation are unverified.
- Assumptions you made: Phase `0 Setup` is inferred from the initial repository contents and absence of firmware/build files. Schematic pin labels are treated as design evidence only, not hardware test results.

## Open questions / blockers
- `.github/copilot-instructions.md` and `docs/hardware-facts.md` are now present at their documented paths.
- Physical board revision, microphone presence, and Wi-Fi module marking still need user confirmation.
- The PlatformIO firmware project has not yet been set up.

## VERIFY pins still unconfirmed
- Listed signal mappings are marked `OK (schematic)`; the physical board still needs confirmation.
- LCD data address `0x68040000` is computed and must be verified with a display test.
- Schematic shows only red and blue LED signals; no green LED signal is shown.

## Decisions made (and why)
- Use `0 Setup` as the current phase because no firmware/build setup is present in the tracked repository.
- Distinguish schematic-confirmed mappings from physical-board confirmation; the LCD data address remains subject to a display test.
- Update this progress log at the end of each task, as requested.

## Next recommended step
Confirm the physical board revision, microphone presence, and Wi-Fi module marking; verify the computed LCD data address with a display test.
