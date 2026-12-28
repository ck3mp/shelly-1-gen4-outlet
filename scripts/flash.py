#!/usr/bin/env python3
#
# Copyright 2026 ck3mp
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
#
"""
Back up the Shelly firmware and flash this one, over USB:

    python3 scripts/flash.py

Needs esptool 5 (pip install esptool), and a Shelly in flash mode that is NOT
connected to mains. See docs/FLASHING.md for the wiring.

The backup goes to flash_backups/shelly-1-gen4-stock-<MAC>.bin, or -mixed-
instead of -stock- if there is other firmware on it too. Nothing is erased
before you agree to it.
"""

import argparse
import glob
import os
import re
import struct
import subprocess
import sys
import tempfile
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BACKUPS = os.path.join(ROOT, "flash_backups")
DIST = os.path.join(ROOT, "dist")

CHIP = "esp32c6"
FLASH_SIZE = 8 * 1024 * 1024
# Where the two copies of the firmware are, see partitions.csv. The Shelly
# firmware uses the same places.
APP_OFFSETS = (0x20000, 0x400000)
# What the firmwares call themselves.
STOCK_PROJECT = "S1G4"
OUR_PROJECT = "shelly-1-gen4-outlet"

PORT_PATTERNS = (
    "/dev/cu.usbserial*",
    "/dev/cu.SLAB*",
    "/dev/cu.wchusb*",
    "/dev/cu.usbmodem*",
    "/dev/ttyUSB*",
    "/dev/ttyACM*",
)


def ask(question):
    try:
        return input(question).strip().lower()
    except EOFError:
        return "q"  # Nobody there to answer


def step(number, text):
    print(f"\n=== Step {number} of 4: {text}", flush=True)


def find_port():
    ports = sorted({port for pattern in PORT_PATTERNS for port in glob.glob(pattern)})
    if len(ports) != 1:
        found = (
            "Found: " + ", ".join(ports)
            if ports
            else "Found none. Is the adapter connected?"
        )
        sys.exit(f"Choose the serial port with --port. {found}")
    return ports[0]


def check_esptool():
    result = subprocess.run(
        [sys.executable, "-m", "esptool", "version"],
        capture_output=True,
        text=True,
        check=False,
    )
    version = re.search(r"^(\d+)\.", result.stdout, re.MULTILINE)
    if result.returncode != 0 or not version:
        sys.exit(
            f"esptool is not installed for {sys.executable}. Run:\n"
            f"  {sys.executable} -m pip install esptool"
        )
    if int(version.group(1)) < 5:
        sys.exit(
            f"esptool is too old. Run: {sys.executable} -m pip install --upgrade esptool"
        )


class Device:
    def __init__(self, port, baud):
        self.command = [
            sys.executable,
            "-m",
            "esptool",
            "--chip",
            CHIP,
            "--port",
            port,
            "--baud",
            str(baud),
        ]

    # Run esptool until it works. It shows its own progress bar. All of these
    # commands can safely be done again.
    def esptool(self, *args):
        while subprocess.run([*self.command, *args], check=False).returncode != 0:
            self.ask_for_flash_mode(args[0])

    # The same, but returns the output, and only shows it if it fails. Also
    # returns if the output has `stop` in it.
    def esptool_output(self, *args, stop=None):
        while True:
            result = subprocess.run(
                [*self.command, *args],
                text=True,
                check=False,
                stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT,
            )
            if result.returncode == 0 or (stop and stop in result.stdout):
                return result.stdout
            print(result.stdout)
            self.ask_for_flash_mode(args[0])

    @staticmethod
    def ask_for_flash_mode(command):
        print(
            f"\n{command} failed. Put the Shelly in flash mode again: disconnect 3.3 V,\n"
            "bridge GPIO0 to GND, connect 3.3 V."
        )
        if ask("Press Enter to try again, or type q to stop: ") == "q":
            sys.exit("Stopped.")

    def identify(self):
        text = self.esptool_output("flash-id")
        # The full address, with ff:fe in the middle, and not the line BASE MAC.
        mac = re.search(
            r"^MAC:\s+((?:[0-9a-f]{2}:){7}[0-9a-f]{2})\s*$", text, re.MULTILINE
        )
        size = re.search(r"^Detected flash size:\s+(\S+)", text, re.MULTILINE)
        if not mac or not size:
            sys.exit(f"{text}\nNo MAC address or flash size in this.")
        if size.group(1) != "8MB":
            sys.exit(
                f"The flash is {size.group(1)} and not 8MB, so this is not a Shelly 1 Gen4."
            )
        return mac.group(1)

    # What the firmware in both places calls itself: [(name, version), ...]
    def firmwares(self):
        found = []
        with tempfile.TemporaryDirectory() as folder:
            path = os.path.join(folder, "start.bin")
            for offset in APP_OFFSETS:
                self.esptool_output("read-flash", hex(offset), "0x1000", path)
                with open(path, "rb") as f:
                    found.append(firmware_name(f.read()))
        return [firmware for firmware in found if firmware]


# From the description that ESP-IDF puts near the start of every app: a fixed
# number, then after 12 other bytes the version and the name of the project.
APP_DESCRIPTION = struct.Struct("<I12x32s32s")


def firmware_name(data, app_offset=0):
    start = app_offset + 0x20
    if len(data) < start + APP_DESCRIPTION.size:
        return None
    magic, version, project = APP_DESCRIPTION.unpack_from(data, start)
    if magic != 0xABCD5432:
        return None
    return tuple(
        text.split(b"\0")[0].decode("ascii", "replace") for text in (project, version)
    )


