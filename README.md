# smart-baby-monitor-rtspark

## Current stage: Phase 3 audio, Stage A (I2S3 and ES8388 bring-up)

Target: RT-Spark (Spark-1), STM32F407ZGT6, built with PlatformIO and STM32Cube
HAL. FreeRTOS Kernel V10.3.1 is vendored under `lib/FreeRTOS-Kernel/` from the
STM32CubeF4 1.28.3 package. The GCC ARM Cortex-M4F port and `heap_4.c` are used
directly; CMSIS-RTOS wrappers are not part of the build.

Stage 1 and Stage 2 have been verified on hardware by the user. Stage A's
software I2C probe was also verified: AHT21 address 0x38 ACK, idle PE0/PE1 high,
5 us SCL half-period, and 126 us transaction. Stage B is implemented but not
yet tested on the board.

The I2C2 AP3216C and ICM-20608-G implementation is written and not tested on
the board. It uses PF0/PF1 (AF4) at 100 kHz with a shared FreeRTOS mutex and
bus recovery. The combined task samples the ICM at 100 ms and AP3216C every
500 ms; it publishes an 8-record queue entry every 500 ms. It polls only; PG12
and PG13 interrupts are unused. A movement flag describes movement of the
board only. AP3216C proximity is a local obstruction/placement indication and
does not indicate infant presence. Missing devices, bus errors, invalid sensor
data, and AP3216C IR overflow are reported as faults; invalid ALS/proximity
values are not presented as normal readings.

Phase 3 Stage A adds I2S3 master clock generation with I2S3ext circular DMA
receive and ES8388 ADC-only initialization. It is written, not tested on the
board. The PLLI2S setup targets 16 kHz; its calculated rate is 16000.601 Hz
(about +37.6 ppm, excluding HSE crystal tolerance). The ADC is configured for
differential LINPUT1-RINPUT1, +24 dB PGA, 0 dB digital volume, 16-bit I2S,
256x MCLK and shared LRCK. Register writes are read back; mismatches are
reported as AUDIO_FAULT. Audio DMA callback notifications feed a priority-3
task, which sends once-per-second statistics to the log task. It does not
compute audio features or store/stream audio on the board. The HAL-free
`audio_features` module is currently exercised only by native tests.

## Stage 2 structure

- `src/main.c`: clock and GPIO setup, decoded reset-cause logging, then starts
  the FreeRTOS application. Reset flags are cleared after they are captured.
- `src/app_tasks.c`: priority-2 LED task and priority-1 log task. The LED uses
  `vTaskDelayUntil`; the log task drains a message queue and reports uptime,
  current/minimum free heap, and each task's stack high-water mark once a second.
- `src/usart1_log.c`: USART1 output serialized by a FreeRTOS mutex after the
  scheduler starts. Application tasks submit messages through `App_LogMessage`.
- `src/stm32f4xx_it.c`: TIM6 remains the HAL tick at NVIC priority 6. With
  priority grouping 4, this is below the FreeRTOS syscall ceiling at priority 5;
  TIM6 only updates HAL time and does not call FreeRTOS APIs. SysTick is the
  FreeRTOS tick and does not call `HAL_IncTick()`.
- `include/FreeRTOSConfig.h`: preemptive 1 kHz scheduler, Cortex-M interrupt
  priorities, overflow/malloc hooks, mutexes, notifications and timers. The
  16 KiB `heap_4` heap covers the two task stacks, kernel objects, timer service
  task and queue while reserving most SRAM for application buffers.
- `lib/FreeRTOS-Kernel/`: kernel sources, headers, ARM_CM4F port, heap_4 and
  license/readme; library metadata selects only those sources for the build.
- `src/swi2c.c`: open-drain PE0/PE1 software I2C, DWT timing and bounded stretch
  timeout. Each transaction suspends/resumes FreeRTOS task scheduling.
- `src/aht21.c` and `src/aht21_frame.c`: AHT21 transactions, integer frame
  parsing, CRC-8 and signed temperature formatting.
- `src/sensor_task.c`: 2 s sensor task, 3 attempts per cycle, 10 s fault
  recovery, and an 8-record queue consumed by the log task.
- `src/i2c2_bus.c`: HAL I2C2 at 100 kHz on schematic-confirmed PF0/PF1 AF4,
  50 ms mutex acquisition, bounded HAL transfers, and SDA recovery (up to nine
  SCL pulses, STOP, peripheral reset, and HAL re-init).
- `src/i2c2_sensors.c`: AP3216C reset/configuration, ALS range readback,
  burst ALS/proximity/IR sample with IR-overflow validity handling, and
  ICM-20608 WHO_AM_I/configuration/14-byte burst sample.
- `src/sensor_math.c`: HAL-free AP3216C register decoding, integer tilt,
  range-1 lux conversion, and board-motion hysteresis; covered by
  `test/test_sensor_math`.
- `src/i2c2_sensor_task.c`: 100 ms ICM polling, AP3216C read every fifth
  cycle, 500 ms timestamped records, latched board motion, and drop counting.
- `src/audio_capture.c`: I2S3 master TX clock generation, I2S3ext RX on
  circular DMA, AF6/AF7 pin setup, and half/full callback notifications.
  The TX DMA ring is silent data used only to clock the codec; received audio
  stays in normal SRAM in two 160-frame stereo halves (1280 B total RX).
- `src/es8388.c`: ADC-only ES8388 setup over the shared I2C2 mutex, with
  readback verification for every register write. No MICBIAS is enabled; the
  board schematic supplies microphone bias externally.
- `src/audio_task.c`: priority-3 DMA consumer, first-500-ms settling discard,
  once-per-second callback/overrun/sample-rate/channel-extrema/heap/stack
  records sent to the log task. It never writes to USART1 directly.
- `src/audio_features.c`: HAL-free integer peak, RMS, DC mean and clipping
  analysis. It is covered by `test/test_audio_features` and is not used by
  board firmware in Stage A.

PlatformIO packages are pinned in `platformio.ini`:

- PlatformIO Core: 6.2.0
- `ststm32`: 20.0.0
- STM32CubeF4 framework: 1.28.3
- GNU Arm toolchain package: 1.70201.0 (GNU Arm Embedded 7.2.1)
- OpenOCD package: 3.1200.7

## Build and serial log

From the project root, build with:

```text
pio run -e rt_spark
```

Open the USART1 log at 115200 baud with:

```text
pio device monitor -e rt_spark
```

Run the hardware-independent AHT21, sensor-math and audio-feature tests on the
host with:

```text
pio test -e native
```

To build the separate audio diagnostic image, which continues capture after
ES8388 register readback mismatches and reports a warning, use:

```text
pio run -e rt_spark_audio_debug
```

No upload is performed as part of this implementation. Phase 3 Stage A, the
AHT21 Stage B and I2C2 sensor drivers/tasks remain unverified on hardware
until the user flashes and checks the board.
