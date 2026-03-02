#!/usr/bin/env bash
# run_device_test.sh — Stage 3: build, flash, and verify on-device.
#
# Builds production firmware, flashes it to the connected ESP32-S3,
# waits for it to boot and connect, then runs MQTT-based smoke checks.
#
# Usage:
#   bash test/device/run_device_test.sh [PORT]
#
#   PORT defaults to /dev/ttyACM1 (auto-detected if only one ACM device).
#
# Requirements:
#   pip install paho-mqtt pytest
#   source ~/esp/esp-idf/export.sh  (or set IDF_PATH)

set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"

# ---- Resolve serial port -------------------------------------------------------
if [[ $# -ge 1 ]]; then
    PORT="$1"
else
    # Auto-detect: pick the only /dev/ttyACM* or /dev/ttyUSB* present
    PORTS=(/dev/ttyACM* /dev/ttyUSB*)
    PORTS=("${PORTS[@]/#\/dev\/tty[AU][CS][MB]\*}")   # drop unmatched globs
    PORTS=()
    for p in /dev/ttyACM* /dev/ttyUSB*; do
        [[ -e "$p" ]] && PORTS+=("$p")
    done
    if [[ ${#PORTS[@]} -eq 0 ]]; then
        echo "ERROR: no serial device found. Plug in the board or pass PORT as argument." >&2
        exit 1
    elif [[ ${#PORTS[@]} -gt 1 ]]; then
        echo "ERROR: multiple serial devices found: ${PORTS[*]}" >&2
        echo "       Pass the correct one as an argument: bash run_device_test.sh /dev/ttyACM0" >&2
        exit 1
    fi
    PORT="${PORTS[0]}"
fi
echo "=== Serial port: $PORT ==="

# ---- IDF environment -----------------------------------------------------------
if ! command -v idf.py &>/dev/null; then
    # shellcheck disable=SC1091
    source "${IDF_PATH:-$HOME/esp/esp-idf}/export.sh" > /dev/null 2>&1
fi

# ---- Build ---------------------------------------------------------------------
echo "=== Building production firmware ==="
cd "$REPO_ROOT"
BUILD_LOG=$(mktemp)
if ! idf.py build > "$BUILD_LOG" 2>&1; then
    tail -20 "$BUILD_LOG"
    rm -f "$BUILD_LOG"
    echo "ERROR: build failed — aborting." >&2
    exit 1
fi
tail -3 "$BUILD_LOG"
rm -f "$BUILD_LOG"

# ---- Flash ---------------------------------------------------------------------
echo "=== Flashing to $PORT ==="
FLASH_LOG=$(mktemp)
if ! idf.py -p "$PORT" flash > "$FLASH_LOG" 2>&1; then
    cat "$FLASH_LOG"
    rm -f "$FLASH_LOG"
    echo "ERROR: flash failed — is $PORT the right port? Is the device plugged in?" >&2
    exit 1
fi
grep -E "(Writing|Hash|Done)" "$FLASH_LOG" || true
rm -f "$FLASH_LOG"

# ---- Wait for boot -------------------------------------------------------------
# The device needs a few seconds to boot, join WiFi, and publish its status
# message to the broker. The pytest fixture will wait up to 10 s on its own,
# but we add a small head-start here so the serial console settles.
echo "=== Waiting for device to boot (8 s) ==="
sleep 8

# ---- Run tests -----------------------------------------------------------------
echo "=== Stage 3: On-device smoke test ==="
echo "    Broker: 192.168.1.161:1883"
echo "    Topic:  esp32/env_sensor/living_room"
echo ""
"${HOME}/miniconda3/bin/pytest" "$SCRIPT_DIR/pytest/" -v
