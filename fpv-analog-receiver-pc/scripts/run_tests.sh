#!/usr/bin/env bash
# Linux/macOS verification of the portable core: builds the platform-independent
# code (frame parsing, converters, source selection, settings, DSP, pipeline) with
# the mock backend and runs the unit tests + a headless demo smoke test.
# The Windows modules are built by CI on windows-latest.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD="$ROOT/build/linux"

cmake -S "$ROOT" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release -DFPV_ENABLE_TESTS=ON -DFPV_USE_GTEST=OFF
cmake --build "$BUILD" -j"$(nproc 2>/dev/null || echo 4)"

echo "=== unit tests ==="
"$BUILD/fpv_tests"

echo "=== headless demo smoke test ==="
"$BUILD/bin/fpv-analog-receiver" --list-devices
"$BUILD/bin/fpv-analog-receiver" --demo --headless --frames=60 --no-config
"$BUILD/bin/fpv-analog-receiver" --demo --headless --frames=30 --format=YUY2:720x576@25 --no-config

echo "OK"
