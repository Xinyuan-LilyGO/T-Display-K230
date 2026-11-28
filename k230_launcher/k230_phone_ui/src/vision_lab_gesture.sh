#!/bin/sh

set -eu

APP_DIR="/root/app/k230_phone_ui"
MODEL_DIR="${APP_DIR}/models"
PREVIEW="/tmp/k230_vision_live.rgb565"
STATUS="/tmp/k230_vision_live.status"
PID_FILE="/tmp/k230_vision_live.pid"
WIDTH="${1:-640}"
HEIGHT="${2:-360}"

require_file() {
    if [ ! -f "$1" ]; then
        echo "Required gesture resource missing: $1" >&2
        exit 3
    fi
}

require_file "${MODEL_DIR}/hand_det.kmodel"
require_file "${MODEL_DIR}/handkp_det.kmodel"
if [ ! -x "${APP_DIR}/k230_gesture_recognizer" ]; then
    echo "Gesture recognizer is not installed" >&2
    exit 3
fi
if pidof face_detect.elf >/dev/null 2>&1; then
    echo "Camera is busy. Close other camera features and try again." >&2
    exit 4
fi

if [ -r "${PID_FILE}" ]; then
    old_pid="$(sed -n '1p' "${PID_FILE}" 2>/dev/null || true)"
    case "${old_pid}" in
        ''|*[!0-9]*) old_pid="" ;;
    esac
    if [ -n "${old_pid}" ] && [ "${old_pid}" != "$$" ] &&
       kill -0 "${old_pid}" 2>/dev/null; then
        kill -TERM "${old_pid}" 2>/dev/null || true
        wait_count=0
        while kill -0 "${old_pid}" 2>/dev/null && [ "${wait_count}" -lt 20 ]; do
            sleep 0.1
            wait_count=$((wait_count + 1))
        done
        if kill -0 "${old_pid}" 2>/dev/null; then
            kill -KILL "${old_pid}" 2>/dev/null || true
        fi
    fi
fi

rm -f "${PREVIEW}" "${PREVIEW}.tmp" "${STATUS}" "${STATUS}.tmp"
printf '%s\n' "$$" > "${PID_FILE}.tmp"
mv "${PID_FILE}.tmp" "${PID_FILE}"
exec "${APP_DIR}/k230_gesture_recognizer" \
    --live \
    "${MODEL_DIR}/hand_det.kmodel" \
    "${MODEL_DIR}/handkp_det.kmodel" \
    "${PREVIEW}" "${STATUS}" "${WIDTH}" "${HEIGHT}"
