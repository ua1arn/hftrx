#!/usr/bin/env python3
"""
tci_lan_test-v2.py - Standalone RFC 6455 WebSocket test client for the TCI v2.1
LwIP server over a local network (stdlib only, no pip dependencies).
Splits coalesced semicolon-delimited TCI commands inside WebSocket text frames
and prints each initialization command as it arrives.
"""

import argparse
import base64
import hashlib
import math
import os
import socket
import struct
import sys
import time

WS_GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"
TCI_DEFAULT_PORT = 50001
TCI_STREAM_HEADER_BYTES = 64


def compute_ws_accept(client_key: str) -> str:
    digest = hashlib.sha1((client_key + WS_GUID).encode("ascii")).digest()
    return base64.b64encode(digest).decode("ascii")


def build_masked_ws_frame(opcode: int, payload: bytes, fin: bool = True) -> bytes:
    first_byte = (0x80 if fin else 0x00) | (opcode & 0x0F)
    length = len(payload)
    header = bytearray([first_byte])
    if length <= 125:
        header.append(0x80 | length)
    elif length <= 65535:
        header.append(0x80 | 126)
        header.extend(struct.pack("!H", length))
    else:
        header.append(0x80 | 127)
        header.extend(struct.pack("!Q", length))

    mask = os.urandom(4)
    header.extend(mask)
    masked_payload = bytes(b ^ mask[i & 3] for i, b in enumerate(payload))
    return bytes(header) + masked_payload


def perform_http_upgrade(sock: socket.socket, host: str, port: int) -> bytes:
    client_key = base64.b64encode(os.urandom(16)).decode("ascii")
    expected_accept = compute_ws_accept(client_key)
    request = (
        f"GET / HTTP/1.1\r\n"
        f"Host: {host}:{port}\r\n"
        f"Upgrade: websocket\r\n"
        f"Connection: Upgrade\r\n"
        f"Sec-WebSocket-Key: {client_key}\r\n"
        f"Sec-WebSocket-Version: 13\r\n\r\n"
    ).encode("ascii")
    sock.sendall(request)

    buf = bytearray()
    while b"\r\n\r\n" not in buf:
        chunk = sock.recv(4096)
        if not chunk:
            raise ConnectionError("Connection closed during HTTP Upgrade")
        buf.extend(chunk)

    hdr_end = buf.index(b"\r\n\r\n") + 4
    header_text = buf[:hdr_end].decode("ascii", errors="replace")
    leftover = bytes(buf[hdr_end:])

    lines = header_text.split("\r\n")
    if "101" not in lines[0]:
        raise RuntimeError(f"Expected HTTP 101 Switching Protocols, got: {lines[0]!r}")

    accept_val = None
    for line in lines[1:]:
        if ":" in line:
            k, v = line.split(":", 1)
            if k.strip().lower() == "sec-websocket-accept":
                accept_val = v.strip()
                break

    if accept_val != expected_accept:
        raise RuntimeError(
            f"Invalid Sec-WebSocket-Accept: got {accept_val!r}, expected {expected_accept!r}"
        )
    print(f"[OK] WebSocket handshake verified (Sec-WebSocket-Accept: {accept_val})")
    return leftover


def split_tci_commands(text: str, carry: str) -> tuple[list[str], str]:
    """Extract complete semicolon-terminated TCI commands from a text chunk."""
    combined = carry + text
    parts = combined.split(";")
    remainder = parts.pop()
    commands = []
    for part in parts:
        cmd = part.strip()
        if cmd:
            commands.append(cmd + ";")
    return commands, remainder


def pushback_socket_reader(sock: socket.socket, leftover: bytes):
    pending = bytearray(leftover)

    def read_bytes(n: int) -> bytes:
        out = bytearray()
        if pending:
            take = min(n, len(pending))
            out.extend(pending[:take])
            del pending[:take]
        while len(out) < n:
            chunk = sock.recv(n - len(out))
            if not chunk:
                raise ConnectionError("Peer closed TCP connection")
            out.extend(chunk)
        return bytes(out)

    def next_frame() -> tuple[int, bytes]:
        b0, b1 = read_bytes(2)
        opcode = b0 & 0x0F
        masked = (b1 & 0x80) != 0
        length = b1 & 0x7F
        if length == 126:
            (length,) = struct.unpack("!H", read_bytes(2))
        elif length == 127:
            (length,) = struct.unpack("!Q", read_bytes(8))
        mask = read_bytes(4) if masked else b""
        payload = read_bytes(length)
        if masked:
            payload = bytes(b ^ mask[i & 3] for i, b in enumerate(payload))
        return opcode, payload

    return next_frame


def build_tci_tx_audio_payload(
    rx: int,
    sample_rate: int = 48000,
    samples_per_ch: int = 512,
    tone_hz: float = 1000.0,
    channels: int = 2,
    seq: int = 0,
) -> bytes:
    """Build 64-byte little-endian TCI stream header + interleaved float32 samples."""
    sample_format = 3  # float32 sample format
    stream_type = 2    # TX audio stream type
    header = struct.pack(
        "<9I7I",
        rx,
        sample_rate,
        sample_format,
        0,  # codec (unused)
        0,  # crc (unused)
        samples_per_ch,
        stream_type,
        channels,
        seq,
        0, 0, 0, 0, 0, 0, 0,
    )
    assert len(header) == TCI_STREAM_HEADER_BYTES

    pcm = bytearray()
    for n in range(samples_per_ch):
        val = 0.25 * math.sin(2.0 * math.pi * tone_hz * (n / sample_rate))
        for _ in range(channels):
            pcm.extend(struct.pack("<f", val))
    return header + bytes(pcm)


