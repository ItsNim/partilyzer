#!/usr/bin/env bash
# run_smoke.sh — Build the IDF Linux smoke target and run the pytest suite.
#
# Usage:
#   cd test/smoke
#   ./run_smoke.sh
#
# Requirements (one-time):
#   pip install paho-mqtt pytest amqtt
#   source ~/esp/esp-idf/export.sh   (or set IDF_PATH)

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

# ---- 1. Source IDF if needed -------------------------------------------------
if ! command -v idf.py &> /dev/null; then
    if [[ -f "${IDF_PATH:-$HOME/esp/esp-idf}/export.sh" ]]; then
        # shellcheck disable=SC1090
        source "${IDF_PATH:-$HOME/esp/esp-idf}/export.sh"
    else
        echo "ERROR: idf.py not found. Run: source ~/esp/esp-idf/export.sh" >&2
        exit 1
    fi
fi

# ---- 2. Build ----------------------------------------------------------------
echo "=== Building smoke target ==="
cd "$SCRIPT_DIR"
IDF_TARGET=linux idf.py --preview build

# ---- 3. Run pytest -----------------------------------------------------------
echo ""
echo "=== Running smoke pytest suite ==="
cd "$SCRIPT_DIR"
pytest pytest/ -v "$@"
