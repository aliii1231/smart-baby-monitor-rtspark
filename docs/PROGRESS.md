# Project Progress

## Current phase
Stage 2 (FreeRTOS)

## Status table
| Item | Status (not started / in progress / works on board / blocked) | Evidence |
|---|---|---|
| Firmware/build setup | works on board (user-verified) | Stage 1 flashed and verified by the user; SYSCLK, USART1 logging, TIM6 uptime, and PF12 red LED behavior confirmed. |
| Hardware pin verification | in progress | User-confirmed HW V1.1 and Stage 1 PA9/PA10 USART1 and PF12 red LED behavior; remaining pin mappings are schematic-confirmed, not physically exercised. |
| Hardware documentation | in progress | `docs/hardware-facts.md` records schematic mappings separately from user-confirmed physical facts. |

## Last session summary
- What changed (files added/modified): Added `platformio.ini`, `board/rt_spark_f407zg.json`, `include/stm32f4xx_hal_conf.h`, `include/clock_config.h`, `include/usart1_log.h`, `src/clock_config.c`, `src/stm32f4xx_it.c`, `src/usart1_log.c`, and `src/main.c`; updated `README.md` and this file.
- Commands I ran or you asked me to run: `C:\Users\Lenovo\.platformio\penv\Scripts\pio.exe run -e rt_spark` (twice; the first attempt reported missing `url` and `vendor` in the custom board JSON, which were added before the successful build).
- Actual results (paste real build/flash/serial output, do not summarize or invent):
  First build attempt:
  ```text
  UserSideException: Please specify name, url and vendor fields for
  C:\dev\smart-baby-monitor-rtspark-1\board\rt_spark_f407zg.json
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
- Open bug: RCC_CSR reset flags are printed without being cleared, so `0x1E000000` (several flags set at once) does not show the true reset cause. Clear the flags after capturing them in a future firmware change.
- Three non-fatal unused-parameter warnings originate in the cached STM32CubeF4 HAL flash-extension source.
- Wi-Fi module identity and behavior are still unconfirmed.

## VERIFY pins still unconfirmed
- LCD data address `0x68040000` remains computed and must be verified with a display test.

## Decisions made (and why)
- Use a Spark-1-specific board definition rather than a different vendor board profile.
- Pin the PlatformIO platform and cached framework/tool packages in `platformio.ini`.
- Keep FreeRTOS out of Stage 1; TIM6 supplies the HAL tick, leaving SysTick unused.
- Do not upload or mark hardware behavior verified without user confirmation.
- Keep `.github/copilot-instructions.md` and `docs/hardware-facts.md` as the instruction and hardware-facts paths.

## Next recommended step
Proceed with Stage 2 (FreeRTOS).
