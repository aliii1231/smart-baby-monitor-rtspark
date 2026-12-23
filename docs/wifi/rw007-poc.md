# Session 03 Stage 1: RW007 identification

## Latest user-reported hardware status

- RW007 identification and read-only scanning are hardware-verified.
- JOIN command acknowledgement has been observed on hardware. The user also
  reported `RW007 state=ASSOCIATED error=OK` unchanged during five minutes of
  continuous serial monitoring (`cb_seq=1 cb_trace=1 cb_overflow=0
  cb_log_drop=0`).
- Other hardware attempts ended in `DISCONNECTED` / `REMOTE_ERROR`; association
  reliability is not yet established. The five-minute observation used the
  previously flashed JOIN diagnostic, not the newer post-DISCONNECT observer.
- The exact binary running during the five-minute observation is not archived.
  The current local `rt_spark_wifi_join` build is the newer post-DISCONNECT
  observer and has not been hardware-tested. Do not treat it as the image
  currently on the board.
- Latest user-reported Phase 5 hardware run: association and ARP TX/RX passed,
  lwIP link UP, DHCP `BOUND` at `10.179.32.53/24` with gateway `10.179.32.89`,
  and ICMP ping returned 4/4 replies (0% loss, 20–1163 ms). This verifies one
  Wi-Fi/IP connectivity run; long-duration stability, renewal/reconnect,
  TCP/TLS and application networking remain unverified. See the
  [DHCP integration report](lwip-dhcp-scaffold.md) for runtime headroom.

**Hardware-verified identification:** SPI transport, INIT, GET_SN (32-byte
value), and GET_VSR (24-byte value) completed successfully at SPI2 /128,
328125 Hz. The user reported final state `IDENTIFIED`. This records command
identification at the original Stage 03 checkpoint; association and network
operation were not part of that image. The slow image was uploaded and verified
in the prior user-authorized upload step; no upload is performed in this task.
Branch `feature/wifi-rw007-poc` was created from clean `feature/ml-pipeline`
at `75ddafa`. A local commit is authorized after verification; no push is
authorized before the final report is reviewed.

At the original Stage 03 checkpoint, scope was reset, SPI transport, INIT,
serial number, firmware version and MAC queries. That image had no networking
stack, association or scan path. Later Phase 5 sections below document the
station scan and JOIN work. The exact version text remains excluded from logs.
The later Phase 5 DHCP/ICMP result is recorded in the latest status above;
TCP, TLS and application networking remain unverified.

## Hardware

Ground truth: [hardware-facts.md](../hardware-facts.md), sections 6/7,
cross-checked against [RT-Spark HW1.1 schematic](../RT-Spark-schematic-HW1.1.pdf),
PDF pages 3 (MCU), 5 (flash), 8 (RW007), dated 2023-06-10.

| Signal | STM32 pin | Use |
|---|---|---|
| SPI2 SCK | PB13, AF5 | Mode 0 clock |
| SPI2 MISO | PC2, AF5 | Module to MCU |
| SPI2 MOSI | PC3, AF5 | MCU to module |
| RW007 CS | PF10 | Software active-low select |
| INT/BUSY | PG11 | Readiness input; then falling-edge EXTI |
| nRST | PG15 | Active-low reset |
| W25Q128 CS | PB12 | Always high in this PoC |

SPI2 is shared with flash, not SDIO. U12 CLK and nCS also carry BOOT0/BOOT1
labels. The CS net also connects to nCS_INT0/1. Module power is +3V3;
there is no host power-switch net. LOG_TX/LOG_RX are unconnected.
Supply stability, pin operation and MISO tri-state behavior are not measured.

## Pinned protocol and boot decision

Reference commit: **94df57f856bc2e8661022a379aa1c3d6a3bc5149**,
Apache-2.0. See [attribution](../attribution.md) and retained licence.

An old RW007 guide describes BOOT0=1/BOOT1=0 for SPI and 1/1 for UART.
However, upstream commit **9736fb5be5959c0517ddada0d76182e29c270b0b**
explicitly changes the protocol for firmware 2.0.x and removes those strap
writes, stating fixed SPI mode. The pinned current STM32 example retains
that sequence. This implementation targets that protocol family; it does
not combine old strap behavior with a new protocol or probe unknown modes.

Initialization establishes both CS outputs high, holds PG15 low, keeps SCK
low as GPIO and PG11 input with pull-down. It then holds reset for 100 ms,
releases reset, polls PG11 high every 5 ms for at most 3 s, and waits 200 ms
to settle. It configures SPI2 AF5, then PG11 pull-up/falling-edge EXTI at
NVIC priority 6. All these durations are reference-based or conservative
host deadlines, not measured module requirements. Readiness failure leaves
both chip selects high and logs FAULT. Older firmware is unsupported until
identified separately; there is no automatic strap fallback or reflashing.

## Transport and validation

SPI master mode 0, 8 bits, MSB first, software NSS. The default environment
uses /64 (656250 Hz calculated from PCLK1=42 MHz). The controlled slow build
uses /128; the user-reported board rate was 328125 Hz.
One FreeRTOS mutex protects bus configuration, reset and each transfer phase;
mutex acquisition is limited to 50 ms. Future flash clients must use this
same bus module/mutex, with a device-specific interface added at that time.
No flash driver or flash write/erase is introduced here.

Headers are serialized byte-by-byte, little-endian, without C bitfields or
RT-Thread structures. Header byte 1 is `(phase << 4) | ready`; sequence is
at bytes 4/5, packet length at 6/7. Master magic words are 0x67452301 and
0xEFCDAB89; slave magic words are 0x98BADCFE and 0x10325476.
Phases are master command/data 1/2 and slave command/data 3/4.
Phase 1 checks magic/type; phase 2 also checks the echoed sequence, matching
the reference. Sequences cycle 1..65533. Nonzero lengths must be 8..1528.

Each phase owns CS and the mutex. The header and payload in phase 2 remain
under one CS assertion. Payload clocks round up to four-byte alignment;
TX storage is a fully zero-padded 1528-byte buffer, RX is another 1528 bytes.
SPI calls time out after 50 ms. The mutex is released before each 100 ms
IRQ wait. Stale notifications are cleared before phase-1 CS release only;
phase-2 completion notifications are preserved even if they arrive early.
The ISR increments a counter and sends a FreeRTOS task notification only.

Commands are INIT=0, GET_SN=4, GET_VSR=5 and MAC_GET=2, with no arguments.
Each command packet has payload length 8, type 4, command u32 and zero
argument length u32. Responses must have packet type 5, matching command,
consistent nested lengths, zero remote result and bounded data. Unrelated
responses/callbacks do not count as success. GET_SN must contain a nonempty
bounded opaque value; it is not interpreted as text. Version is nonempty
printable text; MAC must be nonzero, nonbroadcast and unicast.
The pinned reference API declares a 24-byte SN buffer and a 16-byte version
buffer, but its response helper copies the returned length without checking
the SN buffer capacity. The observed module returned 32 SN bytes, so this PoC
uses an opaque 32-byte GET_SN destination and enforces 32 bytes as its
evidence-based command maximum; larger values fail closed. GET_VSR is now
limited to 24 bytes based on the structurally consistent response observed on
this board; this is a local PoC support ceiling, not a protocol-wide maximum.
MAC accepts 6 bytes or the header union's 8-byte padded representation.

Each logical command keeps one packet and one allocated sequence across at most
three bounded transport attempts. Subsequent exchanges only drain responses
until a 2 s command deadline. Retries stop once payload clocks begin, because
the remote command may already have been accepted. Any remaining timeout,
malformed header, backpressure or remote failure reports FAULT; there is no
unbounded retry or silent success.
The user verified the fixed identification command sequence, including the
initial bounded retry described below. SET_MODE is deliberately omitted; this
task does not enable station/AP operation.

## Tasks, logging and watchdog

The opt-in environment uses its own main, a priority-2 worker (768 stack
words) and priority-1 log task (512 words). It reuses clock configuration,
TIM6 HAL tick, FreeRTOS SysTick and USART1 code. Only the log task writes
USART1 after scheduler start. A 12-record queue carries bounded messages;
overflow increments a dropped-log counter. Sensor/audio tasks are not
started in this standalone environment; their source and release behavior
are preserved. Default environment remains `rt_spark`.

Logs include command/result, stage, sequence, last received header on fault,
IRQ count, readiness pin, free/minimum heap, worker stack HWM and log drops.
Only all successful queries permit the runtime `IDENTIFIED` state. There is
no serial evidence yet; the compiled state name is not a hardware claim.

IWDG uses /64 and reload 3999: nominal 8 s at 32 kHz LSI, tolerance-dependent
and not measured. Only the worker refreshes it between commands/heartbeats.
Fault reporting remains alive and feeds it; a hung worker causes a reset.
Fatal allocation/stack hooks halt; after watchdog startup this causes reset.
Before watchdog startup a fatal halt needs manual reset. IWDG is not frozen
for debugger pauses. Boot logs include raw RCC_CSR for diagnostic resets.

## Checks performed

## Stage 1B diagnostics after first hardware failure

Previously observed board output was `reset=OK ready=1 SPI2=656250 Hz`, then
INIT failed `BAD_HEADER` at stage 1 with 16 zero RX bytes and IRQ=0 at the
failure line. This is the hardware observation; the diagnostics below are newly
implemented and have not been flashed or tested on the board.

The worker queues PG11 and IRQ checkpoints for reset assertion, reset release,
readiness, CS assertion, before and after the first SPI exchange. For a first
header failure it logs the complete intended 16-byte TX header, the received
header, classification (ALL_ZERO/NONZERO/INVALID), stage, sequence, error,
HAL status, PG11 and IRQ count. Logging stays out of IRQ handlers and reaches
USART1 through the existing log task.

At this earlier diagnostic stage, `rt_spark_wifi_poc_slow` selected /128 and
could send up to two extra phase-1 samples after BAD_HEADER. Those samples were
active protocol traffic and could affect module state. The latest recovery
implementation removes these polls from both environments; the slow build now
differs only by its /128 prescaler. Reset and boot selection remain unchanged.

Interpretation: ALL_ZERO means all sampled MISO bits were low; it cannot tell
apart wrong wiring, disabled module output or a compatible electrical idle.
NONZERO means a valid expected response header; INVALID means nonzero data
failed framing/sequence/length checks. HAL_OK only confirms the local SPI
operation completed. PG11 high and IRQ edges are independent status evidence,
not proof the module accepted a header. The installed RW007 variant/firmware is
still unidentified, so fixed-SPI 2.x compatibility remains uncertain.

### User-provided /128 hardware response and full-header diagnostics

The user-provided `/128` run reported PCLK1=42000000, CR1=0x0334, BR=6,
divisor=/128, calculated SPI2=328125 Hz, CPOL=0, CPHA=0, MSB-first, and 2-line
duplex. The initial phase-1 response was 16 zero bytes and BAD_HEADER. The two
diagnostic poll logs showed only their first four RX bytes:

```text
poll 1: 00 30 04 00, previous class=1, SPI status=OK, IRQ=2
poll 2: 00 41 04 00, previous class=2, SPI status=OK, IRQ=3
final: IRQ=4, dropped=6
```

The old `class=1` meant the complete buffer passed the phase-3 parser (phase,
magic words and length); it did not check phase-3 sequence. Prefix `0x30`
encodes phase 3 with SRDY clear, and `0x04` encodes four slave RX buffers and
zero slave TX buffers under the pinned little-endian bitfield layout. The old
`class=2` meant the complete buffer failed the *expected phase-3* parser. Its
prefix `0x41` indicates phase 4 with SRDY set, but because the remaining 12
bytes were not logged, phase-4 magic, sequence and length could not be checked.
The earlier logs therefore do not establish that poll 2 was a valid phase-4
header. SPI status OK only means the local HAL transfer completed. Neither
class means module identification succeeded.

That earlier diagnostic implementation recorded all 16 bytes and decoded
phase-3 and phase-4 candidates, but its extra polls could alter module state.
It has been superseded by transaction-attempt tracing described below.

