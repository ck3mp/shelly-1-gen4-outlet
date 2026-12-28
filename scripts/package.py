#!/usr/bin/env python3
#
# Copyright 2026 AUTOMATOUS.IO
# Modified 2026 by ck3mp.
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
Package a finished build. Run it in the build container, after `idf.py build`:

    python3 scripts/package.py

It writes these files to dist/, for each way onto a device:

  shelly-1-gen4-outlet-vX.Y.Z.bin        first install over USB, at offset 0x0
  shelly-1-gen4-outlet-vX.Y.Z-webui.zip  first install from the Shelly web UI
  shelly-1-gen4-outlet-vX.Y.Z.ota        update through Home Assistant
  shelly-1-gen4-outlet-vX.Y.Z.json       describes the update to Home Assistant

Everything comes from the build. No Shelly binaries are included.
"""

import base64
import datetime
import hashlib
import json
import os
import re
import subprocess
import sys
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, "build")
DIST = os.path.join(ROOT, "dist")
VERSION_HEADER = os.path.join(ROOT, "main", "CHIPProjectConfig.h")

CHIP = "esp32c6"

# The web UI refuses a package whose name and compatible do not match the
# device. These are what the stock firmware of a Shelly 1 Gen4 reports.
SHELLY_APP_CODE = "S1G4"
SHELLY_COMPATIBLE = "S1G4*"
# The stock updater refuses downgrades and only replaces the bootloader if
# min_version is above the one it runs. Kept above any stock version for both.
# The real version is in the app and the file name.
SHELLY_VERSION = "99.0.0"
# Must match partitions.csv.
PT_ADDR = 0x10000
NVS_SIZE = 0xC000
FS_SIZE = 0xE0000


def read(path, mode="r"):
    if not os.path.isfile(path):
        sys.exit(f"{path} not found. Run `idf.py build` first")
    with open(path, mode) as f:
        return f.read()


def find(pattern, path):
    match = re.search(pattern, read(path), re.MULTILINE)
    if not match:
        sys.exit(f"{pattern} not found in {path}")
    return match.group(1)


def make_usb_image(out):
    subprocess.run(
        [
            sys.executable,
            "-m",
            "esptool",
            "--chip",
            CHIP,
            "merge-bin",
            "-o",
            out,
            "@flash_args",
        ],
        cwd=BUILD,
        check=True,
        stdout=subprocess.DEVNULL,
    )


def make_webui_zip(out, app):
    files = {
        "bootloader.bin": read(
            os.path.join(BUILD, "bootloader", "bootloader.bin"), "rb"
        ),
        "partition-table.bin": read(
            os.path.join(BUILD, "partition_table", "partition-table.bin"), "rb"
        ),
        "otadata.bin": read(os.path.join(BUILD, "ota_data_initial.bin"), "rb"),
        "app.bin": app,
        "fs.img": b"\xff"
        * FS_SIZE,  # Required by the updater, not used by this firmware
    }

    def part(name, **extra):
        data = files[name]
        return {
            "src": name,
            "size": len(data),
            "cs_sha256": hashlib.sha256(data).hexdigest(),
            **extra,
            "encrypt": True,
        }

    now = datetime.datetime.now(datetime.UTC)
    manifest = {
        "name": SHELLY_APP_CODE,
        "platform": CHIP,
        "version": SHELLY_VERSION,
        "build_id": now.strftime("%Y%m%d-%H%M%S")
        + "/"
        + os.path.basename(out)[: -len(".zip")],
        "build_timestamp": now.strftime("%Y-%m-%dT%H:%M:%SZ"),
        "parts": {
            "boot": part(
                "bootloader.bin", type="boot", addr=0x0, min_version=SHELLY_VERSION
            ),
            "pt": part("partition-table.bin", type="pt", addr=PT_ADDR),
            "otadata": part("otadata.bin", type="otadata", ptn="otadata"),
            "nvs": {"type": "nvs", "size": NVS_SIZE, "fill": 255, "ptn": "nvs"},
            "app": part("app.bin", type="app", ptn="app_0"),
            "fs": part("fs.img", type="fs", ptn="fs_0", fs_size=FS_SIZE),
        },
        "compatible": SHELLY_COMPATIBLE,
    }
    # Manifest first and not compressed, like the packages of the original
    # project, which are known to install.
    with zipfile.ZipFile(out, "w", zipfile.ZIP_STORED) as z:
        z.writestr("manifest.json", json.dumps(manifest, indent=2))
        for name, data in files.items():
            z.writestr(name, data)


def make_matter_ota(out, app_path, vendor_id, product_id, version, number):
    # Has to run from the Matter SDK: it imports modules next to it.
    tool = os.path.join(
        os.environ.get("ESP_MATTER_PATH", ""),
        "connectedhomeip",
        "connectedhomeip",
        "src",
        "app",
        "ota_image_tool.py",
    )
    if not os.path.isfile(tool):
        sys.exit("ota_image_tool.py not found. Run this in the build container")
    subprocess.run(
        [
            sys.executable,
            tool,
            "create",
            "-v",
            vendor_id,
            "-p",
            product_id,
            "-vn",
            str(number),
            "-vs",
            version,
            "-da",
            "sha256",
            app_path,
            out,
        ],
        check=True,
    )


# How the Python Matter Server finds an update in its updates folder. It looks
# for the .ota file next to this one.
def make_update_json(out, ota, vendor_id, product_id, version, number):
    data = read(ota, "rb")
    update = {
        "vid": int(vendor_id, 16),
        "pid": int(product_id, 16),
        "softwareVersion": number,
        "softwareVersionString": version,
        "otaUrl": "file:///" + os.path.basename(ota),
        "otaChecksum": base64.b64encode(hashlib.sha256(data).digest()).decode(),
        "otaChecksumType": 1,  # SHA-256
        "otaFileSize": len(data),
        "minApplicableSoftwareVersion": 0,
        "maxApplicableSoftwareVersion": number - 1,
        "softwareVersionValid": True,
    }
    with open(out, "w") as f:
        json.dump({"modelVersion": update}, f, indent=2)
        f.write("\n")


def main():
    name = json.loads(read(os.path.join(BUILD, "project_description.json")))[
        "project_name"
    ]
    app_path = os.path.join(BUILD, f"{name}.bin")
    app = read(app_path, "rb")

    version = find(r'DEVICE_SOFTWARE_VERSION_STRING\s+"([^"]+)"', VERSION_HEADER)
    number = int(
        find(r"DEVICE_SOFTWARE_VERSION\s+(0x[0-9a-fA-F]+)", VERSION_HEADER), 16
    )
    sdkconfig = os.path.join(ROOT, "sdkconfig")
    vendor_id = find(r"^CONFIG_DEVICE_VENDOR_ID=(\w+)$", sdkconfig)
    product_id = find(r"^CONFIG_DEVICE_PRODUCT_ID=(\w+)$", sdkconfig)

    # A build from before the version was raised would give an update that says
    # it is newer than it is. The device would install it, report the old
    # version, and Home Assistant would call the update failed. Bytes 48 to 79
    # of the image are the version in its app descriptor.
    built = app[48:80].split(b"\0")[0].decode(errors="replace")
    if built != version:
        sys.exit(
            f"The build is version {built}, the source is {version}. Run `idf.py build` first"
        )

    os.makedirs(DIST, exist_ok=True)
    stem = os.path.join(DIST, f"{name}-v{version}")
    ids = (vendor_id, product_id, version, number)
    print(f"{name} {version} ({number}), vendor {vendor_id}, product {product_id}")
    # In this order: the .json describes the .ota.
    steps = (
        (".bin", lambda path: make_usb_image(path)),
        ("-webui.zip", lambda path: make_webui_zip(path, app)),
        (".ota", lambda path: make_matter_ota(path, app_path, *ids)),
        (".json", lambda path: make_update_json(path, stem + ".ota", *ids)),
    )
    for number_done, (suffix, make) in enumerate(steps, 1):
        path = stem + suffix
        print(
            f"  [{number_done}/{len(steps)}] {os.path.relpath(path, ROOT)}",
            end="  ",
            flush=True,
        )
        make(path)
        digest = hashlib.sha256(read(path, "rb")).hexdigest()[:16]
        print(f"{os.path.getsize(path):,} bytes  sha256 {digest}…")


if __name__ == "__main__":
    main()
