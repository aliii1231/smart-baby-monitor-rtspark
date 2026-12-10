import argparse
import ipaddress
import socket
import sys


PORT = 5001
MAX_MESSAGE_BYTES = 64
EXPECTED_MESSAGE = b"RTSPARK_TCP_TEST\n"
ACCEPT_TIMEOUT_SECONDS = 30
CLIENT_TIMEOUT_SECONDS = 10


def parse_bind_address(value):
    try:
        address = ipaddress.IPv4Address(value)
    except ipaddress.AddressValueError:
        raise argparse.ArgumentTypeError("bind address must be IPv4")
    if address.is_unspecified or address.is_multicast:
        raise argparse.ArgumentTypeError("bind address must be a local unicast IPv4")
    return str(address)


def serve(bind_address):
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as listener:
        listener.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        listener.settimeout(ACCEPT_TIMEOUT_SECONDS)
        listener.bind((bind_address, PORT))
        listener.listen(1)
        print("TCP echo server ready port={} timeout={}s".format(
            PORT, ACCEPT_TIMEOUT_SECONDS
        ), flush=True)

        with listener.accept()[0] as client:
            client.settimeout(CLIENT_TIMEOUT_SECONDS)
            received = bytearray()
            while len(received) <= MAX_MESSAGE_BYTES:
                chunk = client.recv(MAX_MESSAGE_BYTES + 1 - len(received))
                if not chunk:
                    break
                received.extend(chunk)
                if b"\n" in received:
                    break

            if bytes(received) != EXPECTED_MESSAGE:
                print("TCP echo rejected invalid or oversized request", flush=True)
                return 1

            client.sendall(received)
            client.shutdown(socket.SHUT_WR)
            print("TCP echo complete rx_bytes={} tx_bytes={}".format(
                len(received), len(received)
            ), flush=True)
            return 0


def main():
    parser = argparse.ArgumentParser(
        description="One-connection, bounded RW007 TCP test echo server"
    )
    parser.add_argument(
        "--bind",
        required=True,
        type=parse_bind_address,
        help="laptop Wi-Fi interface IPv4 address (not 0.0.0.0)",
    )
    args = parser.parse_args()

    try:
        return serve(args.bind)
    except (OSError, socket.timeout) as error:
        print("TCP echo server failed: {}".format(type(error).__name__), file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
