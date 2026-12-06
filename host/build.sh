#!/bin/sh
# Builds the PC test harness: the real src/main.c against a small stand-in for
# the AuroraOS SDK (host/shim.c). Screens are arrays, so it runs headless.
#
#   ./build.sh
#   build/harness shots 1 /tmp/fb      screenshots (PPM; ppm2png.py makes PNGs)
#   build/harness bot 1 60000          a bot plays; prints its scores
#   build/harness human 1 60000        ... with a human's reaction time
set -e
cd "$(dirname "$0")"
AURORA="${AURORA_ROOT:-../../AuroraOS}"
mkdir -p build
cc -std=gnu11 -Wall -Wextra -Wno-unused-function -O1 -g \
   -fsanitize=address,undefined -fno-omit-frame-pointer \
   -I "$AURORA/sdk/include" \
   -o build/harness harness.c -lm
echo "built host/build/harness"