The reported `dropped=6` came from six failed zero-wait sends to the old
12-record log queue. The worker's higher priority and burst of checkpoints,
header and poll messages can fill that queue before the logger transmits them.
The count does not identify which six records were lost, so it cannot prove
which polls ran from serial output alone.

The protocol reference's normal flow is phase 1, wait for the interrupt,
phase 2 with the same transaction sequence, then check phase 4 and any bounded
payload. The reference does not wait for a falling PG11 edge before initial
phase 1; startup waits for ready high and a settle interval. A logic analyzer on
PF10 CS, PB13 SCK, PC3 MOSI, PC2 MISO and PG11 can correlate wire responses
with IRQ timing.

Earlier diagnostic-poll log format (superseded):

```text
RW007 hdr=poll1 txseq=<n> RX=<16 bytes>
RW007 meta=poll1 zero=<0|1> type=<n> flags=0x<n> ready=<0|1> rxbuf=<n> txbuf=<n> expect=<transaction-seq> seq=<n> len=<n> magic=<m1>/<m2> p3=<status> p4=<status>
RW007 snap=poll1 SPI=<status> HAL=<n> PG=<before>><after> IRQ=<before>><after> tick=<before>><after> drop=<n> hlost=<n>
```

Current software verification (diagnostic firmware has not been reflashed):
`pio test -e native` passed 47/47. `rt_spark_wifi_poc` and
`rt_spark_wifi_poc_slow` both built successfully with RAM 36608/131072 B and
flash 21224/1048576 B. `rt_spark` built successfully with RAM 36508/131072 B
and flash 32468/1048576 B. `git diff --check` passed. The initial full builds
showed three existing unused-parameter warnings in the cached STM32Cube HAL
flash-extension source; no project-source warnings were reported.

### Second physical test and SPI rate reporting correction

The second user-provided hardware log again showed reset OK, PG11 ready high,
HAL status 0, and an all-zero phase-1 RX header. It reported `SPI2=1050000 Hz`.
That number came from a software calculation bug: `SPI_BAUDRATEPRESCALER_64`
is an encoded CR1.BR value, not the integer divisor 64. Dividing PCLK1 by the
encoded value gave 1.05 MHz. The SPI configuration itself remained /64. Rate
reporting now reads CR1.BR and decodes 000..111 as /2 through /256; the rate is
computed from the actual CR1 bits and PCLK1. At PCLK1=42 MHz this gives
656250 Hz for /64 and 328125 Hz for /128. These are calculations, not pin
measurements.

The log now includes PCLK1, CR1, BR encoding, decoded divisor, CPOL, CPHA,
bit order and duplex mode. The PG11 EXTI handler stores the latest HAL tick
with its IRQ count; task logs report the count and last tick outside the ISR.
The reset sequence, /64 default, CS timing, phase framing and boot selection
are unchanged. The second test's two IRQ edges occurred after the immediate
first-header failure log; their exact edge times were not present in that log.

### Latest user-provided /64 hardware result and slow comparison build

The latest hardware log confirms the corrected rate report against the
peripheral configuration: `PCLK1=42000000`, `CR1=0x032C`, `BR=5`, decoded
divisor `/64`, and calculated `SPI2=656250 Hz`. It also reports `CPOL=0`,
`CPHA=0`, MSB-first, and 2-line duplex. This is a register-based frequency
calculation, not a logic-analyzer measurement. The first exchange still failed:
`BAD_HEADER`, stage 1, sequence 1, HAL status 0, PG11 high, and 16 zero RX
bytes. IRQ count was 0 at that immediate failure log; the later command line
reported IRQ=2 and `lastIRQtick=972`. This does not establish that a valid
response reached the host.

At that earlier point, the `rt_spark_wifi_poc_slow` PlatformIO environment inherited the isolated
`rt_spark_wifi_poc` source filter and flags, overriding only
`RW007_SPI_PRESCALER=SPI_BAUDRATEPRESCALER_128` and
`RW007_HEADER_POLL_COUNT=2`. With PCLK1=42 MHz, the intended calculated SPI2
clock is 328125 Hz. It keeps the same reset and protocol sequence. After the
initial BAD_HEADER it performs no more than two bounded, 16-byte phase-1 header
samples. These transmit active protocol headers; they are not passive reads.
Each sample separately acquires the shared bus mutex (50 ms bound), asserts
RW007 CS while keeping flash CS high, performs one SPI transfer (50 ms HAL
timeout), and deasserts both CS lines/releases the mutex on completion. No
payload is clocked by those samples; the regular transport retains the 1,528-byte
RX-capacity and rounded-length checks. The slow image's source filter includes
only the PoC main, SPI2 bus, RW007 protocol/transport, clock, interrupt and
USART logging files; it does not include the normal application, sensor or
audio task sources. Compilation verifies this build configuration, not its
behavior on the board.

That earlier comparison was software-built but not hardware-tested; its polling
configuration is superseded by the bounded transaction recovery below. No
firmware was uploaded. Module identity and installed firmware remain unknown.

Remaining: HAL_OK establishes only local transfer completion. The module's
installed firmware remains unknown. If a corrected-rate diagnostic still
reads all zeros, capture PF10 CS, PB13 SCK, PC3 MOSI, PC2 MISO, PG15 reset and
PG11 on a logic analyzer to verify the electrical exchange. Do not infer
successful communication from the calculated clock or GPIO status.

### Latest full-header hardware evidence and bounded recovery

The user-provided `/128` capture is a hardware observation from the earlier
diagnostic-poll firmware:

```text
Initial INIT seq=1: RX=00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00; p3=BAD_HEADER
Diagnostic poll 1 seq=2: RX=00 30 04 00 00 00 00 00 FE DC BA 98 76 54 32 10; type=3, seq=0; p3=OK
Diagnostic poll 2 seq=2: RX=00 41 04 00 02 00 00 00 FE DC BA 98 76 54 32 10; type=4, ready=1, seq=2; expected INIT seq=1; p4=BAD_SEQUENCE
IRQ count increased 0 to 3; header_lost=0; identification unsuccessful.
```

The phase-3 header has the pinned slave magic and type. The reference checks
those fields for phase 3 but does not require its sequence field to match the
host. This is evidence of partial protocol-format compatibility, not proof of
INIT success or module identity. The phase-4 header has the expected magic and
type but echoes sequence 2, so it is not a valid phase-4 response for INIT
sequence 1. Both diagnostic polls transmitted phase-1 sequence 2 and neither
performed phase 2. That sequence match makes diagnostic state interference a
strong hypothesis, but the capture cannot prove causation. The initial zero
header likewise cannot establish whether the module accepted the MOSI request
while returning zeros on MISO.

The new source change is **implemented but not hardware-tested**. It removes
the extra diagnostic phase-1 polling entirely; `rt_spark_wifi_poc_slow` now
changes only SPI2 from /64 to /128. A logical command allocates one sequence
and retains the exact command packet across no more than three full attempts.
Each attempt sends phase 1, accepts phase 3 only when its type/magic/length are
valid, waits up to 100 ms for the IRQ, then sends phase 2 with the same
sequence. Phase 4 must validate and echo that sequence. Invalid phase 3 never
leads to phase 2. Advertised and four-byte-padded lengths are checked against
the RX capacity before payload clocks. Retries stop once payload clocks begin,
because the command may have reached the module. Reset/boot selection,
SPI-mutex handling, CS cleanup and existing transfer deadlines are preserved.

Each attempt stores both 16-byte TX/RX headers, stage/result, sequence, HAL
statuses, IRQ counts and HAL-tick snapshots in a fixed three-entry RAM trace.
Only failed/retried transaction traces are queued, after the bus helper releases
CS and the mutex. Lines use compact 32-hex-digit headers; the log task remains
the only USART1 writer. Each queue wait is capped at 20 ms. `trace_lost` counts
records that could not be queued and `trace_overflow` reports a full trace.

Expected diagnostic shape (illustrative placeholders, not observed output):

```text
RW007 try=1/3 seq=1 TX1=<32 hex> TX2=<32 hex>
RW007 try=1 seq=1 RX1=<32 hex> RX2=<32 hex>
RW007 try=1 result=BAD_HEADER stage=1 HAL=<p1>/<p2>/<payload> IRQ=<start>/<p1>/<wait>/<p2> T=<start>/<p1>/<wait>/<p2>
RW007 cmd=0 result=BAD_HEADER ...
RW007 state=FAULT ... trace_lost=0 trace_overflow=0
```

Software verification for this revision: all 52 native cases passed. Final
builds passed for `rt_spark_wifi_poc` (RAM 36956/131072 B, flash 20728/1048576 B),
`rt_spark_wifi_poc_slow` (same sizes), and `rt_spark` (RAM 36508/131072 B,
flash 32468/1048576 B). The full compile emitted three unused-parameter
warnings from the cached STM32Cube `stm32f4xx_hal_flash_ex.c`; no RW007 project
source warnings remained after cleanup. `git diff --check` passed.

Hardware verification remains required. On a fresh reset, capture all three
attempts at one fixed SPI speed and verify that every phase-1 and phase-2 header
uses the same original sequence, phase 2 follows only a valid phase 3, and the
phase-4 echo matches. If all three attempts fail, keep the FAULT result and
capture PF10 CS, PB13 SCK, PC3 MOSI, PC2 MISO, PG11 and PG15 with a logic
analyzer. The module firmware/version and the original all-zero response cause
remain unknown. No successful identification is claimed.

Native tests include independent full phase-3/phase-4 headers, phase-4 sequence
checks, bad magic/length, all-zero classification, exact 16-byte formatting,
bounded log wait policy, bounded poll count, timeout and bus cleanup, and RX
boundaries. They validate software behavior only, not module firmware or
electrical timing.

### Pre-flash RX capacity correction

Code review found that `Rw_Exchange` previously trusted the peer's 16-bit
`S2M_len` when choosing the payload transfer size, while the caller supplied
only an implicit 1,528-byte RX array. A malformed module header could therefore
cause HAL SPI to write past that array before `Rw_Response` had a chance to
reject the packet.

The transport API now receives the destination capacity explicitly. Header
lengths are rejected above 1,528 during parsing, and phase 2 independently
checks both the advertised length and four-byte-rounded transfer count against
the RX capacity before calling the payload transfer. The maximum header value
65,535 is rejected without transfer; arithmetic is widened to `size_t` before
alignment, and capacities above the protocol buffer maximum are rejected.
Failures return `RW_BAD_LENGTH` or `RW_RX_TOO_SMALL`; phase cleanup still
deasserts CS/releases the mutex. After the bounded-recovery update below,
malformed protocol headers may be retried up to three times with the same
transaction sequence; an insufficient local destination capacity is returned
without payload transfer or retry. Parser copy length remains bounded by the
received packet length, declared nested length and caller output capacity.

Native mock tests cover zero response, 1,528-byte maximum, 1,529-byte response,
the maximum 16-bit length, malformed headers and aborted transfers. They assert
that invalid lengths cause no payload transfer and that CS/bus ownership is
released. Outgoing protocol buffers are fixed at 1,528 bytes, all command
payloads are zero-padded, and the only RX payload transfer is through the newly
capacity-checked transport interface. This correction is software-tested only;
hardware flashing remains blocked until review.

Native fixtures independently specify little-endian bytes and Python struct
formulas. Tests exercise the actual HAL-free transport through a fake bus:
golden headers/commands, malformed lengths/magic/type, command mismatch,
remote error, sequence echo/wrap, alignment, INIT response, sequence-preserving
retries, IRQ timeouts, transfer failures, and CS/mutex cleanup.
They do not validate physical GPIO, interrupt timing or installed firmware.

### GET_SN BAD_LENGTH parser diagnostics

