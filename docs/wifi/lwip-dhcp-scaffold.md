# Opt-in lwIP DHCP integration

## Scope and status

The `rt_spark_wifi_dhcp` PlatformIO environment is an isolated integration.
It initializes RW007, configures station mode, reads the station MAC without
logging it, starts lwIP's TCP/IP thread and adds an administratively down RW007
netif. When the local ignored credentials header is available, this environment
performs the existing bounded scan/selection/JOIN flow and uses validated
association/disconnect callbacks to update netif link state.

After Wi-Fi association and applied lwIP link-up, DHCP is started in the lwIP
TCP/IP thread. Acquisition is bounded to 30 seconds; lease state and IPv4
address, mask and gateway are logged without credentials or MAC addresses.
Timeout and disconnect stop DHCP and clear the IPv4 configuration. The user
has now reported a hardware run with DHCP `BOUND`, successful ICMP ping, and
measured runtime heap/stack values; details are recorded below. This verifies
one connectivity run only. TCP, TLS, DNS, IPv6 and cloud behavior are not
implemented. Existing Wi-Fi and ARP environments remain isolated from this app.

Build with:

```powershell
python -m platformio run -e rt_spark_wifi_dhcp
python -m platformio test -e native
```

## Version and security decision

The vendored source is upstream lwIP commit
`af676ca4fc19cdd4f2950a0ec3c8c2828ee7ef75`, whose upstream version file reports
`2.2.2-dev` dated 2026-12-04. It is intentionally not the unpatched 2.2.1
release or the older STM32CubeF4 bundled 2.1.2. Relevant fixes present in its
history include IPv4 input length validation (`d5523bbf`), ARP input length
validation (`dc08cf7e`) and DHCP option-chain bounds validation (`73b45e26`).
The source revision and license details are recorded in
[attribution.md](../attribution.md).

The DHCP environment keeps `LWIP_TCP=0`; TCP, IPv6, DNS, raw sockets,
netconn/sockets, TLS and unused applications remain disabled. The vendored
library source selection also includes lwIP's TCP core units for the separate
`rt_spark_wifi_tcp_test` environment, where only the raw TCP API is enabled.
Re-evaluate the exact upstream commit and advisories before changing this pin
or enabling additional protocols.

## Boundaries and ownership

- The existing `Rw_Exchange` implementation remains the RW007 transfer engine;
  its phase/header/SRDY checks and SPI timing are unchanged.
- The new netif has a one-frame TX queue and a single RW007 owner task. TX and
  RX are gated immediately by the requested association state. Actual lwIP
  netif up/down changes are marshalled to the TCP/IP thread with
  `tcpip_callback`; a delayed callback applies the latest requested state.
- TX frames shorter than the Ethernet minimum are zero-padded to 60 bytes.
  The existing RW007 Ethernet codec validates envelope/type/length, rounds SPI
  transfers to four bytes and clears its transfer tail.
- RX dispatch distinguishes station Ethernet frames from RW007 callbacks.
  Validated Ethernet data is copied into bounded lwIP pbuf-pool storage.
  Ownership passes to lwIP only when `tcpip_input` accepts the pbuf; otherwise
  the adapter frees it.
- DHCP start/stop and lease handling run from lwIP core context. Link output
  copies frames to the existing one-frame queue with a zero-wait send; it does
  not perform SPI or wait for the worker. RX uses nonblocking TCP/IP mailbox
  posting and frees pbufs if posting fails. The worker remains the sole SPI2
  owner.
- The acquisition deadline uses one lwIP timeout. With TCP disabled, the
  configured eight-entry timeout pool has three cyclic entries (ARP and the
  two DHCP timers) plus this single acquisition deadline.
- Periodic status reports DHCP state and IPv4 configuration but never logs raw
  frames, credentials or MAC addresses.
- `LWIP_RAND()` uses the STM32F407 hardware RNG through the HAL. The DHCP
  environment enables that HAL module only for its build; initialization and
  generation errors fail closed. The selected HAL polling call has a 2 ms
  timeout; DHCP's random-value request is synchronous but does not access SPI
  or block on a queue. This source is for lwIP's non-cryptographic random
  values, not a claim of cryptographic key generation.

