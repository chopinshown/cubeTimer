"""Build Cube Timer update packages and upload them over TCP or HTTP."""
import argparse
import http.client
import os
from pathlib import Path
import socket
import struct

from cryptography.hazmat.primitives.ciphers.aead import AESGCM

ROOT = Path(__file__).resolve().parents[1]
KEY = ROOT / "main" / "ota.key"
CHUNK = 2048
MAX_SIZE = 0x1B0000


def init_key():
    if not KEY.exists():
        with os.fdopen(os.open(KEY, os.O_CREAT | os.O_EXCL | os.O_WRONLY, 0o600), "wb") as file:
            file.write(os.urandom(32))
    if KEY.stat().st_size != 32:
        raise ValueError("Invalid ota.key length")


def package(binary, output, four_pads):
    data = binary.read_bytes()
    if not 288 <= len(data) <= MAX_SIZE or data[0] != 0xE9 or data[12:14] != b'\x09\x00':
        raise ValueError("Expected an ESP32-S3 application image that fits the OTA slot")
    if data[80:112].split(b'\0')[0] != b'cube_timer':
        raise ValueError("Expected the Cube Timer application")
    cipher = AESGCM(KEY.read_bytes())
    prefix = os.urandom(8)
    header = struct.pack(">4sI8s", b"CTC1" if four_pads else b"CTB1", len(data), prefix)
    result = bytearray(header)
    for offset in range(0, len(data), CHUNK):
        nonce = prefix + struct.pack(">I", offset // CHUNK)
        result.extend(cipher.encrypt(nonce, data[offset:offset + CHUNK], header))
    output.write_bytes(result)
    print(f"Created {output} ({len(result)} bytes)")


def upload(host, path, transport):
    payload = path.read_bytes()
    if transport == 'http':
        connection = http.client.HTTPConnection(host, timeout=90)
        try:
            connection.request("POST", "/api/ota", payload, {"Content-Type": "application/octet-stream"})
            response = connection.getresponse()
            reply = response.read().decode().strip()
            if response.status != 200:
                raise RuntimeError(f"HTTP {response.status} {reply}")
        finally:
            connection.close()
    else:
        with socket.create_connection((host, 3232), timeout=90) as sock:
            sock.sendall(struct.pack(">I", len(payload)) + payload)
            with sock.makefile("rb") as reader:
                reply = reader.readline(256).decode().strip()
    if reply != 'OK':
        raise RuntimeError(reply or "Device disconnected before confirming the update")
    print("Firmware accepted. The timer is restarting.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest='action', required=True)
    commands.add_parser('init-key')
    pack = commands.add_parser('pack')
    pack.add_argument('binary', type=Path)
    pack.add_argument('output', type=Path)
    pack.add_argument('--four-pads', action='store_true')
    send = commands.add_parser('send')
    send.add_argument('host')
    send.add_argument('file', type=Path)
    send.add_argument('--transport', choices=('tcp', 'http'), default='tcp')
    args = parser.parse_args()
    try:
        if args.action == 'init-key':
            init_key()
        elif args.action == 'pack':
            package(args.binary, args.output, args.four_pads)
        else:
            upload(args.host, args.file, args.transport)
    except (OSError, ValueError, RuntimeError, http.client.HTTPException) as err:
        parser.error(str(err))


if __name__ == '__main__':
    main()
