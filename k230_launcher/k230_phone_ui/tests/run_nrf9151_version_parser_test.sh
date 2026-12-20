#!/usr/bin/env bash
set -euo pipefail

TEST_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SRC_DIR="${TEST_DIR}/../src"
TMP_ROOT="${TMPDIR:-/mnt/code-server/tmp}"
mkdir -p "${TMP_ROOT}"
BUILD_DIR="$(mktemp -d "${TMP_ROOT}/nrf9151-version-test.XXXXXX")"
trap 'rm -rf "${BUILD_DIR}"' EXIT

cc -std=c99 -Wall -Wextra -Werror -I"${SRC_DIR}" \
    "${SRC_DIR}/ui_nrf9151_version_parser.c" \
    "${TEST_DIR}/nrf9151_version_parser_test.c" \
    -o "${BUILD_DIR}/nrf9151_version_parser_test"
"${BUILD_DIR}/nrf9151_version_parser_test"
