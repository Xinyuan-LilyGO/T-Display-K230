#!/bin/sh
set -eu
SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
if [ "$#" -gt 0 ]; then
    exec python3 "$SCRIPT_DIR/nrf9151_ui_flow_test.py" "$1"
fi
exec python3 "$SCRIPT_DIR/nrf9151_ui_flow_test.py"
