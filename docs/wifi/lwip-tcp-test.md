# Opt-in RW007 local TCP client test

## Scope

`rt_spark_wifi_tcp_test` is a one-transaction test layered on the verified
RW007, lwIP, FreeRTOS and DHCP path. It starts only when Wi-Fi is associated,
the lwIP link is applied, and DHCP is `BOUND`. The existing DHCP environment
remains TCP-disabled.

Only lwIP's raw TCP API is enabled for this environment. Netconn, sockets, DNS,
TLS, MQTT, HTTP and cloud services are not enabled. The TCP/IP thread owns all
TCP PCB operations through nonblocking `tcpip_try_callback` calls. TCP
callbacks do not block or log. The existing `wifi-owner` remains the sole
SPI2 owner; outbound Ethernet frames continue through the existing one-frame,
zero-wait queue and normal RW007 SRDY validation.

The client sends the fixed 17-byte line `RTSPARK_TCP_TEST\n`, requires an
exact byte-for-byte echo, waits for peer FIN, and closes the PCB. The response
buffer is statically bounded to the request size; unexpected or oversized
data fails the transaction. RX pbufs are copied, acknowledged and freed on
every accepted path. The sender uses `TCP_WRITE_FLAG_COPY`.

Deadlines are 10 seconds for connect, 5 seconds for send acknowledgement,
10 seconds for the response, and 5 seconds for peer-close/close handling, with
a 30-second overall cap. The test makes one attempt per boot; timeout,
disconnect, queue/resource errors and invalid responses are reported by state
and byte counters. It does not print packet contents, the server IPv4, MAC
addresses or credentials. Existing DHCP logs still report the board's lease.
Once the transaction reaches `COMPLETE` or `FAILED`, the worker emits one
`TCP diag:` line with connect-call/return values, callback counts, netif input
and lwIP timeout-call counts, plus `syn_tx`. The latter is the return code from
the first linkoutput frame queued during or after `tcp_connect`; it can be an
ARP frame if neighbor resolution is needed, and `ERR_OK` means queue acceptance,
not confirmed SPI transmission (`ERR_OK` is logged as `0`). `2147483647` means
no linkoutput result was captured.

## Configure the laptop address

Do not assume the previous DHCP lease or a fixed laptop address. On the laptop,
check the current Wi-Fi interface address locally, for example with
`ipconfig`. Copy the tracked example to the ignored local header:

```powershell
Copy-Item include\rw007_tcp_test_config.example.h include\rw007_tcp_test_config.h
```

Set `RW007_TCP_TEST_SERVER_IPV4` in `include\rw007_tcp_test_config.h` to the
laptop's current Wi-Fi IPv4 address. The ignored header is local-only and must
not be committed. If it is absent or invalid, the firmware fails closed and
does not attempt a TCP connection.

## Start the one-shot echo server

From the repository root, bind the server to the laptop's selected Wi-Fi
interface address. It uses fixed TCP port 5001, accepts one bounded test
request, echoes it, and closes its transmit side:

```powershell
python tools\tcp_echo_server.py --bind <LAPTOP_WIFI_IPV4>
```

Start the server before the board reaches DHCP `BOUND`. The server does not
print the request contents or peer address. Keep it bound to the intended
interface and allow inbound TCP port 5001 only on the appropriate private
network profile if prompted by the laptop firewall.

## Build, upload and monitor

Software validation:

```powershell
python -m platformio test -e native
python -m platformio run -e rt_spark_wifi_dhcp
python -m platformio run -e rt_spark_wifi_tcp_test
git diff --check
```

After setting the local address and starting the server, the user may perform
one controlled hardware test with:

```powershell
python -m platformio run -e rt_spark_wifi_tcp_test -t upload
python -m platformio device monitor --port COM5 --baud 115200
```

The expected completion shape is `state=COMPLETE`, `failure=NONE`,
`tx_bytes=17`, `rx_bytes=17`, and `pcb_owned=0`. A failure state includes a
bounded phase/overall timeout or disconnect reason. FreeRTOS worker/TCP-IP
stack high-water marks and current/minimum heap are logged by the existing
status reporting. The user-reported hardware result is recorded below.

## Hardware verification

