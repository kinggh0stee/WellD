#!/usr/bin/env python3
"""Sign a WellD app image with your Secure Boot key and pack its Zigbee OTA file.

Only for boards with Secure Boot on (off by default since 2026-12-26). CI and
the GitHub Releases publish UNSIGNED images, which a board without Secure Boot
installs as they are. A board with it on refuses them, so sign first:

    python tools/sign_ota.py --key secure_boot_signing_key.pem welld-1.5.0-unsigned.bin

This writes, next to the input:
    welld-1.5.0-signed.bin         the signed app image
    welld-1.5.0.ota.zigbee         the OTA file for Zigbee2MQTT

Run it in an ESP-IDF terminal (it calls `espsecure` from esptool). The OTA
file version comes from the version string inside the image, and the
manufacturer code / image type from components/zigbee/zigbee.c, exactly as
tools/ci_build.sh does.
"""

import argparse
import importlib.util
import pathlib
import re
import struct
import subprocess
import sys

HERE = pathlib.Path(__file__).resolve().parent
ZIGBEE_C = HERE.parent / "components" / "zigbee" / "zigbee.c"
APP_DESC_OFFSET = 32          # esp_image_header_t (24) + first segment header (8)
APP_DESC_MAGIC = 0xABCD5432


def load_packer():
    spec = importlib.util.spec_from_file_location("ota_image_create", HERE / "ota_image_create.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def image_version(image):
    """The app version string from the image's esp_app_desc_t."""
    magic, = struct.unpack_from("<I", image, APP_DESC_OFFSET)
    if magic != APP_DESC_MAGIC:
        sys.exit("not an ESP-IDF app image (no app descriptor at offset 32)")
    raw = image[APP_DESC_OFFSET + 16:APP_DESC_OFFSET + 48]
    return raw.split(b"\0", 1)[0].decode("ascii", "replace")


def file_version(version):
    m = re.match(r"^(\d+)\.(\d+)\.(\d+)", version)
    if not m:
        sys.exit(f"app version {version!r} is not MAJOR.MINOR.PATCH")
    major, minor, patch = (int(x) for x in m.groups())
    if max(major, minor, patch) > 255:
        sys.exit(f"app version {version!r} does not fit the 0xMMmmPP00 OTA file version")
    return (major << 24) | (minor << 16) | (patch << 8)


def ota_ids():
    text = ZIGBEE_C.read_text(encoding="utf-8")
    manuf = re.search(r"#define OTA_MANUFACTURER_CODE\s+(0x[0-9A-Fa-f]+)", text)
    itype = re.search(r"#define OTA_IMAGE_TYPE\s+(0x[0-9A-Fa-f]+)", text)
    if not manuf or not itype:
        sys.exit(f"could not read OTA_MANUFACTURER_CODE / OTA_IMAGE_TYPE from {ZIGBEE_C}")
    return int(manuf.group(1), 16), int(itype.group(1), 16)


def espsecure(*args):
    """Run an espsecure subcommand; esptool 5 spells them with hyphens, 4 with underscores."""
    for name in (args[0], args[0].replace("-", "_")):
        result = subprocess.run([sys.executable, "-m", "espsecure", name, *args[1:]])
        if result.returncode == 0:
            return
    sys.exit(f"espsecure {args[0]} failed (run this in an ESP-IDF terminal)")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--key", required=True, help="Secure Boot V2 signing key (PEM)")
    parser.add_argument("image", help="unsigned app image, e.g. welld-1.5.0-unsigned.bin")
    args = parser.parse_args(argv)

    src = pathlib.Path(args.image)
    unsigned = src.read_bytes()
    version = image_version(unsigned)
    stem = src.name.replace("-unsigned", "")
    stem = stem[:-4] if stem.endswith(".bin") else stem
    signed_path = src.with_name(f"{stem}-signed.bin")
    ota_path = src.with_name(f"{stem}.ota.zigbee")

    espsecure("sign-data", "--version", "2", "--keyfile", args.key,
              "--output", str(signed_path), str(src))
    espsecure("verify-signature", "--version", "2", "--keyfile", args.key, str(signed_path))

    manuf, itype = ota_ids()
    packer = load_packer()
    # header string as the packer's CLI writes it in CI
    ota = packer.build_ota_file(signed_path.read_bytes(), manuf, itype, file_version(version),
                                header_string="WellD")
    ota_path.write_bytes(ota)
    print(f"version {version}: {signed_path.name} and {ota_path.name} "
          f"(manufacturer 0x{manuf:04X}, image type 0x{itype:04X}, file version 0x{file_version(version):08X})")


if __name__ == "__main__":
    main()
