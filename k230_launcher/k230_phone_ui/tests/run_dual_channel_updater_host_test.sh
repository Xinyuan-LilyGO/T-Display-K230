#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
SRC_DIR=$(cd "$SCRIPT_DIR/../src" && pwd)
OUTPUT_ROOT=${K230_DUAL_UPDATE_OUTPUT_ROOT:-/mnt/code-server/external/work/plan/apps/dual-channel-updater-222/host-test}
mkdir -p "$OUTPUT_ROOT"

CXX=${CXX:-g++}
"$CXX" -std=c++17 -Wall -Wextra -Werror -Wno-deprecated-declarations \
  -I"$SRC_DIR" \
  "$SRC_DIR/k230_dual_channel_updater.cpp" \
  "$SCRIPT_DIR/dual_channel_updater_host_test.cpp" \
  -lcrypto -o "$OUTPUT_ROOT/dual_channel_updater_host_test"

K230_DUAL_UPDATE_TEST_ROOT="$OUTPUT_ROOT/fixtures" \
  "$OUTPUT_ROOT/dual_channel_updater_host_test" | tee "$OUTPUT_ROOT/result.log"
