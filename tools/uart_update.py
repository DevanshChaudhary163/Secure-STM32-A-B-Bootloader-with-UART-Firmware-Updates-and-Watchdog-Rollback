"""Command-line firmware uploader for the STM32 A/B bootloader.

Usage:
    python uart_update.py COM8 app_2/app_2/Debug/app_2.bin

The board must already be in bootloader mode (hold USER, press RESET).
Every 128-byte chunk is acknowledged by the bootloader (ACK 0x06) before the
next one is sent, so no data can be lost while flash is being programmed.
"""
import argparse
import binascii
import struct
import sys
import time
from pathlib import Path

import serial

BAUD = 115200
CHUNK_SIZE = 128          # must match UPDATE_CHUNK_SIZE in the bootloader
ACK = 0x06
NAK = 0x15
CHUNK_TIMEOUT_S = 10      # erase is done before the first chunk, so this only covers one chunk

FINAL_RESULTS = [
    "UPDATE PASSED",
    "CRC MISMATCH",
    "Update rejected",
    "Metadata update FAILED",
    "UPDATE FAILED",
]


def read_until_any_text(ser, expected_texts, timeout):
    end_time = time.time() + timeout
    received_text = ""

    while time.time() < end_time:
        data = ser.read(ser.in_waiting or 1)

        if data:
            text = data.decode(errors="ignore")
            print(text, end="", flush=True)
            received_text += text

            for expected in expected_texts:
                if expected in received_text:
                    return expected

    return None


def wait_for_ack(ser, timeout=CHUNK_TIMEOUT_S):
    """Returns True on ACK, False on NAK or timeout. Prints any text in between."""
    end_time = time.time() + timeout

    while time.time() < end_time:
        data = ser.read(1)

        if not data:
            continue

        if data[0] == ACK:
            return True

        if data[0] == NAK:
            return False

        print(data.decode(errors="ignore"), end="", flush=True)

    return False


def send_firmware(ser, firmware, progress=None):
    """Sends the image chunk by chunk, waiting for an ACK after each one."""
    total = len(firmware)

    for offset in range(0, total, CHUNK_SIZE):
        ser.write(firmware[offset:offset + CHUNK_SIZE])
        ser.flush()

        if not wait_for_ack(ser):
            print(f"\nERROR: no ACK for the chunk at offset {offset}")
            return False

        if progress:
            progress(min(offset + CHUNK_SIZE, total), total)

    return True


def upload(port, firmware_path, baud=BAUD):
    firmware = Path(firmware_path).read_bytes()
    expected_crc = binascii.crc32(firmware) & 0xFFFFFFFF

    print(f"Firmware: {firmware_path}")
    print(f"File size: {len(firmware)} bytes")
    print(f"Expected CRC32: 0x{expected_crc:08X}")
    print(f"Opening {port} at {baud} baud...")

    with serial.Serial(port, baud, timeout=0.2) as ser:
        time.sleep(1)
        ser.reset_input_buffer()

        print("\nSending command: update")
        ser.write(b"update\r")
        ser.flush()

        step = read_until_any_text(ser, ["Send file size as 4 bytes"] + FINAL_RESULTS, timeout=5)
        if step != "Send file size as 4 bytes":
            print("\nERROR: bootloader did not ask for the file size")
            return False

        ser.write(struct.pack("<I", len(firmware)))
        ser.flush()

        step = read_until_any_text(ser, ["Send expected CRC32 as 4 bytes"] + FINAL_RESULTS, timeout=5)
        if step != "Send expected CRC32 as 4 bytes":
            print("\nERROR: bootloader did not ask for the CRC32")
            return False

        ser.write(struct.pack("<I", expected_crc))
        ser.flush()

        # Sector erase of 128 KB takes 1-2 s.
        step = read_until_any_text(ser, ["Receiving and writing firmware"] + FINAL_RESULTS, timeout=30)
        if step != "Receiving and writing firmware":
            print("\nERROR: bootloader did not become ready to receive firmware")
            return False

        print("\nSending firmware...")

        def progress(done, total):
            if done == total or done % 8192 == 0:
                print(f"\n[host] {done}/{total} bytes acknowledged", flush=True)

        if not send_firmware(ser, firmware, progress):
            read_until_any_text(ser, FINAL_RESULTS, timeout=3)
            return False

        result = read_until_any_text(ser, FINAL_RESULTS, timeout=30)

    if result == "UPDATE PASSED":
        print("\nFirmware upload completed successfully. Reset the board to start the new image.")
        return True

    print(f"\nERROR: {result or 'no final response from the bootloader'}")
    return False


def main():
    parser = argparse.ArgumentParser(description="Upload firmware to the STM32 A/B bootloader")
    parser.add_argument("port", help="serial port, e.g. COM8 or /dev/ttyACM0")
    parser.add_argument("firmware", help="path to the .bin built for the target slot")
    parser.add_argument("--baud", type=int, default=BAUD)
    args = parser.parse_args()

    if not Path(args.firmware).exists():
        print(f"ERROR: firmware not found: {args.firmware}")
        return 1

    return 0 if upload(args.port, args.firmware, args.baud) else 1


if __name__ == "__main__":
    sys.exit(main())