## Static and dynamic memory

The scaffold reserves 8 KiB for lwIP's internal heap and eight 512-byte pbuf
pool buffers. The RW007 netif owns one bounded 1,530-byte TX queue item plus
separate fixed TX/RX frame scratch areas. The FreeRTOS heap remains the existing
32 KiB; the new environment adds a 4 KiB worker stack, a 2 KiB TCP/IP stack,
the bounded TX queue and logging mutex to its dynamic allocations. The custom
`sys_arch` rejects more than one mailbox/semaphore/thread, mailboxes larger
than eight entries and thread stacks larger than 4 KiB.

The integrated DHCP environment measures **57,580 B RAM / 46,268 B Flash**,
versus **36,508 B RAM / 32,468 B Flash** for the existing `rt_spark`
environment (+21,072 B RAM / +13,800 B Flash). The DHCP image uses 43.9% of
the 128 KiB linker RAM region and 4.4% of 1 MiB Flash. The 32 KiB FreeRTOS
heap is statically reserved inside linker RAM; task stacks, the bounded TX
queue, logging mutex and TCP/IP mailbox use that heap. DHCP adds no FreeRTOS
task or queue; its protocol state uses lwIP's configured heap and static pools.

The pre-DHCP board baseline was 23,064 B free/minimum FreeRTOS heap, worker
stack HWM 418 words, and TCP/IP stack HWM 470 words. In the reported DHCP-bound
ping run, free heap was 23,064 B, worker HWM 406 words, and TCP/IP HWM 372
words. These are single-run snapshots, not long-duration or renewal/reconnect
measurements. The configured worker and TCP/IP stacks are 4 KiB and 2 KiB,
respectively.

The new environment retains the project's nominal 8-second IWDG configuration
and logs worker/TCP-IP stack high-water marks, current/minimum FreeRTOS heap and
worker wake-up lateness. A build does not verify hardware behavior; do not
flash without a separate approved test.

The worker remains the sole SPI2 owner. No additional task or queue was added:
Ethernet TX remains on the existing one-frame queue, RW007 callbacks and
received frames are dispatched by the worker, and link-state work is posted to
the lwIP TCP/IP thread. Native tests cover packet classification, association
and disconnect gating, latest-request link synchronization, and existing
transport begin/end cleanup.

## Hardware validation

The DHCP environment logs successful RNG initialization, Wi-Fi association,
applied lwIP link state, DHCP state/address/mask/gateway, and once-per-second
worker/TCP-IP stack high-water marks and current/minimum heap. Stack
high-water values are words; heap values are bytes; worker lateness is
milliseconds.

The user reports the following hardware results for one run:

- Wi-Fi association, Ethernet ARP TX/RX, and lwIP link-up: **PASS**.
- DHCP: **BOUND**, IPv4 `<local IPv4 redacted>`, subnet `255.255.255.0`, gateway
  `<local IPv4 redacted>`.
- ICMP: **4/4 replies**, 0% packet loss; latency **20–1163 ms**.
- Runtime snapshot: free heap **23,064 B**, worker stack HWM **406 words**,
  TCP/IP stack HWM **372 words**.

This confirms the reported DHCP/ICMP path, not long-duration stability or
recovery behavior. For a future repeat, use the reviewed DHCP environment:

```powershell
python -m platformio run -e rt_spark_wifi_dhcp -t upload
python -m platformio device monitor --port COM5 --baud 115200
```

Upload and hardware behavior are not verified by a local build. A DHCP lease
is established only if the log reports `state=BOUND` with a nonzero IPv4
address, mask and gateway. The reported run meets that criterion; the image
was not flashed as part of this documentation task.

## Next milestone requirements

Long-duration stability, DHCP renewal/reconnect and disconnect recovery remain
unverified. The bounded TCP client is available only in the separate opt-in
environment; it has not been hardware-tested. TLS and application networking
are not implemented. Do not infer those behaviors from the single successful
DHCP/ICMP run.
