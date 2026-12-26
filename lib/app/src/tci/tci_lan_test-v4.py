#!/usr/bin/env python3
"""Standalone LAN test client for the LwIP TCI v2.1 WebSocket server.

Uses only the Python standard library. Verifies RFC 6455 handshake,
coalesced init burst ending with READY;, Ping/Pong, control command echoes,
RX audio streaming (type = 1), IQ streaming (type = 0) with IQ_SAMPLERATE,
and fragmented binary TX audio streaming (type = 2).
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
from typing import List, Tuple

WS_GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"
TCI_HDR_SIZE = 64
TCI_STREAM_IQ = 0
TCI_STREAM_RX_AUDIO = 1
TCI_STREAM_TX_AUDIO = 2
TCI_FMT_FLOAT32 = 3


def compute_ws_accept(client_key: str) -> str:
    raw = (client_key + WS_GUID).encode("ascii")
    return base64.b64encode(hashlib.sha1(raw).digest()).decode("ascii")


def build_masked_ws_frame(opcode: int, payload: bytes) -> bytes:
    """Build a single unfragmented masked client-to-server WebSocket frame."""
    mask = os.urandom(4)
    plen = len(payload)
    header = bytearray()
    header.append(0x80 | (opcode & 0x0F))
    if plen <= 125:
        header.append(0x80 | plen)
    elif plen <= 65535:
        header.append(0x80 | 126)
        header.extend(struct.pack("!H", plen))
    else:
        header.append(0x80 | 127)
        header.extend(struct.pack("!Q", plen))
    header.extend(mask)

    masked = bytes(b ^ mask[i & 3] for i, b in enumerate(payload))
    return bytes(header) + masked


def recv_exact(sock: socket.socket, count: int) -> bytes:
    buf = bytearray()
    while len(buf) < count:
        chunk = sock.recv(count - len(buf))
        if not chunk:
            raise ConnectionError("Peer closed TCP connection unexpectedly")
        buf.extend(chunk)
    return bytes(buf)


def recv_ws_frame(sock: socket.socket) -> Tuple[int, bytes]:
    """Read a single server-to-client WebSocket frame."""
    b0, b1 = recv_exact(sock, 2)
    opcode = b0 & 0x0F
    masked = (b1 & 0x80) != 0
    plen = b1 & 0x7F
    if plen == 126:
        plen = struct.unpack("!H", recv_exact(sock, 2))[0]
    elif plen == 127:
        plen = struct.unpack("!Q", recv_exact(sock, 8))[0]
    mask = recv_exact(sock, 4) if masked else b""
    payload = recv_exact(sock, plen) if plen > 0 else b""
    if masked:
        payload = bytes(b ^ mask[i & 3] for i, b in enumerate(payload))
    return opcode, payload


def split_tci_commands(chunk: str, carry: str) -> Tuple[List[str], str]:
    """Split semicolon-delimited TCI commands across WebSocket frames."""
    data = carry + chunk
    parts = data.split(";")
    complete: List[str] = []
    for item in parts[:-1]:
        cleaned = item.strip()
        if cleaned:
            complete.append(cleaned + ";")
    return complete, parts[-1]


def perform_handshake(sock: socket.socket, host: str, port: int) -> Tuple[str, bytes]:
    key = base64.b64encode(os.urandom(16)).decode("ascii")
    req = (
        f"GET / HTTP/1.1\r\n"
        f"Host: {host}:{port}\r\n"
        f"Upgrade: websocket\r\n"
        f"Connection: Upgrade\r\n"
        f"Sec-WebSocket-Key: {key}\r\n"
        f"Sec-WebSocket-Version: 13\r\n\r\n"
    ).encode("ascii")
    sock.sendall(req)

    buf = bytearray()
    while b"\r\n\r\n" not in buf:
        chunk = sock.recv(1024)
        if not chunk:
            raise ConnectionError("Connection closed during HTTP upgrade")
        buf.extend(chunk)

    sep = buf.index(b"\r\n\r\n") + 4
    header_text = buf[:sep].decode("ascii", errors="replace")
    leftover = bytes(buf[sep:])

    lines = header_text.split("\r\n")
    if not lines or "101" not in lines[0]:
        raise AssertionError(f"Expected HTTP 101, got: {lines[0] if lines else '<empty>'}")

    headers = {}
    for line in lines[1:]:
        if ":" in line:
            k, v = line.split(":", 1)
            headers[k.strip().lower()] = v.strip()

    expected = compute_ws_accept(key)
    got = headers.get("sec-websocket-accept", "")
    if got != expected:
        raise AssertionError(
            f"Sec-WebSocket-Accept mismatch: got '{got}', expected '{expected}'"
        )
    return got, leftover


class TciClient:
    def __init__(self, sock: socket.socket) -> None:
        self.sock = sock
        self.text_carry = ""
        self.text_queue: List[str] = []
        self.active_opcode = 0x01

    def send_text(self, cmd: str) -> None:
        self.sock.sendall(build_masked_ws_frame(0x01, cmd.encode("ascii")))

    def send_binary(self, payload: bytes, chunk_size: int = 0) -> None:
        frame = build_masked_ws_frame(0x02, payload)
        if chunk_size > 0:
            for offset in range(0, len(frame), chunk_size):
                self.sock.sendall(frame[offset : offset + chunk_size])
                time.sleep(0.002)
        else:
            self.sock.sendall(frame)

    def _pump_one_frame(self) -> Tuple[int, bytes]:
        opcode, payload = recv_ws_frame(self.sock)
        if opcode == 0x08:
            raise ConnectionError("Server sent WebSocket Close frame")
        if opcode == 0x09:
            self.sock.sendall(build_masked_ws_frame(0x0A, payload))
            return opcode, payload
        if opcode == 0x00:
            eff_opcode = self.active_opcode
        else:
            eff_opcode = opcode
            if (opcode & 0x08) == 0:
                self.active_opcode = opcode
        if eff_opcode == 0x01:
            text = payload.decode("ascii", errors="replace")
            cmds, self.text_carry = split_tci_commands(text, self.text_carry)
            self.text_queue.extend(cmds)
        return eff_opcode, payload

    def recv_text_cmd(self, deadline: float) -> str:
        while not self.text_queue:
            remaining = deadline - time.monotonic()
            if remaining <= 0.0:
                raise TimeoutError("Timed out waiting for TCI text command")
            self.sock.settimeout(remaining)
            self._pump_one_frame()
        return self.text_queue.pop(0)

    def wait_for_prefix(self, prefix: str, timeout: float = 3.0) -> str:
        deadline = time.monotonic() + timeout
        prefix_upper = prefix.upper()
        while True:
            cmd = self.recv_text_cmd(deadline)
            if cmd.upper().startswith(prefix_upper):
                return cmd

    def recv_binary_stream(self, expected_type: int, timeout: float = 3.0) -> bytes:
        deadline = time.monotonic() + timeout
        while True:
            remaining = deadline - time.monotonic()
            if remaining <= 0.0:
                raise TimeoutError(f"Timed out waiting for binary stream type={expected_type}")
            self.sock.settimeout(remaining)
            opcode, payload = self._pump_one_frame()
            if opcode == 0x02 and len(payload) >= TCI_HDR_SIZE:
                hdr_type = struct.unpack_from("<I", payload, 24)[0]
                if hdr_type == expected_type:
                    return payload


def parse_stream_header(payload: bytes) -> Tuple[Tuple[int, ...], bytes]:
    if len(payload) < TCI_HDR_SIZE:
        raise AssertionError(f"Binary frame shorter than 64B header: {len(payload)}")
    hdr = struct.unpack_from("<16I", payload, 0)
    return hdr, payload[TCI_HDR_SIZE:]


def compute_float32_stats(body: bytes) -> Tuple[float, float]:
    if len(body) % 4 != 0:
        raise AssertionError(f"Payload byte length {len(body)} is not a multiple of 4")
    count = len(body) // 4
    samples = struct.unpack(f"<{count}f", body)
    peak = 0.0
    sq_sum = 0.0
    for s in samples:
        if not math.isfinite(s):
            raise AssertionError(f"Non-finite float32 sample encountered: {s}")
        a = abs(s)
        if a > peak:
            peak = a
        sq_sum += s * s
    rms = math.sqrt(sq_sum / count) if count > 0 else 0.0
    return peak, rms


def build_tx_audio_frame(rx: int, sample_rate: int = 48000, pairs: int = 512) -> bytes:
    """Build a 64B TCI header + stereo float32 1 kHz sine payload."""
    scalar_count = pairs * 2
    hdr = struct.pack(
        "<16I",
        rx,
        sample_rate,
        TCI_FMT_FLOAT32,
        0,
        0,
        scalar_count,
        TCI_STREAM_TX_AUDIO,
        2,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
        0,
    )
    pcm = bytearray()
    for i in range(pairs):
        val = 0.25 * math.sin(2.0 * math.pi * 1000.0 * i / sample_rate)
        pcm.extend(struct.pack("<ff", val, val))
    return hdr + bytes(pcm)


def main() -> int:
    parser = argparse.ArgumentParser(description="Test TCI v2.1 LwIP server over LAN")
    parser.add_argument("host", help="Server IP address or hostname")
    parser.add_argument("--port", type=int, default=50001, help="TCI TCP port (default: 50001)")
    parser.add_argument("--rx", type=int, default=0, help="Receiver index (default: 0)")
    parser.add_argument("--rx-frames", type=int, default=3, help="RX audio frames to check")
    parser.add_argument("--iq-frames", type=int, default=3, help="IQ stream frames to check")
    parser.add_argument("--iq-rate", type=int, default=96000, help="IQ sample rate to test (Hz)")
    parser.add_argument("--min-rms", type=float, default=0.0, help="Minimum expected RMS level")
    parser.add_argument("--chunk-size", type=int, default=137, help="TCP send chunk size for TX test")
    args = parser.parse_args()

    try:
        with socket.create_connection((args.host, args.port), timeout=5.0) as sock:
            sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            accept_val, _leftover = perform_handshake(sock, args.host, args.port)
            print(f"[OK] WebSocket handshake verified (Sec-WebSocket-Accept: {accept_val})")

            client = TciClient(sock)
            deadline = time.monotonic() + 4.0
            init_cmds: List[str] = []
            while True:
                cmd = client.recv_text_cmd(deadline)
                init_cmds.append(cmd)
                print(f"     init[{len(init_cmds):02d}]: {cmd}")
                if cmd.upper() == "READY;":
                    break
            print(f"[OK] Received {len(init_cmds)} init commands ending with READY;")

            # Verify WebSocket Ping/Pong
            ping_data = b"tci-ping"
            sock.sendall(build_masked_ws_frame(0x09, ping_data))
            sock.settimeout(3.0)
            pong_op, pong_payload = recv_ws_frame(sock)
            if pong_op != 0x0A or pong_payload != ping_data:
                raise AssertionError(f"Unexpected Pong: opcode={pong_op}, payload={pong_payload!r}")
            print("[OK] WebSocket Ping/Pong verified")

            # Verify control command echoes
            rx = args.rx
            test_cmds = [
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
            for cmd in test_cmds:
                client.send_text(cmd)
                name = cmd.split(":", 1)[0] + ":"
                echo = client.wait_for_prefix(name, timeout=3.0)
                if echo.upper() != cmd.upper():
                    raise AssertionError(f"Echo mismatch: sent '{cmd}', got '{echo}'")
                print(f"[OK] Echo verified: {echo}")

            # Verify RX audio stream (type = 1)
            client.send_text(f"AUDIO_START:{rx};")
            ack = client.wait_for_prefix("AUDIO_START:", timeout=3.0)
            print(f"[OK] RX audio subscription confirmed: {ack}")

            for idx in range(1, args.rx_frames + 1):
                frame = client.recv_binary_stream(TCI_STREAM_RX_AUDIO, timeout=3.0)
                hdr, body = parse_stream_header(frame)
                h_rx, h_rate, h_fmt, h_codec, h_crc, h_len, h_type, h_ch, h_cnt = hdr[:9]
                if h_rx != rx or h_type != TCI_STREAM_RX_AUDIO or h_fmt != TCI_FMT_FLOAT32:
                    raise AssertionError(f"Unexpected RX audio header: {hdr[:9]}")
                if h_codec != 0 or h_crc != 0 or len(body) != h_len * 4:
                    raise AssertionError(f"Invalid RX audio framing: hdr={hdr[:9]}, body={len(body)}")
                peak, rms = compute_float32_stats(body)
                if rms < args.min_rms:
                    raise AssertionError(f"RX audio RMS {rms:.5f} below threshold {args.min_rms:.5f}")
                print(
                    f"[OK] RX audio[{idx}/{args.rx_frames}]: rx={h_rx} rate={h_rate} "
                    f"fmt={h_fmt} ch={h_ch} len={h_len} seq={h_cnt} "
                    f"peak={peak:.5f} rms={rms:.5f}"
                )

            client.send_text(f"AUDIO_STOP:{rx};")
            stop_ack = client.wait_for_prefix("AUDIO_STOP:", timeout=3.0)
            print(f"[OK] RX audio stream stopped: {stop_ack}")

            # Verify IQ_SAMPLERATE getter and setter
            client.send_text("IQ_SAMPLERATE;")
            rate_get = client.wait_for_prefix("IQ_SAMPLERATE:", timeout=3.0)
            print(f"[OK] IQ_SAMPLERATE query response: {rate_get}")

            set_rate_cmd = f"IQ_SAMPLERATE:{args.iq_rate};"
            client.send_text(set_rate_cmd)
            rate_echo = client.wait_for_prefix("IQ_SAMPLERATE:", timeout=3.0)
            if rate_echo.upper() != set_rate_cmd.upper():
                raise AssertionError(
                    f"IQ_SAMPLERATE mismatch: sent '{set_rate_cmd}', got '{rate_echo}'"
                )
            print(f"[OK] IQ_SAMPLERATE set verified: {rate_echo}")

            # Verify IQ stream (type = 0)
            iq_start_cmd = f"IQ_START:{rx};"
            client.send_text(iq_start_cmd)
            iq_ack = client.wait_for_prefix("IQ_START:", timeout=3.0)
            if iq_ack.upper() != iq_start_cmd.upper():
                raise AssertionError(f"IQ_START mismatch: sent '{iq_start_cmd}', got '{iq_ack}'")
            print(f"[OK] IQ subscription confirmed: {iq_ack}")

            for idx in range(1, args.iq_frames + 1):
                frame = client.recv_binary_stream(TCI_STREAM_IQ, timeout=3.0)
                hdr, body = parse_stream_header(frame)
                h_rx, h_rate, h_fmt, h_codec, h_crc, h_len, h_type, h_ch, h_cnt = hdr[:9]
                if h_rx != rx or h_type != TCI_STREAM_IQ or h_fmt != TCI_FMT_FLOAT32:
                    raise AssertionError(f"Unexpected IQ header: {hdr[:9]}")
                if h_rate != args.iq_rate or h_ch != 2:
                    raise AssertionError(
                        f"Unexpected IQ rate/channels: rate={h_rate} (expected {args.iq_rate}), ch={h_ch}"
                    )
                if h_codec != 0 or h_crc != 0 or len(body) != h_len * 4 or (h_len % 2) != 0:
                    raise AssertionError(f"Invalid IQ framing: hdr={hdr[:9]}, body={len(body)}")
                peak, rms = compute_float32_stats(body)
                if rms < args.min_rms:
                    raise AssertionError(f"IQ RMS {rms:.5f} below threshold {args.min_rms:.5f}")
                print(
                    f"[OK] IQ[{idx}/{args.iq_frames}]: rx={h_rx} rate={h_rate} "
                    f"fmt={h_fmt} ch={h_ch} len={h_len} seq={h_cnt} "
                    f"peak={peak:.5f} rms={rms:.5f}"
                )

            iq_stop_cmd = f"IQ_STOP:{rx};"
            client.send_text(iq_stop_cmd)
            iq_stop_ack = client.wait_for_prefix("IQ_STOP:", timeout=3.0)
            if iq_stop_ack.upper() != iq_stop_cmd.upper():
                raise AssertionError(f"IQ_STOP mismatch: sent '{iq_stop_cmd}', got '{iq_stop_ack}'")
            print(f"[OK] IQ stream stopped: {iq_stop_ack}")

            # Verify fragmented TX audio upload (type = 2)
            tx_payload = build_tx_audio_frame(rx)
            client.send_binary(tx_payload, chunk_size=args.chunk_size)
            print(
                f"[OK] Sent binary TX audio frame: total={len(tx_payload)} bytes "
                f"(64B header + {len(tx_payload) - TCI_HDR_SIZE}B PCM) "
                f"in {args.chunk_size}B TCP chunks"
            )

            # Confirm parser remains synchronized after binary stream
            post_cmd = f"DRIVE:{rx},50;"
            client.send_text(post_cmd)
            post_echo = client.wait_for_prefix("DRIVE:", timeout=3.0)
            if post_echo.upper() != post_cmd.upper():
                raise AssertionError(f"Post-stream echo mismatch: {post_echo}")
            print("[OK] Post-stream command check passed")
            print("[PASS] All TCI LAN tests completed successfully")
            return 0
    except Exception as exc:
        print(f"[FAIL] {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
