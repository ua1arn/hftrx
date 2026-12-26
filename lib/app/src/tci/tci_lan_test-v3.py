#!/usr/bin/env python3
"""LAN integration test client for the TCI v2.1 LwIP WebSocket server."""

import argparse
import base64
import hashlib
import math
import os
import socket
import struct
import sys
import time
from typing import List, Optional, Tuple

WS_GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"

TCI_STREAM_RX_AUDIO = 1
TCI_STREAM_TX_AUDIO = 2
TCI_AUDIO_SAMPLE_RATE = 48000
TCI_AUDIO_FORMAT_FLOAT32 = 3
TCI_AUDIO_CHANNELS = 2


def compute_ws_accept(client_key: str) -> str:
    raw = (client_key + WS_GUID).encode("ascii")
    return base64.b64encode(hashlib.sha1(raw).digest()).decode("ascii")


def build_masked_frame(opcode: int, payload: bytes) -> bytes:
    header = bytearray()
    header.append(0x80 | (opcode & 0x0F))
    length = len(payload)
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
    masked = bytes(b ^ mask[i & 3] for i, b in enumerate(payload))
    return bytes(header) + masked


def send_in_chunks(sock: socket.socket, data: bytes, chunk_size: int) -> None:
    if chunk_size <= 0:
        sock.sendall(data)
        return
    for offset in range(0, len(data), chunk_size):
        sock.sendall(data[offset : offset + chunk_size])


class WsClient:
    def __init__(self, host: str, port: int, timeout: float) -> None:
        self.sock = socket.create_connection((host, port), timeout=timeout)
        self.sock.settimeout(timeout)
        self.rx_buf = bytearray()
        self.text_carry = ""
        self.active_opcode = 0

    def close(self) -> None:
        try:
            self.sock.sendall(build_masked_frame(0x08, b""))
        except OSError:
            pass
        self.sock.close()

    def _recv_exact(self, count: int) -> bytes:
        while len(self.rx_buf) < count:
            chunk = self.sock.recv(4096)
            if not chunk:
                raise ConnectionError("Server closed TCP connection unexpectedly")
            self.rx_buf.extend(chunk)
        out = bytes(self.rx_buf[:count])
        del self.rx_buf[:count]
        return out

    def handshake(self, host: str, port: int) -> str:
        client_key = base64.b64encode(os.urandom(16)).decode("ascii")
        expected_accept = compute_ws_accept(client_key)
        req = (
            f"GET / HTTP/1.1\r\n"
            f"Host: {host}:{port}\r\n"
            f"Upgrade: websocket\r\n"
            f"Connection: Upgrade\r\n"
            f"Sec-WebSocket-Key: {client_key}\r\n"
            f"Sec-WebSocket-Version: 13\r\n\r\n"
        ).encode("ascii")
        self.sock.sendall(req)

        while b"\r\n\r\n" not in self.rx_buf:
            chunk = self.sock.recv(4096)
            if not chunk:
                raise ConnectionError("Connection closed during HTTP upgrade")
            self.rx_buf.extend(chunk)

        sep_idx = self.rx_buf.index(b"\r\n\r\n") + 4
        raw_hdr = bytes(self.rx_buf[:sep_idx]).decode("latin-1")
        del self.rx_buf[:sep_idx]

        lines = raw_hdr.split("\r\n")
        if not lines or "101" not in lines[0]:
            raise AssertionError(f"Expected HTTP 101 response, got: {lines[0]!r}")

        headers = {}
        for line in lines[1:]:
            if ":" in line:
                k, v = line.split(":", 1)
                headers[k.strip().lower()] = v.strip()

        got_accept = headers.get("sec-websocket-accept", "")
        if got_accept != expected_accept:
            raise AssertionError(
                f"Sec-WebSocket-Accept mismatch: got {got_accept!r}, expected {expected_accept!r}"
            )
        return got_accept

    def recv_frame(self) -> Tuple[int, bytes]:
        b0, b1 = self._recv_exact(2)
        opcode = b0 & 0x0F
        masked = (b1 & 0x80) != 0
        plen = b1 & 0x7F
        if plen == 126:
            (plen,) = struct.unpack("!H", self._recv_exact(2))
        elif plen == 127:
            (plen,) = struct.unpack("!Q", self._recv_exact(8))
        mask = self._recv_exact(4) if masked else b""
        payload = self._recv_exact(plen)
        if masked:
            payload = bytes(b ^ mask[i & 3] for i, b in enumerate(payload))

        # Resolve continuation opcode for fragmented data frames
        if opcode == 0x00:
            opcode = self.active_opcode
        elif (opcode & 0x08) == 0:
            self.active_opcode = opcode
        return opcode, payload

    def split_tci_commands(self, text: str) -> List[str]:
        combined = self.text_carry + text
        parts = combined.split(";")
        self.text_carry = parts.pop()
        cmds: List[str] = []
        for part in parts:
            cleaned = part.strip("\r\n \t")
            if cleaned:
                cmds.append(cleaned + ";")
        return cmds

    def send_text(self, text: str) -> None:
        self.sock.sendall(build_masked_frame(0x01, text.encode("ascii")))


