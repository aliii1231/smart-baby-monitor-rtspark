# FreeRTOS Kernel

- Source: STM32CubeF4 1.28.3 package, `Middlewares/Third_Party/FreeRTOS/Source`.
- Version: FreeRTOS Kernel V10.3.1.
- License: MIT; see `LICENSE.txt` and the copyright/license notices in the source.
- Port: GCC ARM Cortex-M4F, with `heap_4.c` for dynamic allocation.

CMSIS-RTOS wrappers are not included in the firmware build. The kernel core,
headers, selected port and heap implementation are built directly.
