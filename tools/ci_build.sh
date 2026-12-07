#!/usr/bin/env bash
# Build the firmware and pack build/welld.ota.zigbee. Runs inside the
# espressif/idf:v6.0.1 container from the repository root; shared by the
# Build workflow (every PR / push) and the Release workflow (version tags).
set -eo pipefail
. "$IDF_PATH/export.sh"
idf.py set-target esp32c6

# Guard: CI builds must be unsigned. CONFIG_SECURE_BOOT=y makes the Kconfig
# default of SECURE_BOOT_BUILD_SIGNED_BINARIES flip to "y", which fails the
# build on the gitignored signing key with a cryptic error. sdkconfig.defaults
# pins it to "n"; fail loudly if a local defaults leak (or a stale committed
# sdkconfig) re-enables it. set-target above regenerated sdkconfig from the
# defaults files, so this checks the effective build configuration.
if grep -q '^CONFIG_SECURE_BOOT_BUILD_SIGNED_BINARIES=y' sdkconfig; then
  echo "::error::Effective sdkconfig enables CONFIG_SECURE_BOOT_BUILD_SIGNED_BINARIES. CI builds are intentionally unsigned (the signing key is gitignored). Keep CONFIG_SECURE_BOOT_BUILD_SIGNED_BINARIES=n in sdkconfig.defaults; enable signing only in sdkconfig.defaults.local on the machine holding secure_boot_signing_key.pem."
  exit 1
fi

idf.py build

VER=$(grep -oP 'set\(PROJECT_VER "\K[0-9]+\.[0-9]+\.[0-9]+' CMakeLists.txt)
IFS='.' read -r MAJOR MINOR PATCH <<< "$VER"
FILE_VER=$(printf "0x%02X%02X%02X00" "$MAJOR" "$MINOR" "$PATCH")

# Pack the .zigbee OTA file with the in-repo packer. Manufacturer code and
# image type come from zigbee.c, so the file can never drift from what the
# device accepts.
MANUF=$(grep -oP '#define OTA_MANUFACTURER_CODE\s+\K0x[0-9A-Fa-f]+' components/zigbee/zigbee.c)
ITYPE=$(grep -oP '#define OTA_IMAGE_TYPE\s+\K0x[0-9A-Fa-f]+' components/zigbee/zigbee.c)
if [ -z "$MANUF" ] || [ -z "$ITYPE" ]; then
  echo "::error::Could not read OTA_MANUFACTURER_CODE / OTA_IMAGE_TYPE from components/zigbee/zigbee.c"
  exit 1
fi
python tools/ota_image_create.py \
  --manufacturer-code "$MANUF" \
  --image-type "$ITYPE" \
  --file-version "$FILE_VER" \
  --output build/welld.ota.zigbee \
  build/welld.bin