The user-provided hardware run reports INIT succeeding on its second bounded
attempt, using sequence 1 through phase 3 and phase 4. The next command,
GET_SN (`cmd=4`), failed `BAD_LENGTH` at stage 5 with exchange sequence 4.
Its phase-4 header advertised 52 transport packet bytes:
`00 40 04 00 04 00 34 00 FE DC BA 98 76 54 32 10`. A subsequent diagnostic
run captured `reason=7 rx=52 cap=24 outer=44 type=5 cmd=4 value=32 remote=0
fields=1F submit_seq=3 response_seq=4`, confirming that the whole packet was
structurally consistent but its 32-byte value exceeded the old caller cap 24.
The 52 bytes are 8 bytes of transport packet envelope + 12 bytes of response
metadata + 32 value bytes. The packet length is already four-byte aligned, so
SPI padding adds no extra byte. No payload content was provided or logged.

`Rw_ResponseEx` reports stable numeric reasons. The prior diagnostic build
preserved rejection behavior and its 24-byte caller capacity. The capacity
fix described below supports the observed value while keeping all packet and
nested-length checks:

| Code | Meaning | Existing parser status |
|---:|---|---|
| 0 | No length failure | unchanged |
| 1 | Received packet shorter than 8 bytes | `BAD_LENGTH` |
| 2 | Received packet larger than 1,528 bytes | `BAD_LENGTH` |
| 3 | Declared outer payload exceeds 1,520 bytes | `BAD_LENGTH` |
| 4 | Declared outer payload differs from actual packet length | `BAD_LENGTH` |
| 5 | Response payload is shorter than the 12-byte response metadata | `BAD_PACKET` |
| 6 | Nested value length differs from the outer payload remainder | `BAD_LENGTH` |
| 7 | Nested value exceeds caller destination capacity | `BAD_LENGTH` |
| 8 | Packet pointer is null | `BAD_LENGTH` |
| 9 | Output-length pointer is null | `BAD_LENGTH` |
| 10 | Nonempty value has a null destination | `BAD_LENGTH` |
| 11 | GET_SN value exceeds this PoC's 32-byte maximum | `BAD_LENGTH` |

The diagnostic record contains the actual received packet length and caller
capacity. `fields` is a bit mask for safely parsed fields: bit 0 outer length,
bit 1 response type, bit 2 command ID, bit 3 nested value length, and bit 4
remote result. A clear bit means that field is unavailable; the printed `-`
is distinct from a parsed numeric zero. The parser checks the received packet
size, outer length, and minimum response metadata bounds before reading nested
fields. On any rejection it leaves output length zero and copies no partial
value. The transport's phase-3/phase-4 and echoed-sequence checks are unchanged.

Command summary logs now distinguish `submit_seq` from `response_seq`. The
former is the sequence allocated by the command-submission exchange; the latter
is the sequence of the exchange that returned the response packet. Since valid
sequences range from 1 to 65533, `response_seq=0` means no response packet was
received. Sequence allocation and the three-attempt same-sequence transport
policy are unchanged.
No serial-number bytes, MAC address, raw GET_SN packet, or response payload are
logged. Diagnostic lines are queued only after each exchange has released CS
and the SPI mutex. The queue wait is bounded; existing dropped-log,
`trace_lost`, and trace-overflow counters remain in effect.

Actual user-provided parser diagnostic from the previous build:

```text
RW007 parse status=BAD_LENGTH reason=7 rx=52 cap=24 outer=44 type=5 cmd=4 value=32 remote=0 fields=1F submit_seq=3 response_seq=4
```

With the capacity fix, a successful GET_SN should log only status, length and
transaction metadata, for example:

```text
RW007 cmd=4 result=OK bytes=32 stage=5 submit_seq=<n> response_seq=<m> IRQ=<count> lastIRQtick=<tick>
RW007 SN validated bytes=32
```

The user later provided actual GET_SN success output:
`RW007 cmd=4 result=OK bytes=32 stage=5 submit_seq=3 response_seq=4` and
`RW007 SN validated bytes=32`. The serial value remains opaque bytes and is
never printed, truncated, or treated as a null-terminated string.

### GET_SN destination-capacity correction

The pinned upstream header defines `RW00x_CMD_GET_SN` as command 4, and its
packed `rw007_resp` contains `cmd`, `len`, `result`, then a variable-length
value. Its public API declares `rw007_sn_get(char sn[24])`, but the pinned
`spi_get_data` copies `response->len` bytes to that buffer without a capacity
argument or a bound check. That reference API is not safe for the user-observed
32-byte response. The protocol's generic packet maximum remains 1,528 bytes;
it is not the SN command maximum.

