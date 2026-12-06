#!/bin/sh
# Builds FlappyBird.bin, the app for AuroraOS.
#
#   ./build.sh                 uses ../AuroraOS (a clone of TeamAuroraOS/AuroraOS)
#   AURORA_ROOT=/path ./build.sh
#
# Needs devkitARM (arm-none-eabi-gcc on PATH) and Python 3.8+.
# Copy FlappyBird.bin to SD:/Aurora/Apps/C/ on the console's SD card.
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
AURORA="${AURORA_ROOT:-$HERE/../AuroraOS}"

if [ ! -f "$AURORA/sdk/aurcc.py" ]; then
  echo "AuroraOS SDK not found at $AURORA"
  echo "git clone https://github.com/TeamAuroraOS/AuroraOS \"$HERE/../AuroraOS\"  (or set AURORA_ROOT)"
  exit 1
fi
if ! command -v arm-none-eabi-gcc >/dev/null 2>&1; then
  echo "arm-none-eabi-gcc not found on PATH. Install devkitARM: https://devkitpro.org/wiki/Getting_Started"
  echo "(then: export DEVKITPRO=/opt/devkitpro; export PATH=\$DEVKITPRO/devkitARM/bin:\$PATH)"
  exit 1
fi

cd "$HERE"
python3 "$AURORA/sdk/aurcc.py" build src -I "$AURORA/include" -o FlappyBird.bin "$@"
echo
echo "Built $HERE/FlappyBird.bin"
echo "Copy it to SD:/Aurora/Apps/C/FlappyBird.bin and start it from the Home Menu."
