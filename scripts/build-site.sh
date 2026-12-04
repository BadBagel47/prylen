#!/usr/bin/env bash
# Assemble the GitHub Pages site: install page, vendored browser libraries,
# firmware binaries, ESP Web Tools manifests, OTA manifest and the Waveshare
# factory image. Usage: scripts/build-site.sh <version> <out-dir>
set -euo pipefail
VERSION="$1"
OUT="$2"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
FW="$ROOT/firmware/c6-lcd-1.54/build"
PAGES_URL="https://badbagel47.github.io/prylen"
FACTORY_NAME="ESP32-C6-Touch-LCD-1.54_FactoryOnly_20260529.bin"
FACTORY_URL="https://raw.githubusercontent.com/waveshareteam/ESP32-C6-Touch-LCD-1.54/ac1aee955f29a1c7e7d9ac5feb89ae2462b3a13a/firmware/$FACTORY_NAME"
FACTORY_SHA256="f48d2fc3f05d387af5ac26bfc7fff9dc35b36be4d2acd75392d731a6bcddd0c6"

rm -rf "$OUT"
mkdir -p "$OUT/vendor/esp-web-tools" "$OUT/firmware/c6-lcd-1.54" "$OUT/factory"
cp "$ROOT/web/index.html" "$ROOT/web/app.js" "$ROOT/web/style.css" "$OUT/"
# Temporary listening page for the voice lab (F-055), not linked from the install page
for d in "$ROOT"/web/rostlabb-*/; do [ -d "$d" ] && cp -r "$d" "$OUT/$(basename "$d")"; done
cp -r "$ROOT/web/node_modules/esp-web-tools/dist/web/." "$OUT/vendor/esp-web-tools/"
cp "$ROOT/web/node_modules/esptool-js/bundle.js" "$OUT/vendor/esptool.js"

D="$OUT/firmware/c6-lcd-1.54"
cp "$FW/bootloader/bootloader.bin" "$D/bootloader.bin"
cp "$FW/partition_table/partition-table.bin" "$D/partition-table.bin"
cp "$FW/ota_data_initial.bin" "$D/ota_data_initial.bin"
cp "$FW/prylen.bin" "$D/prylen.bin"

cat > "$OUT/manifest.json" <<JSON
{
  "name": "Prylen",
  "version": "$VERSION",
  "new_install_prompt_erase": true,
  "builds": [
    {
      "chipFamily": "ESP32-C6",
      "parts": [
        { "path": "firmware/c6-lcd-1.54/bootloader.bin", "offset": 0 },
        { "path": "firmware/c6-lcd-1.54/partition-table.bin", "offset": 32768 },
        { "path": "firmware/c6-lcd-1.54/ota_data_initial.bin", "offset": 61440 },
        { "path": "firmware/c6-lcd-1.54/prylen.bin", "offset": 131072 }
      ]
    }
  ]
}
JSON

cat > "$D/ota.json" <<JSON
{ "version": "$VERSION", "url": "$PAGES_URL/firmware/c6-lcd-1.54/prylen.bin" }
JSON

curl -fsSL -o "$OUT/factory/$FACTORY_NAME" "$FACTORY_URL"
echo "$FACTORY_SHA256  $OUT/factory/$FACTORY_NAME" | sha256sum -c -
cat > "$OUT/manifest-factory.json" <<JSON
{
  "name": "Waveshare fabriksprogram",
  "version": "20260529",
  "new_install_prompt_erase": true,
  "builds": [
    { "chipFamily": "ESP32-C6", "parts": [ { "path": "factory/$FACTORY_NAME", "offset": 0 } ] }
  ]
}
JSON
touch "$OUT/.nojekyll"
echo "Site assembled in $OUT (version $VERSION)"