def build_tx_audio_frame(rx: int, frame_pairs: int = 512, seq: int = 0) -> Tuple[bytes, int]:
    sample_count = frame_pairs * TCI_AUDIO_CHANNELS
    pcm = bytearray()
    for i in range(frame_pairs):
        val = 0.25 * math.sin(2.0 * math.pi * 1000.0 * i / float(TCI_AUDIO_SAMPLE_RATE))
        pcm.extend(struct.pack("<ff", val, val))

    hdr = struct.pack(
        "<9I7I",
        rx,
        TCI_AUDIO_SAMPLE_RATE,
        TCI_AUDIO_FORMAT_FLOAT32,
        0,  # codec
        0,  # crc
        sample_count,
        TCI_STREAM_TX_AUDIO,
        TCI_AUDIO_CHANNELS,
        seq,
        0, 0, 0, 0, 0, 0, 0,
    )
    return hdr + bytes(pcm), len(pcm)


def parse_rx_audio_frame(payload: bytes) -> Tuple[Tuple[int, ...], float, float]:
    if len(payload) < 64:
        raise AssertionError(f"Binary frame shorter than 64-byte TCI header: {len(payload)} bytes")
    fields = struct.unpack("<16I", payload[:64])
    pcm = payload[64:]
    if len(pcm) % 4 != 0:
        raise AssertionError(f"Float32 PCM byte length is not a multiple of 4: {len(pcm)}")
    num_floats = len(pcm) // 4
    samples = struct.unpack(f"<{num_floats}f", pcm) if num_floats > 0 else ()
    peak = max((abs(s) for s in samples), default=0.0)
    rms = math.sqrt(sum(s * s for s in samples) / num_floats) if num_floats > 0 else 0.0
    return fields, peak, rms