Pinned source: [command IDs and packed response layout](https://raw.githubusercontent.com/RT-Thread-packages/rw007/94df57f856bc2e8661022a379aa1c3d6a3bc5149/inc/spi_wifi_rw007.h#L208-L236),
[GET_SN API and unchecked copy path](https://raw.githubusercontent.com/RT-Thread-packages/rw007/94df57f856bc2e8661022a379aa1c3d6a3bc5149/src/spi_wifi_rw007.c#L832-L862).

Before this change, the PoC worker used `uint8_t value[25]` but passed a
24-byte GET_SN capacity to the parser. The extra storage byte could serve as a
terminator for a 24-byte text value, but could not hold the observed 32-byte
response. Increasing only the parser capacity would have overflowed the local
array; the storage and the parser's capacity are now both 32 bytes.

This PoC now defines `RW_CMD_SN_MAX_VALUE_SIZE=32`, directly based on the
confirmed hardware length. The worker passes a 32-byte `uint8_t` destination
and capacity for GET_SN. It needs no terminator because code does not interpret
the bytes as text. `Rw_ResponseEx` independently enforces that command-specific
32-byte ceiling even if a caller later supplies a larger destination. It first
validates the actual packet size, outer length, minimum metadata, nested value
length and command/result fields. It then rejects values above the command max
or caller capacity before copying. The output length remains zero on rejection;
there is no truncation or partial copy. A 33-byte GET_SN response fails with
reason 11 (`COMMAND_MAXIMUM`); malformed lengths retain their existing checks.
Other command capacities remain INIT=0, GET_VSR=24, MAC=8. GET_SN validation is
length/structure-only and logs only the validated byte count.

Native tests use independent Python-`struct` fixtures for the 52-byte response
with 32 nonzero, non-NUL-terminated bytes and a structurally valid 53-byte
response with a 33-byte value. They cover exact 32-byte acceptance, 31-byte
destination rejection, command-max rejection with a larger buffer, malformed
outer/nested lengths, no partial copy, canary preservation and binary handling.
These checks do not prove that all RW007 firmware versions use a 32-byte
maximum; larger variants fail safely pending separate evidence.

At the time this earlier GET_SN section was written, its capacity fix had not
been tested. The subsequent user-provided board results now confirm INIT and
GET_SN success; the current unresolved command-5 result is recorded below.

### GET_VSR 24-byte capacity correction

The user-provided hardware result is: INIT succeeded; GET_SN succeeded with a
32-byte value; GET_VSR (`cmd=5`) returned `BAD_LENGTH reason=7`, with a
44-byte packet, outer payload 36, response type 5, command 5, value length 24,
remote result 0, and caller capacity 16. The packet layout is consistent:
8-byte `spi_data_packet` envelope + 12-byte `rw007_resp` metadata + 24 value
bytes. The parser rejected only because 24 exceeded its caller capacity.
No payload bytes were provided or logged.

The pinned header names command 5 `RW00x_CMD_GET_VSR` and declares
`rw007_version_get(char version[16])`; its generic response value is variable
length. The reference helper copies the response length without a destination
capacity check. It does not document a command-5 maximum, text encoding or
terminator rule. The 16-byte API array therefore is not treated as a safe
response maximum. The observed 24-byte value supports a 24-byte ceiling for
this PoC and tested module only. Values above 24 fail closed with parser reason
11 before copying; the transport limit remains 1,528 bytes and all envelope,
nested-length and caller-capacity checks remain active.

The local worker's physical `uint8_t` destination remains 32 bytes. Its
command-5 logical capacity is 24 bytes. Version validation examines the full
declared length: nonempty printable ASCII is accepted, with one optional NUL
only at the final byte. Embedded NULs and nonprintable bytes are rejected.
The parser itself copies length-delimited bytes and does not assume a string
terminator. Neither version bytes nor serial numbers, MAC addresses or payloads
are logged. This correction was software-only at that checkpoint; the later
user-provided board result below confirms GET_VSR acceptance.

### Networking milestone audit and roadmap

The pinned reference is the Apache-2.0 RW007 source at
[`94df57f856bc2e8661022a379aa1c3d6a3bc5149`](../attribution.md). Its generic
command packet is `data_len:u32, data_type:u32, cmd:u32, value_len:u32, value[]`;
command packets use `data_type=4`. Responses use the same 8-byte envelope,
`data_type=5`, then `cmd:u32, value_len:u32, result:i32, value[]`. Callback
events use `data_type=6` and the response-shaped body. The reference gives
`SPI_MAX_DATA_LEN=1520` bytes for the data buffer, so the outer data packet
uses at most 1,528 bytes including its 8-byte envelope. Every future parser
must validate actual received length, declared outer length, nested length,
command/event ID and destination capacity before access or copy. The reference
does not publish fixed response lengths for scan/join callbacks. The command
and callback evidence below establishes that the pinned host driver contains
these paths; it does not establish support in the installed module firmware.
At the time this roadmap audit was written, association had not been tested on
the board. Later Phase 5 reports record association and one successful DHCP
and ICMP run; repeated association, long-duration stability, DHCP renewal and
reconnect reliability remain unverified. TCP, TLS and application networking
are still future work. See
the pinned [packet and command definitions](https://raw.githubusercontent.com/RT-Thread-packages/rw007/94df57f856bc2e8661022a379aa1c3d6a3bc5149/inc/spi_wifi_rw007.h#L135-L257),
[mode/scan/join/disconnect calls](https://raw.githubusercontent.com/RT-Thread-packages/rw007/94df57f856bc2e8661022a379aa1c3d6a3bc5149/src/spi_wifi_rw007.c#L902-L956),
[callback dispatch](https://raw.githubusercontent.com/RT-Thread-packages/rw007/94df57f856bc2e8661022a379aa1c3d6a3bc5149/src/spi_wifi_rw007.c#L606-L684),
and [station-frame send path](https://raw.githubusercontent.com/RT-Thread-packages/rw007/94df57f856bc2e8661022a379aa1c3d6a3bc5149/src/spi_wifi_rw007.c#L1030-L1058).

The following audit table describes the evidence and implementation status at
that earlier roadmap checkpoint. Later Phase 5 hardware observations and
software work are recorded in the dated sections below.

| Need | Reference ID/path and structure | Evidence and limits |
|---|---|---|
| Set station mode | Command 1 `SET_MODE`; request value is `rt_wlan_mode_t` bytes, sent with `sizeof(mode)`. Generic response is command 1 plus result and variable value. | Pinned host call exists; installed-module support is unverified. Enum width/encoding is inherited from its RT-Thread ABI, not specified as a portable wire format. Define and verify explicit bytes before use. |
| Discover APs (optional for a known test AP) | Command 6 `SCAN`, empty value. Reports arrive as callback type 6; `resp.cmd` is `RT_WLAN_DEV_EVT_SCAN_REPORT`, and the value is interpreted by that driver as `struct rt_wlan_info`. Command 12 `SCAN_STOP`, empty value, is available to stop an active scan. | Request and callback paths exist in source; installed-module support is unverified. Exact event IDs/layout and maximum report length are not fixed by this RW007 header; bound each callback by received packet length and 1,520-byte data capacity. No guessed AP count or record size. |
| Associate | Command 7 `JOIN`; request value is `rw007_ap_info_value` containing `rt_wlan_info` and a password array. Generic response is command 7 with `result` and variable value. | Host call exists; installed-module support is unverified. Its payload is a raw RT-Thread structure with ABI-dependent fields; the pinned source does not define portable serialization or fixed response length. Resolve the firmware-compatible request layout and supported authentication modes before implementation. Keep credentials in ignored local settings and out of logs. |
| Configure lwIP link identity | Command 2 `MAC_GET`, empty value; response is generic command 2 metadata plus a variable MAC value. The header's union has `mac_value[8]` with a comment that two bytes are padding. | The pinned host call exists; installed-module support and exact returned length are unverified. The current PoC accepts only 6 or 8 bytes and validates locally without logging them. Require a validated six-byte MAC for the lwIP netif or document any padding before use. |
| Monitor link state | Asynchronous callback packets (`data_type=6`) carry event IDs in `rw007_resp.cmd`; the reference forwards station events to WLAN event handling. Command 9 `DISCONNECT` has no request value and receives the generic response. | Callback path and disconnect command exist in the reference; installed-module support is unverified. There is no dedicated connection-status query in the pinned command list, and the station event ID set is supplied by the RT-Thread WLAN headers. Confirm event values/ordering against the module before using them for state transitions. |
| IPv4 / DHCP | No RW007 DHCP command. Station Ethernet frames use data type 1 (`DATA_TYPE_STA_ETH_DATA`) in both directions. | The reference forwards received station frames to its host WLAN stack. DHCP must run in a host stack such as lwIP after association. This PoC has no netif, DHCP client or frame dispatch yet. |
| TCP | No RW007 TCP command. Use host lwIP TCP over the station Ethernet-frame path. | Protocol source shows Ethernet data transfer types; TCP/IP behavior is not implemented or hardware-tested here. Enforce the 1,520-byte data-buffer limit and verify the usable MTU/frame format. |
| Protected backend connection | No RW007 command. Use a host TLS client above lwIP TCP, with server certificate and hostname validation. | Requires a compatible TLS library, trustworthy time for certificate checks, protected local credential provisioning, and measured RAM/stack use. Wi-Fi association security alone does not protect application traffic to the backend. |
| Loss and reconnect | Consume validated disconnect/link callbacks; retry command 7 with bounded backoff; use command 9 for an intentional disconnect. | No automatic reconnect policy is specified by this PoC. Event ordering, retry timing, and whether repeated JOIN is safe need hardware validation. |

### Planned Wi-Fi milestone at the time of this audit: callbacks and station mode

The current PoC handles identification response packets only. `Rw_ResponseEx`
rejects callback packets as unrelated, and the PoC has no event dispatcher.
The next implementation should add a bounded type-6 callback parser and
explicit command-1 station-mode request/response handling. It must retain the
1520-byte protocol data-buffer ceiling, validate outer and nested lengths
before parsing, and queue events to a FreeRTOS connectivity task. The pinned
reference uses an RT-Thread enum for the `SET_MODE` value and does not define a
portable byte encoding, so define and test the explicit mode bytes before
sending them. Hardware verification should confirm the command response and
known station-mode event behavior without associating yet.

After that milestone, continue the roadmap:

1. Add a FreeRTOS connectivity task and use the bounded callback and
   station-mode support above. Scanning remains optional when the test AP is
   known; add command 6 only if discovery is needed.
2. Implement and verify command-7 association to a local
   test AP using a local-only credential source, and confirm association from
   a validated callback. Define the RT-Thread request structure as explicit
   wire bytes and use bounded response parsing.
3. Add a bounded dispatcher for station Ethernet frames, then an lwIP netif
   and DHCP client.
   Verify address, gateway and DNS state with a local test network before
   attempting a remote service.
4. Test bounded TCP exchange with a local server, then a TLS connection with
   certificate/hostname validation to a controlled backend. Do not send
   monitor events to a backend before encryption and authentication checks
   pass.
5. Test AP loss, module reset and server failure. Use event-driven link state
   plus capped backoff; report fault and recovery states without logging
   credentials or identifiers.

This roadmap described the status at the time of its audit. Subsequent Phase 5
work implemented the RW007 netif and DHCP client; the latest user report
confirms one DHCP-bound IPv4 connection and successful ICMP replies. TCP, TLS,
backend delivery, long-duration stability, renewal and reconnect remain
unverified.
The configured FreeRTOS heap is 32 KiB, so lwIP packet pools, TLS buffers,
task stacks and queues need measured RAM budgeting before enabling backend
traffic. The STM32F407 has 128 KiB main SRAM plus 64 KiB CCM; DMA buffers must
remain in DMA-accessible SRAM.

### User-verified RW007 identification milestone

The user-reported hardware run used SPI2 at 328125 Hz with prescaler /128.
The HW1.1 schematic and current source pin configuration agree: SCK PB13 AF5,
MISO PC2 AF5, MOSI PC3 AF5, RW007 CS PF10, INT/BUSY PG11, reset PG15, and flash
CS PB12 held deselected during Wi-Fi transfers. No boot-selection pins or
protocol settings were changed for this run.

```text
SPI2 = 328125 Hz, prescaler /128
INIT attempt 1: RX=00000000000000000000000000000000 result=BAD_HEADER
INIT attempt 2: result=OK, same transaction sequence
cmd=0 result=OK submit_seq=1 response_seq=2
cmd=4 result=OK bytes=32
RW007 SN validated bytes=32
cmd=5 result=OK bytes=24
state=IDENTIFIED error=OK ready=1 IRQ=22 heap=23976 min=23976 HWM=482 dropped=4 trace_lost=0 trace_overflow=0
```

The serial-number and version contents and MAC address were not logged. In this
PoC, `IDENTIFIED` means INIT, GET_SN, GET_VSR, and MAC_GET all passed their
response and local validation checks. The exact returned version string is
therefore intentionally unavailable in this report. This status does not show
Wi-Fi association, DHCP, TCP, TLS, or internet/backend connectivity. The
normal `rt_spark` application remains the default; its build source filter
excludes only the isolated PoC entry point and transport files.

### Finalization verification rerun

The complete native suite and all requested firmware environments were rerun
using the existing PlatformIO installation (no dependencies were installed).
The first native invocation was blocked by permissions on PlatformIO's existing
global lock/cache; rerunning with cache access passed. No upload target was run.

```text
py -m platformio test -e native
================= 68 test cases: 68 succeeded in 00:00:07.983 =================

py -m platformio run -e rt_spark_wifi_poc
RAM:   [===       ]  28.2% (used 36956 bytes from 131072 bytes)
Flash: [          ]   2.0% (used 21336 bytes from 1048576 bytes)
rt_spark_wifi_poc  SUCCESS   00:00:02.174

py -m platformio run -e rt_spark_wifi_poc_slow
RAM:   [===       ]  28.2% (used 36956 bytes from 131072 bytes)
Flash: [          ]   2.0% (used 21336 bytes from 1048576 bytes)
rt_spark_wifi_poc_slow  SUCCESS   00:00:02.400

py -m platformio run -e rt_spark
RAM:   [===       ]  27.9% (used 36508 bytes from 131072 bytes)
Flash: [          ]   3.1% (used 32468 bytes from 1048576 bytes)
rt_spark  SUCCESS   00:00:02.600
```

All three builds emitted no warnings. `git diff --check` passed. The release
environment remains the default and excludes the PoC entry point; the slow
prescaler is confined to `rt_spark_wifi_poc_slow`.

#### GET_VSR correction software checks

```text
py -m platformio test -e native
================= 68 test cases: 68 succeeded in 00:00:08.706 =================

py -m platformio run -e rt_spark_wifi_poc
RAM:   [===       ]  28.2% (used 36956 bytes from 131072 bytes)
Flash: [          ]   2.0% (used 21336 bytes from 1048576 bytes)
rt_spark_wifi_poc  SUCCESS   00:00:03.094

py -m platformio run -e rt_spark_wifi_poc_slow
RAM:   [===       ]  28.2% (used 36956 bytes from 131072 bytes)
Flash: [          ]   2.0% (used 21336 bytes from 1048576 bytes)
rt_spark_wifi_poc_slow  SUCCESS   00:00:02.726

py -m platformio run -e rt_spark
RAM:   [===       ]  27.9% (used 36508 bytes from 131072 bytes)
Flash: [          ]   3.1% (used 32468 bytes from 1048576 bytes)
rt_spark  SUCCESS   00:00:02.640
```

All listed checks passed; these builds emitted no warnings. The release
environment excludes the PoC sources. Build and native-test results establish
software behavior only; the separate user-reported run below confirms GET_VSR
acceptance.

Final actual output from `pio test -e native`:

```text
native         test_aht21           PASSED    00:00:01.588
native         test_audio_features  PASSED    00:00:01.488
native         test_rw007_protocol  PASSED    00:00:01.577
native         test_sensor_math     PASSED    00:00:01.395
native         test_wav_header      PASSED    00:00:01.516
================= 37 test cases: 37 succeeded in 00:00:07.564 =================
```

26 existing tests and 11 RW007 tests passed. The first sandboxed attempt
could not acquire PlatformIO's global `platforms.lock`; rerunning with cache
access succeeded. This was an environment permission failure, not a test
assertion failure. PlatformIO executable was invoked from its existing
installation because `pio` was not on the shell PATH.

Final actual output from `pio run -e rt_spark_wifi_poc -e rt_spark`:

```text
RAM:   [===       ]  27.9% (used 36508 bytes from 131072 bytes)
Flash: [          ]   3.1% (used 32468 bytes from 1048576 bytes)
RAM:   [===       ]  27.9% (used 36592 bytes from 131072 bytes)
Flash: [          ]   1.8% (used 18692 bytes from 1048576 bytes)
Environment        Status    Duration
-----------------  --------  ------------
rt_spark           SUCCESS   00:00:02.468
rt_spark_wifi_poc  SUCCESS   00:00:03.487
========================= 2 succeeded in 00:00:05.956 =========================
```

The first two size lines are release, the next two PoC. RAM includes the
unchanged 32 KiB FreeRTOS heap; task stacks and queue storage are allocated
from it and must not be added again to the static total. Runtime availability
and HWM remain unmeasured. Full local outputs are in ignored
`logs/rw007-native.txt` and `logs/rw007-build.txt`.
No compiler errors or project-source warnings. Initial full builds emitted
the three pre-existing unused `Banks` warnings in STM32Cube HAL flash code;
the final incremental build emitted no warnings.

## Hardware verification

The user completed the identification test using the `/128` slow diagnostic
configuration. The exact results are recorded above. No board upload was part
of this final documentation and build verification task. The PoC does not need
an access point, credentials or server for these identity queries.

At this earlier identification checkpoint, SPI speed margin, physical bus
arbitration with a real flash client, shared power behavior, simultaneous audio
timing and module firmware compatibility remained unverified. AP3216C's
dark-box glitch remains OPEN. ML and fold 5 are untouched. Subsequent Phase 5
networking evidence is summarized at the top of this document.

### Parser diagnostic software verification

Actual commands and outcomes for the parser-diagnostic change:

```text
pio test -e native
================= 60 test cases: 60 succeeded in 00:00:07.113 =================

pio run -e rt_spark_wifi_poc
RAM:   [===       ]  28.2% (used 36956 bytes from 131072 bytes)
Flash: [          ]   2.0% (used 21272 bytes from 1048576 bytes)
rt_spark_wifi_poc  SUCCESS   00:00:02.502

pio run -e rt_spark_wifi_poc_slow
RAM:   [===       ]  28.2% (used 36956 bytes from 131072 bytes)
Flash: [          ]   2.0% (used 21272 bytes from 1048576 bytes)
rt_spark_wifi_poc_slow  SUCCESS   00:00:02.134

pio run -e rt_spark
RAM:   [===       ]  27.9% (used 36508 bytes from 131072 bytes)
Flash: [          ]   3.1% (used 32468 bytes from 1048576 bytes)
rt_spark  SUCCESS   00:00:02.070
```

The first unprivileged PlatformIO invocation was blocked by access to its
existing global `platforms.lock`; the rerun with the existing PlatformIO cache
access completed successfully. The initial full PoC and release compiles each
emitted three `-Wunused-parameter` warnings in cached STM32Cube HAL flash
extension source (`Banks`); no RW007 project-source warnings were emitted. The
final incremental reruns for all three environments emitted no warnings. No
firmware was uploaded. Tests/builds confirm software behavior and compilation
only. At that earlier checkpoint the follow-up hardware log confirmed the
parser reason and the separate 32-byte capacity fix still needed testing.
Later user-provided output confirmed INIT, GET_SN and GET_VSR success; this
earlier checkpoint's pending-test note is superseded by the verified milestone
above.

### GET_SN capacity-correction verification

Actual final run for the 32-byte capacity correction:

```text
pio test -e native
================= 62 test cases: 62 succeeded in 00:00:08.088 =================

pio run -e rt_spark_wifi_poc
RAM:   [===       ]  28.2% (used 36956 bytes from 131072 bytes)
Flash: [          ]   2.0% (used 21288 bytes from 1048576 bytes)
rt_spark_wifi_poc  SUCCESS   00:00:02.925

pio run -e rt_spark_wifi_poc_slow
RAM:   [===       ]  28.2% (used 36956 bytes from 131072 bytes)
Flash: [          ]   2.0% (used 21288 bytes from 1048576 bytes)
rt_spark_wifi_poc_slow  SUCCESS   00:00:02.558

pio run -e rt_spark
RAM:   [===       ]  27.9% (used 36508 bytes from 131072 bytes)
Flash: [          ]   3.1% (used 32468 bytes from 1048576 bytes)
rt_spark  SUCCESS   00:00:02.357
```

All three final builds were incremental and emitted no warnings. The native
tests and builds establish software behavior and compilation only. At that
checkpoint the 32-byte GET_SN acceptance had not been flashed or verified;
later user-provided hardware output confirms GET_SN success.

## Session 04 audit: station mode and association BLOCKED

Audit baseline: `feature/wifi-rw007-poc` at `dd2f7ec`, equal to
`origin/feature/wifi-rw007-poc` at the start of the audit. Session 03's
IDENTIFIED hardware result above remains valid. No station-mode, JOIN, callback,
DHCP, TCP, TLS, or backend implementation was added in Session 04.

The pinned protocol establishes the generic command envelope and command IDs,
but not the complete portable wire formats required for this feature:

- `SET_MODE` is command 1. The pinned driver passes `&mode` with
  `sizeof(rt_wlan_mode_t)`. The enum definition, value width, and build flags
  that determine its wire representation are not included in the pinned RW007
  source. A fixed-width encoding cannot be selected from this evidence alone.
- `JOIN` is command 7. The driver constructs `rw007_ap_info_value` containing
  `struct rt_wlan_info` and `passwd[RT_WLAN_PASSWORD_MAX_LENGTH]`, fills fields
  for security, 2.4 GHz band, rate, channel, hidden, RSSI, SSID and BSSID, then
  sends `sizeof(value)`. The referenced RT-Thread header/configuration defining
  field types, password maximum, structure alignment/padding, SSID representation
  and security enum values is not pinned here. The raw struct is not a portable
  wire format; no request length or byte layout is assumed.
- Callback packets use generic data type 6 and a response-shaped body. The
  pinned dispatcher reads the event ID from `resp.cmd`; connection/disconnection
  IDs and their meaning are RT-Thread `RT_WLAN_DEV_EVT_*` constants not defined
  in the RW007 repository. The source forwards non-AP events to the station
  event handler, but does not define a portable set of station event IDs or a
  success/failure payload contract. A callback parser must not mark CONNECTED
  until the matching event IDs and packet semantics are sourced.

These findings are visible in the [pinned command/type declarations](https://raw.githubusercontent.com/RT-Thread-packages/rw007/94df57f856bc2e8661022a379aa1c3d6a3bc5149/inc/spi_wifi_rw007.h#L149-L159),
[SET_MODE and JOIN construction](https://raw.githubusercontent.com/RT-Thread-packages/rw007/94df57f856bc2e8661022a379aa1c3d6a3bc5149/src/spi_wifi_rw007.c#L902-L924),
and [callback dispatch](https://raw.githubusercontent.com/RT-Thread-packages/rw007/94df57f856bc2e8661022a379aa1c3d6a3bc5149/src/spi_wifi_rw007.c#L636-L663).

### Evidence needed to resume

Provide an authoritative schema or source revision matching the installed
module firmware that defines: (1) SET_MODE bytes and length; (2) JOIN request
field order, widths, byte order, SSID and password limits/termination, security
encoding and padding; and (3) station connected, connect-failed and
disconnected callback event IDs, body lengths, result semantics and ordering.
The existing identity queries continue to pass their previous tests; the next
work remains blocked until these protocol details are verifiable without ABI
guesswork. Credentials remain unconfigured and no secret was added to the repo.
No credential input file was created. The current root `.gitignore` does not
yet list `secrets.h` or `.env`; before credentials are added, add and verify the
ignore rule and track only a placeholder `*.example` file.

### Session 04 audit-only verification

No firmware or test source was changed. The full existing native suite passed
68/68. Existing release and PoC images also rebuilt successfully:

```text
py -m platformio test -e native
================= 68 test cases: 68 succeeded in 00:00:07.490 =================

py -m platformio run -e rt_spark_wifi_poc
RAM:   [===       ]  28.2% (used 36956 bytes from 131072 bytes)
Flash: [          ]   2.0% (used 21336 bytes from 1048576 bytes)
rt_spark_wifi_poc  SUCCESS   00:00:02.033

py -m platformio run -e rt_spark_wifi_poc_slow
RAM:   [===       ]  28.2% (used 36956 bytes from 131072 bytes)
Flash: [          ]   2.0% (used 21336 bytes from 1048576 bytes)
rt_spark_wifi_poc_slow  SUCCESS   00:00:02.079

py -m platformio run -e rt_spark
RAM:   [===       ]  27.9% (used 36508 bytes from 131072 bytes)
Flash: [          ]   3.1% (used 32468 bytes from 1048576 bytes)
rt_spark  SUCCESS   00:00:02.084
```

No compiler warnings were emitted and `git diff --check` passed. These
commands exercised only the already-implemented identification firmware; they
provide no evidence for SET_MODE, JOIN or station callback behavior. No upload
was run.

## Session 04: ABI-compatible station and read-only scan implementation

The earlier Session 04 audit above is the initial blocked audit and is
superseded by this software implementation. The statements in this section
that the scan image was not hardware-tested describe the state at that
checkpoint; the later user-verified scan result is recorded at the end of this
file. At that implementation checkpoint, JOIN and association compatibility
remained unverified; later Phase 5 observations below supersede that status.

### ABI evidence and wire layout

The historical [RT-Thread v4.0.3 `wlan_dev.h`](https://github.com/RT-Thread/rt-thread/blob/v4.0.3/components/drivers/wlan/wlan_dev.h)
defines `RT_WLAN_STATION=1`, `RT_WLAN_MODE_MAX=3`, security modes as bit-mask
values, SSID length/value as one byte plus 33 bytes, and the 60-byte
`rt_wlan_info`. Its station event IDs are CONNECT=1, CONNECT_FAIL=2 and
DISCONNECT=3; SCAN_REPORT=9 and SCAN_DONE=10. The pinned RW007 package reads the
callback ID from `resp.cmd` and uses this RT-Thread event numbering.

A standalone layout probe compiled with the installed ARM GCC 7.2.1 and the
firmware's Cortex-M4/Thumb/softfp flags reproduced the v4.0.3 declarations.
It measured:

| Type or field | Size / alignment / offset |
| --- | --- |
| `rt_wlan_mode_t` | 1 byte, align 1; station value 1 |
| `rt_wlan_security_t` | 4 bytes, align 4 |
| `rt_802_11_band_t` | 4 bytes, align 4; 2.4 GHz value 1 |
| `rt_wlan_dev_event_t` | 1 byte under this compiler ABI |
| `rt_wlan_ssid` | 34 bytes, align 1; `len` 0, `val[33]` 1 |
| `rt_wlan_info` | 60 bytes, align 4; security 0, band 4, datarate 8, channel 12, RSSI 14, SSID 16, BSSID 50, hidden 56 |
| `rw007_ap_info_value` | 92 bytes, align 4; info 0, `passwd[32]` 60 |

The firmware now has ARM-only compile-time ABI assertions for those sizes and
offsets. The assertions make a compiler/ABI change fail the build so SET_MODE
is reviewed again. This probe used declarations transcribed from the pinned
header; it does not prove which compiler flags or RT-Thread revision produced
the firmware currently installed on the RW007.

The Rust `JoinParams` documentation independently describes a 60+32=92 byte
layout and the same `rt_wlan_info` offsets. Its simplified `Security` enum uses
different numeric values, so the PoC uses the v4.0.3 RT-Thread security
bitmasks instead (OPEN=0; WPA2 AES PSK=`0x00400004`).

### Implemented protocol support

- SET_MODE command 1 is encoded as a one-byte station enum value `01`; the
  request is 17 bytes before the transport's three zero pad bytes.
- JOIN command 7 is encoded as a fixed 92-byte `rw007_ap_info_value` with
  explicit little-endian fields. The outer command packet is 108 bytes. It
  accepts open networks with no password or WPA2 AES PSK with 8–31 printable
  ASCII bytes. The limit is 31 because the pinned C driver reserves a NUL in
  its 32-byte `passwd` array and its `passwd[key.len] = '\0'` would write out
  of bounds when `key.len` is 32. SSIDs are length-delimited, limited to 1–32
  bytes and reject embedded NUL. Channel 0 means unspecified; otherwise only
  1–14 is accepted. No JOIN is sent by the demo and no credentials are stored.
- Callback parsing validates the outer packet length, data type, nested length,
  and for SCAN_REPORT requires at least the known 60-byte info prefix and a
  valid SSID length before reading fields. Trailing bytes remain opaque.
  Unknown event IDs are counted and ignored without changing
  connection state. Connect, connect-fail and disconnect events map to
  CONNECTED, FAULT and DISCONNECTED only after their callback envelope validates.
- The opt-in `[env:rt_spark_wifi_scan]` inherits the already-used `/128`
  SPI2 setting and enables `RW007_SCAN_DIAGNOSTIC`. It identifies the module,
  requests station mode, then sends one read-only scan command. Callback drain
  waits are bounded to 15 seconds; AP count is capped at 16 and overflow is
  reported. Its summary is privacy-safe; the later diagnostic correction below
  adds numeric packet and event metadata, but never prints SSIDs, BSSIDs, MACs,
  serials, credentials or raw response bytes. JOIN remains disabled.
- The normal `rt_spark_wifi_poc`, `rt_spark_wifi_poc_slow` and default release
  build do not automatically run the scan. The release source filter remains
  unchanged, SPI pins/timing, reset sequence and boot selection were not edited.

This is an explicit credential interface through `Rw_EncodeJoin` arguments,
not a credential-storage feature. A future caller must provide the AP settings
at runtime and must not log them. The AP mode is not supported. WPA2 passphrases
of 32–63 bytes, WPA3, enterprise authentication and non-printable passphrases
are deliberately rejected by this PoC encoder.

### Verification and hardware status

- Native tests: **76/76 passed**, including fixed SET_MODE, JOIN and scan
  callback fixtures, malformed lengths, unknown event behavior, 31/32-byte
  password limits, no partial output and the 16-AP cap.
- `rt_spark_wifi_poc`: passed; RAM 36,968 B, flash 22,072 B.
- `rt_spark_wifi_poc_slow`: passed; RAM 36,968 B, flash 22,072 B.
- `rt_spark_wifi_scan`: passed; RAM 36,968 B, flash 22,984 B.
- `rt_spark`: passed; RAM 36,508 B, flash 32,468 B. Its source filter and
  functional sources were not changed.
- Builds emitted three existing unused-parameter warnings from the vendored
  STM32CubeF4 `stm32f4xx_hal_flash_ex.c` (`Banks` in mass erase and WRP helper
  functions); no warnings came from the new RW007 source. No board upload,
  station association or scan was performed.

At this checkpoint the scan image was **software-built, not board-tested**.
The user later reported a successful hardware scan, recorded below. Scan
success is not evidence of association, DHCP, TCP, TLS or internet access.
Installed module firmware/compiler ABI compatibility remains an open question
for JOIN and station callbacks.

## Session 04: scan BAD_PACKET diagnostic correction

### Hardware evidence and interpretation

The user-reported scan failure followed successful identification, station-mode
acknowledgement and scan-request submission. The captured 16-byte header was:

```text
00 40 31 00 A2 02 90 00 FE DC BA 98 76 54 32 10
```

The pinned `spi_slave_response` layout decodes this as phase 4, flags/ready 0,
slave RX buffer field 1, slave TX buffer field 3, sequence `0x02A2` (674),
advertised S2M length 144, and both valid slave magic values. The header is a
valid phase-4 candidate only if 674 matches the host sequence for that drain
exchange; the hardware report did not include that expected sequence. If
accepted, 144 is the complete `spi_data_packet` size (8-byte outer header plus
136 bytes of its declared payload), not 144 bytes of inner payload. Its 4-byte
rounded SPI size is also 144 and fits the unchanged 1,528-byte RX buffer. The
header alone does not establish a valid packet or scan result.

The pinned C driver checks phase, magic and phase-4 sequence, transfers the
advertised packet, queues it, then treats `slave_tx_buf > 0` as a signal to
schedule another empty read. It does not establish from that code that the
field's numeric value is an exact packet count. For a callback, `data_type` is
6 and the inner response begins with event ID, value length and result. The
driver's scan-report handler exposes one `rt_wlan_info` (the known 60-byte
prefix) and passes `sizeof(rt_wlan_info)` to its event layer; it does not read
trailing bytes. The extra 64 bytes implied by a structurally consistent
144-byte fixture are therefore accepted only as opaque bytes by this PoC. Their
meaning is unknown. These details come from the pinned
[transport implementation](https://raw.githubusercontent.com/RT-Thread-packages/rw007/94df57f856bc2e8661022a379aa1c3d6a3bc5149/src/spi_wifi_rw007.c)
and [wire definitions](https://raw.githubusercontent.com/RT-Thread-packages/rw007/94df57f856bc2e8661022a379aa1c3d6a3bc5149/inc/spi_wifi_rw007.h).

### Cause established and limits

The exact inner validation that produced the earlier `BAD_PACKET` cannot be
identified from the supplied header: it contains no received data packet,
outer `data_len`, `data_type`, callback event, nested length or SSID length.
The earlier scan caller also collapsed any non-OK callback-parser status to
`BAD_PACKET`, hiding which check failed. This status-normalization defect is
confirmed in the source path; the underlying packet defect is not established.
The 144-byte size itself is within the protocol's 1,528-byte maximum and is
not a reason to relax any length checks.

### Software diagnostic correction

- Added numeric reasons for packet bounds, outer length, unsupported data type,
  callback envelope, nested length, short scan record, invalid SSID length,
  transport header/sequence/length, drain limit and timeout. The scan path now
  preserves parser/transport status rather than replacing it with `BAD_PACKET`.
- Diagnostics report status, reason, received length, phase, actual/expected
  exchange sequence, advertised transport length, ready and buffer fields,
  plus safely parsed numeric outer type, callback event, nested length, result
  and opaque extension length. Unavailable values print `-`. No payload,
  SSID, BSSID, MAC, serial, password or other identifier is logged.
- The RX buffer remains 1,528 bytes. Header validation, exact outer and nested
  length checks, 4-byte padding checks, sequence checks, timeouts, mutex and
  CS cleanup are unchanged. SCAN_REPORT requires the complete 60-byte known
  prefix; it reads only documented ABI fields within that prefix and does not
  inspect trailing bytes.
- The scan worker drains only after a validated exchange reports pending slave
  data, with a maximum of 16 phase exchanges per burst and a 15-second overall
  deadline. The numeric `slave_tx_buf` value is treated only as a nonzero
  continue signal. Already-announced pending packets are drained after
  SCAN_DONE before success is reported. UART logging is queued after CS and
  the SPI mutex are released, with each queue wait capped at 20 ms and at most
  four successful packet detail lines; failures remain reportable.
- Native suite: **82/82 passed**. The independent fixtures cover the exact
  hardware header, 80-byte scan callback, structurally consistent 144-byte
  packet, malformed outer/nested/envelope lengths, invalid SSID length,
  unknown data types, repeated callbacks, bounded drain budget and parser
  failure after transport cleanup. These are software fixtures, not captures
  from the module's 144-byte payload.
- Firmware builds passed: `rt_spark_wifi_poc` and
  `rt_spark_wifi_poc_slow` each used 36,976 B RAM / 22,960 B flash;
  `rt_spark_wifi_scan` used 36,976 B RAM / 24,060 B flash; release `rt_spark`
  used 36,508 B RAM / 32,468 B flash. No project-source warnings appeared in
  these build outputs. The scan binary remains unflashed.

The next controlled hardware run must compare the logged phase-4 sequence with
the expected sequence and capture only bounded numeric parser metadata. It
should establish whether the received packet is a callback (`type=6`), whether
outer length is 136, which event ID and nested length were received, whether
the known scan-info prefix and SSID length validate, and whether additional
packets remain pending after SCAN_DONE. Do not infer scan success from
nonzero bytes or this build. At this diagnostic checkpoint,
`rt_spark_wifi_scan` had not yet been tested on the board; the later hardware
scan result below supersedes that status. At that diagnostic checkpoint JOIN
remained disabled and association/networking was unverified.

## Session 04: read-only station scan verified on hardware

The user reports the first successful scan using `rt_spark_wifi_scan` at SPI2
/128 (328125 Hz). Results:

- INIT command 0: OK; GET_SN command 4: OK (32 bytes); GET_VSR command 5: OK
  (24 bytes); SET_MODE acknowledged.
- Scan callback data type 6, event ID 9, value length 124 bytes. The known
  `rt_wlan_info` prefix is 60 bytes; the remaining 64 bytes are opaque and
  ignored.
- The transport RX length was 144 bytes and outer `data_len` was 136 bytes.
  The phase-4 sequence matched the expected exchange sequence.
- Scan completed with `aps=9`, `overflow=0`, `unknown=0`; final state was
  `STATION`, error `OK`. JOIN was not attempted.

This hardware result follows the earlier `BAD_PACKET` report documented above.
That report's exact inner rejection was not established from its header-only
evidence; the later diagnostics preserve parser reasons, validate the packet
envelope and 60-byte known prefix, and ignore the opaque extension. No SSID,
BSSID, device identifier, credentials or raw payload are recorded here.
`IDENTIFIED` plus a successful read-only scan does not establish JOIN,
association, DHCP, TCP, TLS or backend connectivity.

### Planned JOIN association test

After separate approval, prepare a dedicated opt-in JOIN environment using the
existing explicit 92-byte encoder. Add an ignored local credential file and a
tracked placeholder/example only; verify ignore behavior before creating any
local secrets. Limit input to a known 2.4 GHz WPA2-PSK network and the
encoder's supported 8–31 printable ASCII password form. Never print
credentials, serial numbers, MAC addresses or raw response data.

Preserve the verified scan callback parser. Submit JOIN once with bounded
timeouts; report its command acknowledgement separately from association.
Accept `CONNECTED` only after a validated CONNECT callback; parse
CONNECT_FAIL and DISCONNECT safely, treat unknown/malformed callbacks as
non-success, and use a bounded association timeout without automatic retry
loops. The hardware test stops at association evidence. Keep DHCP, TCP and
TLS out of scope. Actual JOIN support and callback behavior in the installed
module firmware remain unverified.

### Session 05: opt-in JOIN implementation (software-only)

The one-shot JOIN path and a dedicated `rt_spark_wifi_join` PlatformIO
environment were implemented at this checkpoint. The path retains the verified
SPI2 /128 identification and station-scan sequence. No JOIN was sent to the
physical module during that implementation work; later JOIN and association
hardware observations are recorded below and in the latest status at the top.

Credentials are supplied only through the ignored local
`include/wifi_credentials.h`; `include/wifi_credentials.example.h` is a
placeholder template. `.gitignore` covers the local file, and its ignore rule
was checked before any temporary compile-test config was created. Define
`RW007_TARGET_SSID`, `RW007_TARGET_PASSWORD` and set `RW007_JOIN_ENABLE` to 1
in the local file. The implementation accepts 8–31 printable ASCII password
bytes because the ABI password field is 32 bytes and reserves a NUL byte.
Never commit the local file. The password is present in the firmware image and
RAM while JOIN is attempted, so only use a test network whose credentials are
appropriate for this prototype.

Before sending JOIN, the firmware requires scan completion without overflow,
an exact unique SSID match, WPA2 AES PSK security, channel 1–14, and a valid
unicast BSSID. The scanned band remains available for diagnostics but is not
an eligibility gate: the pinned upstream `wlan_join()` explicitly sets the
outgoing band to 2.4 GHz (value 1). The explicit serializer validates the
copied BSSID and emits the 92-byte ABI candidate. There is one JOIN attempt per
boot. A successful command response
is logged as `ASSOCIATING`; only a validated CONNECT event with remote result
zero and an empty value transitions to `ASSOCIATED`. CONNECT_FAIL, DISCONNECT,
malformed packets and a 15-second association timeout are handled separately.
There is no automatic reconnect. Valid station Ethernet envelopes are
bounds-checked, counted and discarded. DHCP, TCP, TLS and backend traffic are
not implemented.

Software verification: the complete native suite passed **88/88**. All five
firmware builds passed:

| Environment | RAM | Flash |
|---|---:|---:|
| `rt_spark_wifi_join` | 37,820 B | 25,192 B |
| `rt_spark_wifi_poc` | 37,816 B | 23,460 B |
| `rt_spark_wifi_poc_slow` | 37,816 B | 23,460 B |
| `rt_spark_wifi_scan` | 37,816 B | 24,668 B |
| `rt_spark` | 36,508 B | 32,468 B |

The JOIN environment's final build had no local credential file, so it followed
the safe skip-JOIN path. A separate compile-path check with synthetic dummy
values also built successfully; that temporary ignored file was removed. A
clean JOIN build emitted unused-parameter warnings in the cached STM32Cube HAL
flash-extension source only; no project-source warnings were observed. No
firmware upload, commit or push was done. These are build sizes, not measured
hardware memory use.

Next hardware check, after review: create the ignored local config for a
known 2.4 GHz WPA2-PSK test AP, build `rt_spark_wifi_join`, flash it manually,
and inspect USART1 at the configured monitor rate. Confirm the JOIN ACK is
reported only as `ASSOCIATING`, then look for a validated CONNECT callback and
`ASSOCIATED`; record failure/timeout distinctly. Do not log credentials, SSID,
BSSID, serial number, MAC or raw response data. JOIN and callback compatibility
with the installed firmware remain unverified, and scan success does not prove
association or network connectivity.

### Session 05 follow-up: `UNSUPPORTED_BAND` diagnosis

The latest user hardware run reported: scan completed with 8 APs,
`overflow=0`, `unknown=0`; AP selection returned `UNSUPPORTED_BAND`; final
state was `FAULT/BAD_PACKET`; JOIN was not sent. The log did not include the
target record's numeric band, channel or security, so it cannot distinguish a
legitimate 5 GHz record, an RT-Thread UNKNOWN value, another unexpected value,
or a record-field decoding problem.

The selection failure is raised in `Rw_SelectAccessPoint` when the unique exact
SSID match has `band != 1`. The parser validates the callback envelope and
declared value length, requires the complete 60-byte known `rt_wlan_info`
prefix, and reads security as little-endian uint32 at offset 0, band as
little-endian uint32 at offset 4, and channel as little-endian int16 at offset
12. The ARM layout assertions match the documented ABI offsets. The pinned
RW007 driver passes the scan value as an `rt_wlan_info` prefix to the WLAN scan
callback without translating its fields. RT-Thread v4.0.3 band values are
5 GHz `0`, 2.4 GHz `1`, and UNKNOWN `0x7fffffff`.

No parsing defect or valid reason to accept another band was established, so
validation remains unchanged. The join diagnostic now reports the reason,
match count, numeric band, channel and security for a unique SSID match. If
there is no unique match, numeric fields print `NA`. It never logs SSID, BSSID,
password, serial/MAC identifiers or packet data. Expected line shape:

```text
RW007 JOIN AP sel=UNSUPPORTED_BAND n=1 sec=0x<8 hex digits> band=<decimal>/0x<8 hex digits> le=<b0>:<b1>:<b2>:<b3> rate=<decimal> ch=<signed>/0x<4 hex digits> rssi=<signed>
```

The new native tests cover raw little-endian band bytes for 5 GHz, 2.4 GHz and
UNKNOWN; selector acceptance/rejection for those values; and privacy of the
formatted diagnostic. Complete native suite: **91/91 passed**. All five
firmware builds passed: `rt_spark_wifi_join` 37,820 B RAM / 26,812 B flash;
`rt_spark_wifi_poc` and `rt_spark_wifi_poc_slow` 37,816 B RAM / 23,460 B each;
`rt_spark_wifi_scan` 37,816 B RAM / 24,668 B; and `rt_spark` 36,508 B RAM /
32,468 B flash. `git diff --check` passed. No firmware was flashed, and no
JOIN attempt or association is claimed.

Next hardware step: run the diagnostic JOIN image once with the local test
configuration and inspect the numeric band/channel/security line. If band is
`0`, the scan record says 5 GHz; if `2147483647`, it says UNKNOWN. Keep both
cases rejected pending a documented supported policy. Any other value should
be compared with the module callback behavior without logging SSID, BSSID or
raw callback payload.

### Session 05 follow-up: invalid numeric band diagnostic

The newest user-reported hardware scan completed with 7 APs,
`overflow=0`, `unknown=0`, and one target match. The candidate fields were
band `4290693628` (`0xFFBEC9FC`), channel 11 and security `0x00400004`.
Selection returned `UNSUPPORTED_BAND`; final state was `FAULT/BAD_PACKET` and
JOIN was not sent. This is separate from the earlier run that reported the
selection failure without numeric AP fields.

The selector rejects anything other than the documented 2.4 GHz enum value 1.
No source-supported correction was found, so that condition remains unchanged.
The value `0xFFBEC9FC` is not the documented 5 GHz value 0 or UNKNOWN
`0x7FFFFFFF`. In little-endian wire order it is `FC C9 BE FF`; with the
documented record offsets it occupies the 32-bit band field at offset 4. It
does not by itself identify a neighboring field or a combination of fields.
The reported security and channel have plausible values at their own expected
offsets, but channel 11 alone cannot establish band.

The ARM-only ABI mirror now asserts enum sizes/alignment and the historical
RT-Thread v4.0.3 `rt_wlan_info` layout: size 60, alignment 4; security offset
0, band 4, datarate 8, channel 12, RSSI 14, SSID 16, BSSID 50 and hidden 56.
The final byte of `hidden` is offset 56; the 4-byte struct alignment leaves
tail padding at offsets 57–59. The 34-byte SSID member has alignment 1 and its
`val` begins at offset 1. The pinned RW007 `spi_wifi_rw007.c` scan callback
casts the response value to `struct rt_wlan_info` and forwards a fixed-size
`sizeof(struct rt_wlan_info)` prefix without translating the fields. This
supports the candidate layout but does not prove the installed module was
built against this RT-Thread ABI or correctly populated its band member.

The parser checks the callback envelope, declared lengths and full 60-byte
prefix before reading fields. It decodes security, band, datarate, channel and
RSSI from the documented little-endian offsets. It copies the parsed fields
into the bounded callback and scan-summary structures; it retains no pointer
into the receive buffer, so this review found no buffer-lifetime or summary
copy corruption path. A fixed native fixture uses band bytes `FC C9 BE FF`,
distinct datarate bytes, channel 11 and RSSI -42 to independently verify these
offsets and the safe rejection path.

The bounded failure diagnostic now has this form:

```text
RW007 JOIN AP sel=UNSUPPORTED_BAND n=1 sec=0x00400004 band=4290693628/0xFFBEC9FC le=FC:C9:BE:FF rate=<decimal> ch=11/0x000B rssi=<signed>
```

Only numeric metadata is printed. SSID, BSSID, password, device identifiers,
and the full scan record remain private. Datarate and RSSI were not included in
the hardware evidence above; the line exposes them for the next controlled
test so the neighboring field boundaries can be checked. A different band
value should still be rejected unless it matches a source-supported value and
policy.

Verification for this diagnostic update: **92/92 native tests passed**. The
five builds passed: `rt_spark_wifi_join` 37,884 B RAM / 26,928 B flash;
`rt_spark_wifi_poc` and `rt_spark_wifi_poc_slow` 37,880 B RAM / 23,492 B flash
each; `rt_spark_wifi_scan` 37,880 B RAM / 24,700 B flash; `rt_spark` 36,508 B
RAM / 32,468 B flash. The three non-JOIN Wi-Fi builds emitted the project
warning that `join_attempted` is unused; JOIN and release builds emitted no
project-source warnings. No firmware was flashed. `git diff --check` passed;
Git also printed its LF-to-CRLF advisory for several modified working files.

### Session 05 follow-up: fixed-band JOIN eligibility correction

The prior user-provided hardware result remains the newest physical evidence:
7 APs, `overflow=0`, `unknown=0`, one target match, scanned band
`0xFFBEC9FC`, channel 11 and WPA2 security `0x00400004`. The earlier image
rejected that candidate as `UNSUPPORTED_BAND` and did not send JOIN. No new
hardware test has been run for this correction.

Before editing, the RX path was rechecked. The callback parser validates the
outer and nested lengths and the complete 60-byte known record before field
reads. It copies parsed SSID/BSSID and numeric fields to a callback, then the
scan summary copies those values into stable bounded storage. No pointer to the
reused transport RX buffer survives, and no local corruption or invalid read
was found.

The AP selector now keeps the exact unique SSID match, complete/non-overflowed
scan, WPA2 AES PSK security, channel 1–14 and valid-unicast-BSSID requirements,
but does not reject solely on the scanned band field. The field remains in the
selected record and the privacy-safe numeric diagnostic. `Rw_EncodeJoin`
independently rejects zero, all-FF and multicast BSSIDs, copies the six-byte
BSSID from the stable selected record, and serializes band=1 explicitly. This
matches the reviewed upstream `wlan_join()` behavior, which sets JOIN band to
2.4 GHz irrespective of the scan record. The serialized JOIN value remains 92
bytes; the complete command packet is 108 bytes including its 16-byte command
envelope.

The password copy is cleared immediately after encoding, as are the temporary
SSID and selected AP copy. The serialized TX buffer is kept only through the
bounded command exchange, then securely cleared. JOIN remains one attempt per
boot; its acknowledgement transitions only to `ASSOCIATING`. Only a validated
successful CONNECT callback changes the state to `ASSOCIATED`. The existing
bounded wait, watchdog servicing, and early callback handling are unchanged.

Independent native regressions cover the reported unusual band with channel
11/WPA2/one exact match, invalid channels, zero and multiple matches,
unsupported security, zero/all-FF/multicast BSSID, the 92-byte value and
encoded band/BSSID, and acknowledgement without CONNECT. All **93/93 native
tests passed**. All five firmware builds passed:

| Environment | RAM | Flash |
|---|---:|---:|
| `rt_spark_wifi_poc` | 37,880 B | 23,492 B |
| `rt_spark_wifi_poc_slow` | 37,880 B | 23,492 B |
| `rt_spark_wifi_scan` | 37,880 B | 24,700 B |
| `rt_spark_wifi_join` | 37,884 B | 26,992 B |
| `rt_spark` | 36,508 B | 32,468 B |

The three non-JOIN Wi-Fi builds warn that `join_attempted` is unused; the JOIN
and release builds have no project-source warnings. `git diff --check` passed
with only Git's LF-to-CRLF advisory. The ignored credentials file was not
opened or changed, and no upload, commit or push was performed. The unexpected
scanned band and installed firmware's full ABI compatibility remain unknown.

Next hardware step, after review: one controlled test with the local JOIN
configuration explicitly enabled for the known 2.4 GHz WPA2 test AP. Confirm
the AP diagnostic still reports its scanned band, the request is sent with
band=1, ACK logs `ASSOCIATING`, and only a valid CONNECT callback logs
`ASSOCIATED`. No DHCP, TCP or TLS is included.

### Session 05 follow-up: JOIN ACK followed by DISCONNECT

User-provided hardware output after the fixed-band selection correction:
scan completed with `aps=6 overflow=0 unknown=0`; one target AP matched with
security `0x00400004`, channel 6 and RSSI -42. The scan band remained
`0xFFBEC9FC`. JOIN was acknowledged (`submit_seq=681`, `response_seq=682`),
then the firmware reported `ASSOCIATING`, received a DISCONNECT callback, and
ended `DISCONNECTED` / `REMOTE_ERROR`. Association was not established.

The pinned RW007 source forwards station callback event IDs to the RT-Thread
WLAN event handler. The v4.0.3 event mapping defines DISCONNECT as ID 3. For
ordinary station callbacks, the pinned dispatcher passes a null event-data
pointer and does not inspect `resp.result`. The response structure calls that
field a command result, but the callback dispatcher does not define it as a
disconnect reason. The firmware now logs the numeric event ID, result field,
validated value length, and before/after state; it does not label or branch on
the result as a reason. The callback parser still requires an empty value for
CONNECT, CONNECT_FAIL and DISCONNECT. No SSID, BSSID, credentials or payload
bytes are logged. Callback application status and previous/current states are
also included, even for rejected state/order combinations.

Expected diagnostic shape:
`RW007 callback=disconnected event=3 remote_result=<n> value_len=0 apply=OK prev=ASSOCIATING state=DISCONNECTED`.

The supplied ordering is JOIN ACK -> `ASSOCIATING` -> DISCONNECT, so a
pre-acknowledgement callback does not explain this trace. During command
submission, the current code handles callbacks before the ACK while still in
`STATION`; a CONNECT or DISCONNECT in that window is rejected as unexpected.
No event buffering was added because the available reference does not specify
that ordering and the reported failure occurred after the ACK.

JOIN encoding was checked against pinned `wlan_join()`: the value is 92 bytes;
security comes from the selected scan record; outgoing band is explicitly 1;
channel is bounded to 1–14; the selected six-byte BSSID is copied from stable
scan-summary data; SSID is length-delimited; and the password is limited to
8–31 printable bytes with a terminator in the 32-byte password field. The
encoder validates BSSID/security/channel/password bounds and temporary
password and serialized request buffers are cleared after use. A JOIN ACK is
only command acceptance, not association.

The cause remains unknown. Incorrect test-network credentials or AP settings,
installed-module firmware/protocol variation, and module-side association
failure remain possible. The installed firmware version and callback result
semantics have not been established. One controlled hardware run after review
is justified with the numeric callback diagnostic and the same known 2.4 GHz
WPA2 test AP. Keep it to one JOIN attempt; no reconnect, DHCP, TCP or TLS.
The added native regression verifies a nonzero callback result is retained
while DISCONNECT state handling remains unchanged. Full native tests passed
94/94; all five firmware environments built successfully. RAM/flash: PoC and
slow 37,880/23,600 B each; scan 37,880/24,788 B; join 37,884/27,080 B; release
36,508/32,468 B. Three non-JOIN PoC builds retain the existing unused
`join_attempted` warning. `git diff --check` passed. No upload, commit or push.

### Session 05 follow-up: CONNECT/DISCONNECT ordering trace

New user evidence says the JOIN-ACK-then-DISCONNECT result has repeated across
resets, while one earlier run reached `ASSOCIATED`. The phone hotspot showed
one connected client while the board was powered and zero after it was
unplugged. This is suggestive of association at least once, but is not a
consistent firmware-logged verification of the CONNECT callback.

Review found a diagnostic gap: station callbacks were handled synchronously,
but their log lines shared the 12-entry zero-wait UART logger queue. A callback
line could be dropped; the old `dropped` total did not identify callback loss.
The lines also lacked sequence and processing phase. A callback received
during JOIN command submission is processed while state is still `STATION`;
CONNECT/DISCONNECT there is rejected, and `command_packet()` returns before
processing a later ACK. After ACK, the wait loop returns immediately when it
accepts CONNECT; any later queued event is handled by link service. State
transitions and protocol behavior were left unchanged.

The JOIN build now records each validated non-scan connection/unknown callback
in an eight-entry fixed RAM trace before logging it. Each entry records
sequence, phase (`JOIN_SUBMIT`, `JOIN_WAIT`, `LINK_SERVICE`, or `OTHER`), event
ID, validated kind, numeric result, validated value length, accepted/rejected/
ignored decision, parser application status, and before/after state. It holds
no SSID, BSSID, credential, identifier, or packet bytes. If the shared log
queue is full, trace records remain available for later nonblocking replay.
Periodic state output includes `cb_seq`, `cb_trace`, `cb_overflow`, and
`cb_log_drop`; sequence gaps and nonzero drop/overflow counts expose missing
records. Scan AP summary callbacks remain on their existing bounded summary
path and are not included in this connection-event sequence.

Expected examples:

```text
RW007 cb seq=1 phase=JOIN_SUBMIT event=1 kind=connected rr=0 vl=0 decision=REJECTED parse=OK status=UNEXPECTED state=STATION>STATION
RW007 cb seq=2 phase=JOIN_WAIT event=3 kind=disconnected rr=0 vl=0 decision=ACCEPTED parse=OK status=OK state=ASSOCIATING>DISCONNECTED
```

The pinned driver does not define the callback result field as a disconnect
reason; it remains numeric metadata. Native tests now cover sequence/order,
phase, state decisions, privacy-safe formatting, buffer bounds, and fixed-trace
overflow. The complete suite passed **96/96**. All five builds passed:

| Environment | RAM | Flash |
|---|---:|---:|
| `rt_spark_wifi_poc` | 37,880 B | 23,660 B |
| `rt_spark_wifi_poc_slow` | 37,880 B | 23,660 B |
| `rt_spark_wifi_scan` | 37,880 B | 24,852 B |
| `rt_spark_wifi_join` | 38,104 B | 28,000 B |
| `rt_spark` | 36,508 B | 32,468 B |

The non-JOIN PoC, slow and scan builds retain the `join_attempted` unused
warning. `git diff --check` passed with only existing LF/CRLF advisories. No
firmware was flashed; one controlled test after review should capture all
sequence/phase lines and final `cb_*` counters. Keep it to one JOIN attempt.

### Session 05 follow-up: bounded post-DISCONNECT observation

The JOIN diagnostic now observes pending RW007 traffic after a validated
DISCONNECT during association waiting. The window is limited to 5,000 ms and
32 SPI exchanges, uses the existing IRQ notifications, bounded transport,
sequence checks and packet parser, and sends no command or JOIN request. The
application remains `DISCONNECTED` during observation; the existing caller
later changes it to `FAULT`. A later CONNECT is traced as rejected and cannot
promote the state.

Each parsed callback is recorded in phase `POST_DISCONNECT` with sequence,
event ID/kind, numeric result, value length, `parse=OK`, state-application
status and before/after state. Malformed packets are counted and report only
the parse status. The summary includes valid event, malformed packet,
transport-error, exchange, elapsed-time, poll-cap, trace-overflow and log-drop
counts. `NO_ADDITIONAL_CALLBACKS` means no valid callback was observed during
this bounded observation; it does not prove the module disconnected.

Synthetic tests cover delayed CONNECT without state promotion, no callbacks,
malformed packets, wrap-safe timeout, the exchange cap and preserving the
one-JOIN gate. The suite passed **101/101**. All five builds passed: PoC and
slow used 37,880 B RAM / 23,676 B flash each; scan used 37,880 / 24,868 B;
JOIN used 38,112 / 28,864 B; release used 36,508 / 32,468 B. The three
non-JOIN builds retain the unused `join_attempted` warning. This diagnostic
has not been flashed or tested on hardware.

### Session 05 hardware update: five-minute ASSOCIATED state observation

At the time of this report, the user said the previously flashed JOIN diagnostic printed
`RW007 state=ASSOCIATED error=OK` without a state change during five minutes
of continuous serial monitoring. The reported counters were `cb_seq=1`,
`cb_trace=1`, `cb_overflow=0`, and `cb_log_drop=0`. JOIN acknowledgement and
this firmware-reported association state are therefore hardware-observed.

Other hardware attempts ended in `DISCONNECTED` / `REMOTE_ERROR`; the five-
minute observation does not establish repeatable association reliability. The
exact binary running during the successful observation was not archived. The
newer local post-DISCONNECT observer build is built but has not been tested on
hardware and is not known to match the image still on the board. At that time,
DHCP/IP configuration, TCP and TLS remained unverified; the later DHCP/ICMP
result is recorded at the top of this document.

### One-shot ARP TX/RX diagnostic (software-only)

The opt-in `rt_spark_wifi_arp_diag` PlatformIO environment extends the existing
slow JOIN diagnostic. All existing environments remain unchanged. It uses the
existing MAC_GET response's first six bytes as the station interface MAC; the
pinned protocol declares an eight-byte MAC value with two padding bytes. The
MAC and packet contents are never logged.

`include/rw007_arp_diag_config.example.h` is the tracked, zero-address
template. Copy it to the ignored `include/rw007_arp_diag_config.h`, then
privately set the configured flag, a reserved local IPv4 address for this
board, and the actual gateway address on that test network. The code does not
guess a gateway. With configuration disabled or invalid, no ARP frame is sent.

#### RW007 flow control used

At pinned commit
[`94df57f`](https://github.com/RT-Thread-packages/rw007/tree/94df57f856bc2e8661022a379aa1c3d6a3bc5149),
the RW007 worker services either a module interrupt or queued master data. A
host receive buffer sets MRDY; queued data sets M2S length to the eight-byte
envelope plus its data. After phase 1 the driver waits for the module IRQ,
checks the phase-4 SRDY flag, clocks the larger of M2S and S2M lengths rounded
to four bytes, and uses `slave_tx_buf` to determine whether more module data
is queued. After a successful transfer it schedules one follow-up empty read.
The protocol header also labels the lower nibble `slave_rx_buf` and defines
four RX pool entries, although the pinned C transfer function does not inspect
that field. Its exact semantics remain a hardware verification risk.

The diagnostic performs a bounded receive-only preflight, drains only
validated pending packets, and checks phase-4 sequence/magic. It does not
require SRDY for this empty-host-payload operation. The subsequent nonempty
ARP transfer is separately gated by SRDY from that transfer's own validated
phase-4 response, before any host payload clocks. `slave_rx_buf` is retained
for diagnostics, but is not a TX gate. It sends at most one station Ethernet
frame per boot. The frame is
an RFC 826 Ethernet/IPv4 ARP request: 42 protocol
bytes, padded to 60 Ethernet bytes for transmit (FCS excluded). It starts the
matching-reply window before TX so an immediate response is not missed. The
receive loop waits on the existing task notification or validated pending
count, services the watchdog, uses the existing bounded `Rw_Exchange`, and
stops after two seconds or 32 total receive exchanges. No JOIN is repeated.

Receive matching deliberately accepts either a 42-byte ARP frame with the
exact 8-byte RW007 envelope, or a valid zero-padded four-byte-rounded envelope.
It does not assume an RX frame must be 60 bytes. Invalid padding, malformed
envelopes, invalid ARP shape and out-of-capacity lengths remain rejected. ARP
has no checksum; the packet is validated by its Ethernet/IPv4 ARP fields,
opcode, source MAC consistency, destination MAC and configured IPv4 tuple.
The Ethernet/IPv4 ARP layout follows [RFC 826](https://www.rfc-editor.org/rfc/rfc826).

The aggregate UART records contain only status, frame/envelope lengths,
EtherType, counters, elapsed time, buffer count and transport errors. They do
not include MAC addresses, IP settings, packet bytes, SSIDs or credentials. A
matching ARP reply shows that the configured address received a Layer-2 reply
from the configured gateway. It does not establish DHCP, routing, TCP, TLS or
backend reachability; no reply is inconclusive if the local address, gateway,
or module Ethernet TX/RX behavior is wrong.

The new native cases cover a fixed RFC 826 request, exact-capacity and bad
configuration behavior, a matching 42-byte reply, accepted rounded zero
padding, malformed padding and ARP data, readiness/sequence checks, one-shot
state, and wrap-safe timeout. The complete native suite passed **138/138**.
All ten firmware environments built; `rt_spark_wifi_arp_diag` used 38,212 B
RAM and 30,916 B flash. This includes the statically allocated 32 KiB
FreeRTOS heap; runtime free heap for the new image remains unmeasured. The
environment is software-built only and has not been flashed or verified on
hardware.

#### TX readiness gate correction

The initial local gate also required `slave_rx_buf > 0`. Review against the
pinned driver showed that this count is not used for host TX admission there;
the driver's documented transfer sizing uses SRDY. The actual nonempty-TX
gate keeps phase-4 magic/sequence validation and requires SRDY, but does not
reject a ready header solely because the RX-buffer count is zero. Tests cover
both SRDY cases and malformed-header rejection. This correction has not been
tested on hardware.

#### Receive-only preflight readiness correction

The reported phase-4 header was valid (`seq=689`, expected sequence 689) but
had SRDY clear, `slave_rx_buf=4`, and `slave_tx_buf=0`. The preflight uses
`tx_length=0`; requiring SRDY there was redundant. The pinned driver's
`wifi_data_transfer()` uses SRDY to decide whether to clock queued master
payload, separately from receiving slave data. Local preflight now validates
the phase-4 header and sequence and drains pending slave data without making a
TX-readiness decision. For the actual ARP exchange, `Rw_Exchange()` still
requires SRDY in that exchange's own validated phase-4 header before calling
the payload transfer. Its existing three-attempt retry reuses the sequence
and retries only before payload clocks, so SRDY=0 cannot send ARP bytes. Native
regressions cover both receive-only acceptance with SRDY=0 and the actual-TX
no-payload behavior when SRDY remains clear. Software-only; hardware behavior
after this correction remains unverified.

### Zero-sender gateway probe (software-only)

The separate opt-in `rt_spark_wifi_arp_zero_probe` environment sends one
RFC 5227-form broadcast ARP Probe after the existing association and validated
station-MAC checks. It uses SPA `0.0.0.0`, zero THA, the privately configured
gateway as TPA, and a 60-byte Ethernet frame; it does not need a reserved board
IPv4 address. The original `rt_spark_wifi_arp_diag` configured-address mode is
unchanged. For the current phone-hotspot test, set only
`RW007_ARP_GATEWAY_IPV4` in ignored `include/rw007_arp_diag_config.h` to the
user-confirmed gateway; the local address can remain zero and
`RW007_ARP_DIAG_CONFIGURED` can remain 0. Do not put Wi-Fi credentials in this
configuration.

The reply matcher requires a valid station-Ethernet envelope and padding,
Ethernet/IPv4 ARP reply fields, a unicast sender MAC consistent between the
Ethernet and ARP headers, sender IP equal to the configured gateway, target
hardware address equal to the station MAC, and target IP `0.0.0.0`. It accepts
an exact 42-byte receive frame or valid zero padding to a four-byte boundary.
It does not require or validate a board IP. The gateway MAC is not known in
advance, so matching its IP is diagnostic evidence, not authenticated gateway
identity.

The probe is claimed once per boot and uses the existing two-second timeout,
32-exchange ceiling, preflight, SPI transport, pending-packet drain and
watchdog servicing. Logs report TX/RX status, frame sizes, counters and
validation outcome only; no address, MAC, credential or payload bytes are
printed. A matching reply would show that this probe obtained an ARP response
through the RW007 station-Ethernet path. No reply is inconclusive because the
hotspot may filter zero-sender probes or the RX path may not deliver the
response. This is a diagnostic probe for the known gateway address, not board
address assignment or normal ARP resolution. DHCP, TCP and TLS remain
unimplemented and unverified.

Native suite: **141/141 passed**. The ten existing firmware environments and
the new probe environment built successfully; `rt_spark_wifi_arp_zero_probe`
used 38,232 B RAM / 33,784 B flash. The probe build remains software-only and
has not been flashed or hardware-tested.
