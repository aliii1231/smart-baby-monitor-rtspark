# Third-party references

## RW007 transport and identification

Reference: [RT-Thread-packages/rw007 at
94df57f856bc2e8661022a379aa1c3d6a3bc5149](https://github.com/RT-Thread-packages/rw007/tree/94df57f856bc2e8661022a379aa1c3d6a3bc5149).
Copyright (C) 2018, Real-Thread Information Technology Ltd.
Licence: Apache-2.0; the upstream licence is retained verbatim in
[licenses/RW007-Apache-2.0.txt](licenses/RW007-Apache-2.0.txt).
The reference repository has no root NOTICE file at this revision.

Consulted `inc/spi_wifi_rw007.h`, `src/spi_wifi_rw007.c`, and
`example/rw007_stm32_port.c`. The new `rw007_protocol.c`,
`rw007_transport.c` and `spi2_bus.c` adapt the wire definitions, two-phase
exchange and reset/IRQ sequence. Changes include explicit serialization,
bounded buffers/deadlines, mockable bus operations and HAL/FreeRTOS APIs.
No upstream RT-Thread driver, operating system, WLAN framework or rt_* API
is compiled into the firmware.

Historical boot change:
[9736fb5be5959c0517ddada0d76182e29c270b0b](https://github.com/RT-Thread-packages/rw007/commit/9736fb5be5959c0517ddada0d76182e29c270b0b).
It identifies firmware 2.0.x protocol changes and removes boot-mode selection
in favor of fixed SPI. This is evidence for the implementation assumption,
not evidence of the firmware installed on this board.

## RW007 station/JOIN ABI reference

Consulted the historical [RT-Thread v4.0.3 WLAN device header](https://github.com/RT-Thread/rt-thread/blob/v4.0.3/components/drivers/wlan/wlan_dev.h)
(Apache-2.0) for station mode, security bit values, `rt_wlan_info` fields,
password capacity and station event IDs. These are represented as explicit
byte offsets/constants in the PoC; no RT-Thread code or API is built.
The standalone [Rust RW007 0.1.0 `JoinParams` documentation](https://docs.rs/rw007/latest/rw007/commands/struct.JoinParams.html)
was used only as an independent cross-check for the 92-byte JOIN layout and
field offsets. Its simplified security enum values are not used for the
RT-Thread wire encoding, and no Rust implementation code was copied.