def main() -> int:
    parser = argparse.ArgumentParser(description="Test TCI v2.1 LwIP WebSocket server over LAN")
    parser.add_argument("host", help="Board IP address or hostname")
    parser.add_argument("--port", type=int, default=50001, help="TCI TCP port (default: 50001)")
    parser.add_argument("--rx", type=int, default=0, help="Receiver index to test (default: 0)")
    parser.add_argument("--timeout", type=float, default=3.0, help="Socket timeout in seconds")
    parser.add_argument("--chunk-size", type=int, default=137, help="TCP write chunk size for TX audio")
    parser.add_argument("--rx-frames", type=int, default=3, help="Number of RX audio frames to verify")
    parser.add_argument("--min-rms", type=float, default=0.0, help="Minimum required RX audio RMS level")
    args = parser.parse_args()

    client: Optional[WsClient] = None
    try:
        client = WsClient(args.host, args.port, args.timeout)
        accept = client.handshake(args.host, args.port)
        print(f"[OK] WebSocket handshake verified (Sec-WebSocket-Accept: {accept})")

        # 1. Read initialization commands up to READY;
        init_msgs: List[str] = []
        ready_seen = False
        while not ready_seen:
            opcode, payload = client.recv_frame()
            if opcode == 0x01:
                for cmd in client.split_tci_commands(payload.decode("ascii", errors="replace")):
                    init_msgs.append(cmd)
                    print(f"     init[{len(init_msgs):02d}]: {cmd}")
                    if cmd.upper() == "READY;":
                        ready_seen = True
                        break
        print(f"[OK] Received {len(init_msgs)} init commands ending with READY;")

        # 2. Ping / Pong check
        ping_payload = b"tci-ping"
        client.sock.sendall(build_masked_frame(0x09, ping_payload))
        while True:
            opcode, payload = client.recv_frame()
            if opcode == 0x0A:
                if payload != ping_payload:
                    raise AssertionError(f"Pong payload mismatch: {payload!r}")
                break
        print("[OK] WebSocket Ping/Pong verified")

        # 3. Verify command echo across supported TCI controls
        rx = args.rx
        commands = [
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
        for cmd in commands:
            client.send_text(cmd)
            matched = False
            while not matched:
                opcode, payload = client.recv_frame()
                if opcode == 0x01:
                    for resp in client.split_tci_commands(payload.decode("ascii", errors="replace")):
                        if resp.upper() == cmd.upper():
                            matched = True
                            break
            print(f"[OK] Echo verified: {cmd}")

        # Unknown command must be silently ignored
        client.send_text("UNKNOWN_CMD:1,2,3;")

        # 4. Subscribe to RX audio stream and verify binary frames (opcode = 0x02)
        start_cmd = f"AUDIO_START:{rx};"
        client.send_text(start_cmd)
        start_ack = False
        rx_verified = 0
        deadline = time.monotonic() + max(args.timeout, 3.0)

        while rx_verified < args.rx_frames:
            if time.monotonic() > deadline:
                raise TimeoutError(
                    f"Timed out waiting for RX audio frames ({rx_verified}/{args.rx_frames} received)"
                )
            opcode, payload = client.recv_frame()
            if opcode == 0x01:
                for resp in client.split_tci_commands(payload.decode("ascii", errors="replace")):
                    if resp.upper() == start_cmd.upper():
                        start_ack = True
                        print(f"[OK] RX audio subscription confirmed: {resp}")
            elif opcode == 0x02:
                fields, peak, rms = parse_rx_audio_frame(payload)
                (
                    hdr_rx,
                    sample_rate,
                    sample_fmt,
                    codec,
                    crc,
                    sample_count,
                    stream_type,
                    channels,
                    pkt_count,
                ) = fields[:9]
                if hdr_rx != rx:
                    raise AssertionError(f"Expected RX {rx}, got {hdr_rx}")
                if stream_type != TCI_STREAM_RX_AUDIO:
                    raise AssertionError(f"Expected stream_type={TCI_STREAM_RX_AUDIO}, got {stream_type}")
                if sample_rate != TCI_AUDIO_SAMPLE_RATE:
                    raise AssertionError(f"Expected sample_rate={TCI_AUDIO_SAMPLE_RATE}, got {sample_rate}")
                if sample_fmt != TCI_AUDIO_FORMAT_FLOAT32:
                    raise AssertionError(f"Expected format={TCI_AUDIO_FORMAT_FLOAT32}, got {sample_fmt}")
                if channels != TCI_AUDIO_CHANNELS:
                    raise AssertionError(f"Expected channels={TCI_AUDIO_CHANNELS}, got {channels}")
                if codec != 0 or crc != 0:
                    raise AssertionError(f"Expected codec=0 and crc=0, got codec={codec}, crc={crc}")
                expected_bytes = sample_count * 4
                got_pcm_bytes = len(payload) - 64
                if got_pcm_bytes != expected_bytes:
                    raise AssertionError(
                        f"PCM byte length mismatch: header length={sample_count} expects "
                        f"{expected_bytes}B, got {got_pcm_bytes}B"
                    )
                if not math.isfinite(peak) or not math.isfinite(rms):
                    raise AssertionError("Non-finite float32 sample detected in RX audio payload")
                if rms < args.min_rms:
                    raise AssertionError(f"RX audio RMS {rms:.6f} is below --min-rms {args.min_rms:.6f}")

                rx_verified += 1
                print(
                    f"[OK] RX audio[{rx_verified}/{args.rx_frames}]: rx={hdr_rx} rate={sample_rate} "
                    f"fmt={sample_fmt} ch={channels} len={sample_count} seq={pkt_count} "
                    f"peak={peak:.5f} rms={rms:.5f}"
                )

        if not start_ack:
            raise AssertionError(f"Did not receive {start_cmd} echo before RX audio frames")

        stop_cmd = f"AUDIO_STOP:{rx};"
        client.send_text(stop_cmd)
        stop_ack = False
        while not stop_ack:
            opcode, payload = client.recv_frame()
            if opcode == 0x01:
                for resp in client.split_tci_commands(payload.decode("ascii", errors="replace")):
                    if resp.upper() == stop_cmd.upper():
                        stop_ack = True
                        break
        print(f"[OK] RX audio stream stopped: {stop_cmd}")

        # 5. Send fragmented binary TX audio frame (client -> server)
        tx_payload, pcm_len = build_tx_audio_frame(rx, frame_pairs=512, seq=1)
        tx_ws_frame = build_masked_frame(0x02, tx_payload)
        send_in_chunks(client.sock, tx_ws_frame, args.chunk_size)
        print(
            f"[OK] Sent binary TX audio frame: total={len(tx_payload)} bytes "
            f"(64B header + {pcm_len}B PCM) in {args.chunk_size}B TCP chunks"
        )

        # Confirm parser stayed synchronized after streaming binary TX audio
        check_cmd = f"DRIVE:{rx},50;"
        client.send_text(check_cmd)
        post_ok = False
        while not post_ok:
            opcode, payload = client.recv_frame()
            if opcode == 0x01:
                for resp in client.split_tci_commands(payload.decode("ascii", errors="replace")):
                    if resp.upper() == check_cmd.upper():
                        post_ok = True
                        break
        print("[OK] Post-stream command check passed")
        print("[PASS] All TCI LAN tests completed successfully")
        return 0
    except Exception as exc:
        print(f"[FAIL] {exc}", file=sys.stderr)
        return 1
    finally:
        if client is not None:
            client.close()


if __name__ == "__main__":
    sys.exit(main())
