# smart-baby-monitor-rtspark

## Current stage: Stage 2 (FreeRTOS)

Target: RT-Spark (Spark-1), STM32F407ZGT6, built with PlatformIO and STM32Cube
HAL. FreeRTOS Kernel V10.3.1 is vendored under `lib/FreeRTOS-Kernel/` from the
STM32CubeF4 1.28.3 package. The GCC ARM Cortex-M4F port and `heap_4.c` are used
directly; CMSIS-RTOS wrappers are not part of the build.

Stage 1 has been verified on hardware by the user: SYSCLK=168000000 Hz,
USART1 at 115200, active-low red LED PF12 blinking at 1 Hz, and uptime matching
a stopwatch. Stage 2 keeps HAL's millisecond timebase on TIM6 and gives SysTick
to FreeRTOS.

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

No upload is performed as part of this Stage 2 implementation task. Hardware
behavior of the FreeRTOS scheduler and tasks remains unverified until the user
flashes and checks the board.
