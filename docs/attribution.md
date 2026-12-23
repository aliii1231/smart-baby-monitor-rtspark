# Third-party references

## Phase 6 ST7789V3 LCD

The LCD command/window handling and FSMC bank-3 configuration in
`src/lcd_st7789.c` are adapted from
[BCA182 Laboratory 4 Activity: Smart Indicator](https://github.com/aliii1231/BCA182-Laboratory4-Activity-smart-indicator-),
Copyright (c) 2026 Ali Tabrani Ismael, MIT License. The upstream project is
MIT-licensed; its notice is retained in the adapted source file. This project
uses only the LCD portions, and selects pins from
[`docs/hardware-facts.md`](hardware-facts.md). The reference's product-specific
screens and its unrelated pin mappings are not included.
The MIT permission and warranty notice is preserved in
[`licenses/ST7789-Lab4-MIT.txt`](../licenses/ST7789-Lab4-MIT.txt).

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

## lwIP and FreeRTOS port

The opt-in DHCP scaffold vendors the upstream lwIP source subset at commit
[`af676ca4fc19cdd4f2950a0ec3c8c2828ee7ef75`](https://github.com/lwip-tcpip/lwip/commit/af676ca4fc19cdd4f2950a0ec3c8c2828ee7ef75),
identified by the upstream tree as `2.2.2-dev` (2026-12-04). The upstream
license is retained in [lib/lwip/COPYING](../lib/lwip/COPYING). The selected
history includes IPv4 and ARP input-length fixes
[`d5523bbf`](https://github.com/lwip-tcpip/lwip/commit/d5523bbf) and
[`dc08cf7e`](https://github.com/lwip-tcpip/lwip/commit/dc08cf7e), plus the
DHCP option-chain bounds fix
[`73b45e26`](https://github.com/lwip-tcpip/lwip/commit/73b45e26). This is a
pinned development snapshot, not an official release tag; the disabled
TCP/IPv6/DNS/TLS and application modules are not included in this build.

`lib/lwip_freertos/sys_arch.c` and `include/arch/sys_arch.h` are based on the
FreeRTOS port from the same upstream lwIP tree. The local port adds fixed
limits for mailbox count/size, semaphore count, thread count and thread stack
size. The lwIP configuration and RW007 netif/frame adapter are project code;
no RT-Thread implementation or API is compiled.

## Phase 6B.6 board audio source candidates

These attributions describe the imported local evaluation sources. They do not
record an individual rights or source-independence approval; those decisions
remain pending until a reviewer records them in
[`batch_sources.json`](../data/ml/board_eval/batch_sources.json).

### Donate-a-Cry

Source: [Donate-a-Cry corpus](https://github.com/gveres/donateacry-corpus),
including its [cleaned and updated data README](https://github.com/gveres/donateacry-corpus/blob/master/donateacry_corpus_cleaned_and_updated_data/README.md).
The corpus README declares the database under the
[Open Database License 1.0 (ODbL)](https://opendatacommons.org/licenses/odbl/1-0/)
and individual contents under the
[Database Contents License 1.0 (DbCL)](https://opendatacommons.org/licenses/dbcl/1-0/).
The cleaned-data README identifies the KTH Speech Technology course project
contributors as Arra’di Nur Rizal, Jonathan Jan, Luise Dürlich and Shifei Chen.
Per the corpus documentation, recordings were user submitted and the source
tags/contents were not independently checked. Individual uploaders are not
identified in the imported metadata. Original source IDs are retained in the
manifest and metadata CSVs; directory and filename tags are described as
unverified rather than treated as verified labels or identity.

The maintainer reports that all 20 Donate-a-Cry license reviews have been
approved based on the documented ODbL/DbCL terms. This records the project's
human review decision; it does not independently establish each uploader's
authority or consent. Before public redistribution or publication, follow
the applicable database attribution/share-alike duties and separate contents
terms. The corpus README also asks users to notify its maintainers when using
the corpus; this request is recorded here for the project owner to consider
before sharing results.

### Mini Speech Commands

Source: Google's [Speech Commands dataset announcement](https://www.research.google/blog/launching-the-speech-commands-dataset/)
and the [TensorFlow simple-audio tutorial](https://www.tensorflow.org/tutorials/audio/simple_audio),
which identifies the downloadable `mini_speech_commands.zip` archive. The
dataset is stated to be available under
[Creative Commons Attribution 4.0 International (CC BY 4.0)](https://creativecommons.org/licenses/by/4.0/).
Credit Google and the Speech Commands contributors; the tutorial/archive
source is TensorFlow. The prepared candidates each concatenate two different
one-second source clips. Their original relative paths, speaker IDs, utterance
IDs and PCM hashes are preserved in the metadata; the prepared audio uses no
repetition or padding. The concatenation and conversion to the project playback
format are changes and should be identified where the audio is shared.

CC BY 4.0 requires appropriate credit, a license link and an indication of
changes; it does not imply endorsement and may not cover separate privacy or
publicity rights. The maintainer reports that all 20 Mini Speech Commands
license reviews have been approved based on the documented terms and
attribution. This approval is separate from label and source-independence
decisions, and does not resolve separate privacy or publicity rights.

### Source-independence evidence boundary

The local source review checks manifest IDs and audio fingerprints against
known practice/board WAVs, including exact one-second windows for short local
references, the capture tracker, and saved fold-4 validation source identifiers.
If `ESC50_ROOT` is supplied to the review command, it
fingerprints only ESC-50 files named for folds 1 through 4; it never enumerates
or opens fold 5. In this checkout the raw ESC-50 dataset root is not configured,
so exact raw training/validation-audio comparison is unavailable. Distinct
dataset IDs, Mini Speech Commands speaker IDs, or Donate-a-Cry app-installation
UUIDs do not by themselves prove that every source is independent of all
external recordings. Independence review therefore remains a human decision
for every candidate, based on the recorded scope and limitations.