def send_in_chunks(sock: socket.socket, raw_frame: bytes, chunk_size: int, delay_s: float = 0.002) -> None:
    """Split a single WebSocket frame across small TCP writes to stress pbuf streaming."""
    for off in range(0, len(raw_frame), chunk_size):
        sock.sendall(raw_frame[off : off + chunk_size])
        if delay_s > 0.0:
            time.sleep(delay_s)


def run_tests(host: str, port: int, rx: int, timeout: float, split_chunk: int) -> None:
    with socket.create_connection((host, port), timeout=timeout) as sock:
        sock.settimeout(timeout)
        leftover = perform_http_upgrade(sock, host, port)
        next_frame = pushback_socket_reader(sock, leftover)

        # 1. Read initial TCI burst (single coalesced frame or multiple frames) until READY;
        init_messages = []
        text_carry = ""
        ready_seen = False
        while not ready_seen:
            opcode, payload = next_frame()
            if opcode in (0x01, 0x00):
                text = payload.decode("ascii", errors="replace")
                cmds, text_carry = split_tci_commands(text, text_carry)
                for msg in cmds:
                    init_messages.append(msg)
                    print(f"     init[{len(init_messages):02d}]: {msg}")
                    if msg.upper() == "READY;":
                        ready_seen = True
                        break
            elif opcode == 0x09:
                sock.sendall(build_masked_ws_frame(0x0A, payload))

        if text_carry.strip():
            print(f"[WARN] Trailing unterminated init text: {text_carry!r}")
        print(f"[OK] Received {len(init_messages)} init commands ending with READY;")

        # 2. Verify WebSocket Ping -> Pong echo
        ping_body = b"tci-ping-check"
        sock.sendall(build_masked_ws_frame(0x09, ping_body))
        op, pong = next_frame()
        if op != 0x0A or pong != ping_body:
            raise RuntimeError(f"Ping/Pong mismatch: opcode={op}, payload={pong!r}")
        print("[OK] WebSocket Ping/Pong verified")

        # 3. Verify all implemented TCI commands and their broadcast echoes
        test_commands = [
            f"VFO:{rx},0,14195000;",
            f"VFO:{rx},1,14205000;",
            f"MODULATION:{rx},USB;",
            f"RX_FILTER_BAND:{rx},300,2700;",
            f"RIT_ENABLE:{rx},true;",
            f"RIT_OFFSET:{rx},-150;",
            f"XIT_ENABLE:{rx},true;",
            f"XIT_OFFSET:{rx},250;",
            f"SPLIT_ENABLE:{rx},true;",
            f"DRIVE:{rx},75;",
            f"TUNE:{rx},true;",
            f"TUNE:{rx},false;",
            f"TRX:{rx},true;",
            f"TRX:{rx},false;",
        ]
        for cmd in test_commands:
            sock.sendall(build_masked_ws_frame(0x01, cmd.encode("ascii")))
            op, reply = next_frame()
            reply_text = reply.decode("ascii", errors="replace")
            reply_cmds, _ = split_tci_commands(reply_text, "")
            if op != 0x01 or reply_cmds != [cmd]:
                raise RuntimeError(f"Command echo mismatch: sent {cmd!r}, got op={op} {reply_text!r}")
            print(f"[OK] Echo verified: {reply_cmds[0]}")

        # 4. Send unknown command (must be ignored without crashing or echoing)
        sock.sendall(build_masked_ws_frame(0x01, b"UNKNOWN_CMD:1,2,3;"))

        # 5. Send binary TX audio frame split across small TCP chunks to exercise pbuf streaming
        tx_payload = build_tci_tx_audio_payload(rx=rx, samples_per_ch=512, seq=1)
        ws_bin = build_masked_ws_frame(0x02, tx_payload)
        send_in_chunks(sock, ws_bin, chunk_size=split_chunk)
        print(
            f"[OK] Sent binary TX audio frame: total={len(tx_payload)} bytes "
            f"(64B header + {len(tx_payload) - 64}B PCM) in {split_chunk}B TCP chunks"
        )

        # Confirm server remains responsive after binary stream and unknown command
        verify_cmd = f"DRIVE:{rx},50;"
        sock.sendall(build_masked_ws_frame(0x01, verify_cmd.encode("ascii")))
        op, reply = next_frame()
        verify_cmds, _ = split_tci_commands(reply.decode("ascii", errors="replace"), "")
        if op != 0x01 or verify_cmds != [verify_cmd]:
            raise RuntimeError(f"Post-stream check failed: op={op}, reply={reply!r}")
        print("[OK] Post-stream command check passed")

        # 6. Clean WebSocket Close handshake (opcode 0x08)
        sock.sendall(build_masked_ws_frame(0x08, struct.pack("!H", 1000)))
        print("[PASS] All TCI LAN tests completed successfully")


def main() -> int:
    parser = argparse.ArgumentParser(description="Test TCI v2.1 LwIP WebSocket server over LAN")
    parser.add_argument("host", help="IP address or hostname of the target board")
    parser.add_argument("--port", type=int, default=TCI_DEFAULT_PORT, help="TCI TCP port (default: 50001)")
    parser.add_argument("--rx", type=int, default=0, choices=[0, 1], help="Receiver index (default: 0)")
    parser.add_argument("--timeout", type=float, default=3.0, help="Socket timeout in seconds")
    parser.add_argument(
        "--chunk-size",
        type=int,
        default=137,
        help="TCP write chunk size for fragmented binary TX frame test (default: 137)",
    )
    args = parser.parse_args()

    try:
        run_tests(args.host, args.port, args.rx, args.timeout, max(1, args.chunk_size))
    except Exception as exc:
        print(f"[FAIL] {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
