# smart-baby-monitor-rtspark

## Phase 1: RT-Spark Stage 1 bring-up

This stage configures the STM32F407ZGT6 for a 168 MHz clock from the
8 MHz HSE, logs over USART1 (PA9 TX / PA10 RX, 115200 8N1), and blinks
the active-low red LED on PF12. HAL uses TIM6 as its millisecond timebase.
FreeRTOS is not included in this stage.

The PlatformIO packages are pinned in `platformio.ini`:

- PlatformIO Core: 6.2.0
- `ststm32`: 20.0.0
- STM32CubeF4 framework: 1.28.3
- GNU Arm toolchain package: 1.70201.0 (GNU Arm Embedded 7.2.1)
- OpenOCD package: 3.1200.7

From the project root, build with:

```text
pio run -e rt_spark
```

With the board connected to the USB-DBG port, upload through its onboard
ST-Link with:

```text
pio run -e rt_spark -t upload
```

Open the USART1 serial log at 115200 baud with:

```text
pio device monitor -e rt_spark
```

The build and upload commands are separate; an upload and physical-board
test have not been performed as part of this stage.