# Copilot instructions: Smart Baby Monitor (BCA182 Project 1)

## Target
- Board: RT-Thread RT-Spark (Spark-1), MCU **STM32F407ZGT6**.
- Build: **PlatformIO** in VS Code, `platform = ststm32`, `framework = stm32cube` (HAL/LL).
- RTOS: **FreeRTOS** added as middleware (CMSIS-RTOS wrapper optional). Use the FreeRTOS API directly.
- Use a separate timer (e.g. TIM6) as the HAL timebase. SysTick belongs to FreeRTOS.

## Forbidden
- No RT-Thread OS, RT-Thread Studio, rt_* APIs, Arduino, or ESP-IDF in the final firmware.
- RT-Thread driver code may be read as reference only. If logic is ported, add an attribution comment and a note in `docs/attribution.md`.
- No secrets (Wi-Fi password, API keys, tokens) in the repo. Use `.env`, `secrets.h` (git-ignored) and commit only `*.example` files.

## Hardware ground truth
- **The only source of pin numbers, I2C addresses and bus topology is `docs/hardware-facts.md`** (derived from the schematic PDF in `docs/`).
- Never guess a pin. If a pin is not listed, or is marked VERIFY, stop and ask me to check the schematic.
- Key facts: AHT21 (not AHT10) on software I2C; AP3216C, ICM-20608 and ES8388 on I2C2; microphone via ES8388 on I2S3/I2S3ext; Wi-Fi is RW007 on SPI2 (shared with flash, needs a mutex); LCD is ST7789V3 over FSMC.

## Working style
1. For any new feature, **first give a short plan** (files, tasks, queues, pins used). Wait for my approval before writing code.
2. One driver or feature per branch and per commit. Conventional commit messages (`feat:`, `fix:`, `docs:`, `test:`).
3. Every driver comes with a minimal serial-log demo or a test.
4. Keep hardware-independent logic (thresholds, debounce, event state machine, cry-confirmation rule, message encoding) in separate files with **no HAL includes**, so it can be unit tested in the PlatformIO `native` environment.
5. After a change, tell me the exact `pio run` / `pio test` command to verify. I will build, flash and paste back real output. Do not claim something works unless I confirmed it.

## Firmware rules
- Separate FreeRTOS tasks: sensing, audio capture/features, connectivity, display/alarm, event logging.
- Communication between tasks via queues, task notifications or semaphores. Shared buses (I2C2, SPI2) are protected by mutexes. DMA/ISR code only uses `...FromISR` APIs.
- No blocking calls, long delays or heap allocation in time-critical audio paths. Prefer static allocation.
- Handle failures: sensor missing, Wi-Fi lost, queue full, SD/flash error. These become defined fault states, never silent success.
- Add instrumentation: `uxTaskGetStackHighWaterMark`, `xPortGetMinimumEverFreeHeapSize`, and task latency logging.
- Use a watchdog (IWDG) with a documented timeout.

## Data and privacy
- Do not store or stream continuous raw audio by default. Send features or short bounded windows only after a positive local trigger, using authenticated and encrypted transport where possible.

## Safety wording
- This is an educational prototype. Never write code, UI text or docs that claim medical diagnosis, breathing detection, infant-movement detection, or certified safety monitoring.

## Repository layout (keep to it)
```
platformio.ini      board/   src/   lib/   include/   test/
backend/   mobile/   ml/   docs/   .github/
```