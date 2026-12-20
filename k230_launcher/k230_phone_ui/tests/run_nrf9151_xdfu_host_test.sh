#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${TMPDIR:-/tmp}/k230-nrf9151-xdfu-host"
mkdir -p "$BUILD_DIR"

${CXX:-g++} -std=c++20 -Wall -Wextra -Werror \
    -I"$ROOT_DIR/src" \
    "$ROOT_DIR/src/k230_nrf9151_xdfu.cpp" \
    "$ROOT_DIR/tests/nrf9151_xdfu_host_test.cpp" \
    -lcrypto -o "$BUILD_DIR/nrf9151_xdfu_host_test"

"$BUILD_DIR/nrf9151_xdfu_host_test"
