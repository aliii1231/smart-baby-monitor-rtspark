# Project Progress

## Current phase
1 Bring-up

## Status table
| Item | Status (not started / in progress / works on board / blocked) | Evidence |
|---|---|---|
| Firmware/build setup | not started | No `platformio.ini` or firmware sources; Phase 1 remains plan-only pending approval. |
| Hardware pin verification | in progress | User confirmed HW V1.1 and component presence; schematic mappings are documented, but peripheral operation remains untested. |
| Hardware documentation | in progress | `docs/hardware-facts.md` distinguishes user-confirmed physical facts from schematic assumptions and untested behavior. |

## Last session summary
- What changed (files added/modified): Updated `docs/hardware-facts.md` and `docs/PROGRESS.md` with the user's physical-board confirmations. Phase 1 implementation remains plan-only.
- Commands I ran or you asked me to run: Checked PlatformIO Core/boards and local package metadata with `C:\Users\Lenovo\.platformio\penv\Scripts\pio.exe`; inspected the cached framework and FreeRTOS sources.
- Actual results (paste real build/flash/serial output, do not summarize or invent): PlatformIO Core 6.2.0 lists STM32F407ZGT6 board profiles; cached STM32CubeF4 is 1.28.3 and includes FreeRTOS V10.3.1. No build, flash, or serial test was run.

## Verified vs unverified
- VERIFIED on hardware by user: Board silkscreen HW V1.1; onboard microphone, LED matrix, LCD, and Wi-Fi module are physically present.
- WRITTEN but NOT yet tested on hardware: Schematic pin mappings and board bring-up plan; codec initialization, I2S3ext capture, LED operation, Wi-Fi identity, clock, UART, and RTOS have not been tested.
- Assumptions you made: Wi-Fi module is assumed RW007 per schematic; its model/transport is unconfirmed. Current cached PlatformIO package versions are not yet a project-resolved dependency set.

## Open questions / blockers
- PlatformIO Core is not on PATH, but its local executable is available; use the full path or add it to PATH.
- No RT-Spark board definition exists. `black_f407zg` matches the MCU and flash but is a different board profile; a Spark-1-specific board JSON is preferred.
- The cached STM32CubeF4 builder does not auto-build FreeRTOS; the kernel source is present but needs explicit build integration.
- Wi-Fi module identity, ST-Link/USART1 enumeration and serial COM port, and visible status-LED behavior need confirmation.
- No PlatformIO project has been set up.

## VERIFY pins still unconfirmed
- Phase 1 pins are specified by `docs/hardware-facts.md`; actual LED and USART1 operation remain untested.
- LCD data address `0x68040000` is computed and must be verified with a display test.
- Wi-Fi module is physically present but only assumed RW007 until the proof of concept.

## Decisions made (and why)
- Enter Phase 1 planning with no firmware changes until the plan is approved.
- Use a Spark-1-specific PlatformIO board definition rather than a different vendor board profile.
- Distinguish user-confirmed physical presence from untested peripheral operation and schematic-only assumptions.
- Update this progress log at the end of each task, as requested.

## Next recommended step
Review and approve the Phase 1 plan; then implement and build the minimal clock, USART1, LED, and two-task FreeRTOS bring-up.
