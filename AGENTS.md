# Agent instructions

Before doing anything, read these files in full:
1. .github/copilot-instructions.md  (project rules, forbidden items, working style)
2. docs/hardware-facts.md           (the only source of pins/addresses/buses)
3. docs/PROGRESS.md                 (current status; update it at the end of every task)

Summary of non-negotiables:
- Target STM32F407ZGT6, PlatformIO, framework = stm32cube, FreeRTOS as middleware.
- No RT-Thread, Arduino or ESP-IDF in firmware. No guessed pins. No secrets in the repo.
- Plan first, wait for approval, then implement. Never claim something works on
  the board unless the user confirmed it.
- Run `pio run -e rt_spark` after firmware changes and show real output.
- Wi-Fi is RW007 over SPI2 (not SDIO). Microphone is the onboard one via ES8388 on I2S3.