The user reports one successful test on the RT-Spark STM32F407:

- RW007 `ASSOCIATED`, lwIP link `UP`, DHCP `BOUND`.
- Board IPv4 `<local IPv4 redacted>`; laptop IPv4 `<local IPv4 redacted>`; TCP port `5001`.
- TCP test `COMPLETE`, failure `NONE`; TX=17 bytes and RX=17 bytes.
- Connected callback count=1, error callback count=0, PCB ownership after
  completion=0.
- Python server reported `TCP echo complete rx_bytes=17 tx_bytes=17`.
- Wireshark confirmed the TCP handshake, data exchange and connection closure.
- The earlier connect timeout was resolved after adding a narrowly scoped
  Windows Firewall inbound rule.

This verifies one bounded echo transaction on the reported network. It does
not verify repeated connects, reconnect after Wi-Fi loss, long-duration
stability, DHCP renewal/reconnect, TLS, or application networking. No runtime
heap or stack measurements for the TCP-enabled image were included in the
reported results.

## CONNECT_TIMEOUT triage (historical)

This diagnosis predates the successful hardware run above. The user reports
that a narrowly scoped Windows Firewall inbound rule resolved the timeout; no
firmware defect was identified.

The configured destination port is 5001 and is passed to `tcp_connect()` in
host byte order. lwIP converts it when constructing the TCP header, so the
local call site shows no port byte-order defect. `tcp_connect()` returning
`ERR_OK` confirms that the connect request was accepted by lwIP; it does not
prove the SYN completed Ethernet/SPI transmission or reached the server.

The TCP-test build uses `NO_SYS=0` and lwIP timers in the FreeRTOS TCP/IP
thread. The application's 10-second `CONNECT_TIMEOUT` is reached through the
TCP poll lifecycle callback, so it indicates that the application timeout
path ran, not that a handshake was attempted successfully. `tx_bytes=0` counts
acknowledged application data and is expected before connection. The
reported `err=0` comes from the application's timeout path and does not mean
lwIP reported a transport error. The
`syn_tx` diagnostic is linkoutput-level and may represent the first frame
after `tcp_connect()` rather than a confirmed on-wire SYN; use the transport
status logs to check whether the SPI transfer was sent or uncertain.

The recommended discriminating test was a Windows packet capture during one
board attempt: run the echo server on the laptop's current Wi-Fi interface,
verify TCP port 5001 is listening, and capture with the Wireshark display
filter `tcp.port == 5001`, alongside the `TCP diag:` and transport status.
The user reports that this test confirmed handshake, data exchange and closure.

- An inbound SYN with no SYN-ACK or RST points to the listener binding or
  Windows firewall path; do not disable the firewall globally.
- An inbound SYN followed by RST suggests no listener at that address/port or
  an active rejection.
- A SYN-ACK leaving Windows but no successful board connection shifts
  attention to the return path or board RX delivery; the `input` count helps
  narrow that path.
- No SYN at the laptop does not alone distinguish a board/RW007 TX issue from
  hotspot routing or client isolation. If transport logs do not show a failed
  transfer, a Windows-hosted-hotspot A/B test is a useful follow-up. Use the
  actual hosted-interface address, not an assumed address from another setup.

The external reference's successful Windows-hosted-hotspot example is useful
as an isolation target, but its `NO_SYS=1` polling design is not applicable to
this project's `NO_SYS=0` FreeRTOS TCP/IP-thread architecture.

## Memory and remaining risks

The DHCP environment built at **57,580 B RAM / 46,268 B Flash**. The TCP test
environment built at **58,476 B RAM / 68,468 B Flash**, an increase of **896 B
RAM / 22,200 B Flash**. The environment retains the 32 KiB FreeRTOS heap, 4 KiB
worker stack and 2 KiB TCP/IP stack. No additional FreeRTOS task or queue is
created. The prior DHCP-bound runtime heap/stack readings are not measurements
of this TCP-enabled image; TCP-image runtime headroom remains unverified.

The one-shot TCP echo was hardware-verified as described above. Future runs
still depend on using the laptop's current interface address, the intended
listener binding and firewall profile. TCP stability/reconnect, DHCP
renewal/reconnect, TLS and all application networking remain unverified.