def newest_image():
    images = []
    for path in glob.glob(os.path.join(DIST, "*.bin")):
        # Only normal versions, so none with a suffix such as -test.
        match = re.fullmatch(
            OUR_PROJECT + r"-v(\d+)\.(\d+)\.(\d+)\.bin", os.path.basename(path)
        )
        if match:
            images.append((tuple(map(int, match.groups())), path))
    if not images:
        sys.exit(
            "No firmware in dist/. Build it first, see docs/BUILDING.md,\n"
            "or choose a file with --image."
        )
    return max(images)[1]


def check_image(path):
    try:
        with open(path, "rb") as f:
            data = f.read()
    except OSError as err:
        sys.exit(f"Cannot read the firmware: {err}")
    firmware = firmware_name(data, APP_OFFSETS[0])
    if data[:1] != b"\xe9" or not firmware or firmware[0] != OUR_PROJECT:
        sys.exit(
            f"{path} is not a USB image of this firmware. It has to be the .bin from dist/."
        )
    return firmware[1]


def find_backup(mac):
    for name in sorted(os.listdir(BACKUPS)) if os.path.isdir(BACKUPS) else []:
        if name.lower().endswith(f"{mac}.bin"):
            path = os.path.join(BACKUPS, name)
            size = os.path.getsize(path)
            if size != FLASH_SIZE:
                sys.exit(
                    f"The backup {path} has {size} bytes and not {FLASH_SIZE}.\n"
                    "Move it away, to make a new one."
                )
            return path
    return None


def back_up(device, mac, stock):
    path = os.path.join(
        BACKUPS, f"shelly-1-gen4-{'stock' if stock else 'mixed'}-{mac}.bin"
    )
    # Only gets its real name once it is verified. Still ends in .bin, which
    # .gitignore keeps out of the repository.
    unverified = os.path.join(BACKUPS, f"unverified-{mac}.part.bin")
    os.makedirs(BACKUPS, exist_ok=True)

    print(
        "Reading all of the flash. This takes about 15 minutes at 115200 baud.",
        flush=True,
    )
    device.esptool("read-flash", "0x0", "ALL", unverified)
    size = os.path.getsize(unverified)
    if size != FLASH_SIZE:
        sys.exit(f"The backup has {size} bytes and not {FLASH_SIZE}. Run this again.")

    print("\nComparing the backup with the chip. This takes a few seconds.", flush=True)
    text = device.esptool_output(
        "verify-flash", "0x0", unverified, stop="Verification failed"
    )
    # Both that it is the same and that it is all of the flash.
    if "digest matched" not in text or f"({FLASH_SIZE}) bytes" not in text:
        os.remove(unverified)
        sys.exit(
            "The backup is not the same as the chip, so it is deleted. Run this again."
        )
    os.rename(unverified, path)
    print(f"Backup OK, all {size} bytes are the same: {path}")
    if stock:
        print("It is the only way back to the Shelly firmware.")
    print(
        "It holds the keys of this device, which nothing else has. Keep a copy somewhere safe."
    )


def main():
    parser = argparse.ArgumentParser(
        description="Back up the Shelly firmware and flash this one, over USB.",
        epilog="See docs/FLASHING.md for the wiring.",
    )
    parser.add_argument("--port", help="serial port, needed if there is more than one")
    parser.add_argument("--baud", type=int, default=115200, help="default: %(default)s")
    parser.add_argument(
        "--image", help="firmware to flash, default: the newest version in dist/"
    )
    args = parser.parse_args()

    print("Checking esptool and the firmware...", flush=True)
    check_esptool()
    image = args.image or newest_image()
    version = check_image(image)
    port = args.port or find_port()
    print(f"Version to flash: {version}, from {image}\n")

    print(
        "NEVER connect the Shelly to mains while the adapter is connected. It can kill you."
    )
    if (
        ask("Is it out of the wall, with nothing but the adapter connected? [y/N] ")
        != "y"
    ):
        sys.exit("Stopped.")

    start = time.monotonic()
    device = Device(port, args.baud)
    step(1, f"look for the Shelly on {port}")
    mac = device.identify()
    print(f"Found an ESP32-C6, MAC address {mac}")
    mac = mac.replace(":", "")

    print("Reading which firmware is on it...", flush=True)
    firmwares = device.firmwares()
    print(
        "Firmware on it: "
        + (", ".join(f"{name} {number}" for name, number in firmwares) or "none")
    )

    step(2, "back it up")
    backup = find_backup(mac)
    if backup:
        print(f"There is already a backup of it: {backup}")
    elif firmwares:
        stock = all(name == STOCK_PROJECT for name, number in firmwares)
        if not stock:
            # As after an install from the web UI. That leaves the keys of the
            # device where they are, but erasing does not.
            print(
                "This is not only the Shelly firmware, so the backup may not be a way back to that."
            )
        back_up(device, mac, stock)
    else:
        print(
            "There is no firmware on it, and no backup of this device.\n"
            "There is no way back to the Shelly firmware."
        )
        if ask("Type NO BACKUP to go on: ") != "no backup":
            sys.exit("Stopped. Nothing on the device has changed.")

    print(f"\nReady to erase {mac} and flash version {version}.")
    if ask("Type ERASE to go on: ") != "erase":
        sys.exit("Stopped. Nothing on the device has changed.")

    step(3, "erase the flash")
    device.esptool("erase-flash")
    step(4, f"flash version {version}")
    device.esptool("write-flash", "0x0", image)

    minutes, seconds = divmod(int(time.monotonic() - start), 60)
    print(
        f"\nDone in {minutes} min {seconds} s. To start it:\n"
        "  1. Remove the bridge between GPIO0 and GND.\n"
        "  2. Disconnect 3.3 V, wait two seconds, and connect it again.\n"
        "The LED blinks fast: it is ready to pair, see docs/PAIRING.md."
    )


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        sys.exit("\nStopped. If it was erasing or flashing, run this again.")
