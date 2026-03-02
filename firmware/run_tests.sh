#!/usr/bin/env bash
# run_tests.sh — Run all tests: Stage 1 (host unit) then Stage 2 (smoke).
#
# Usage:
#   ./run_tests.sh               # run both stages + coverage (default)
#   ./run_tests.sh --no-coverage # skip lcov report (fast)
#   ./run_tests.sh --unit        # unit tests only (+ coverage)
#   ./run_tests.sh --smoke       # smoke tests only (+ coverage)
#   ./run_tests.sh --device      # Stage 3: build, flash, verify on real hardware
#
# Requirements (one-time):
#   pip install paho-mqtt pytest amqtt
#   source ~/esp/esp-idf/export.sh   (or set IDF_PATH)

set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

# ---- Parse args --------------------------------------------------------------
RUN_UNIT=true
RUN_SMOKE=true
RUN_DEVICE=false
COVERAGE=true
for arg in "$@"; do
    case "$arg" in
        --unit)        RUN_SMOKE=false  ;;
        --smoke)       RUN_UNIT=false   ;;
        --device)      RUN_UNIT=false; RUN_SMOKE=false; RUN_DEVICE=true ;;
        --no-coverage) COVERAGE=false   ;;
        *)             echo "Unknown option: $arg"; exit 1 ;;
    esac
done

# ---- Ensure IDF is on PATH (needed by both stages) --------------------------
if ! command -v idf.py &> /dev/null; then
    if [[ -f "${IDF_PATH:-$HOME/esp/esp-idf}/export.sh" ]]; then
        # shellcheck disable=SC1090
        source "${IDF_PATH:-$HOME/esp/esp-idf}/export.sh"
    else
        echo "ERROR: idf.py not found. Run: source ~/esp/esp-idf/export.sh" >&2
        exit 1
    fi
fi

PASS=0
FAIL=0

# ---- Stage 1: Host unit tests -----------------------------------------------
if $RUN_UNIT; then
    echo "╔══════════════════════════════════════╗"
    echo "║  Stage 1: Host Unit Tests            ║"
    echo "╚══════════════════════════════════════╝"
    UNIT_ARGS=""; $COVERAGE && UNIT_ARGS="--coverage"
    if bash "$REPO_ROOT/test/host_unit/run_tests.sh" $UNIT_ARGS; then
        echo "✓ Unit tests PASSED"
        PASS=$((PASS + 1))
    else
        echo "✗ Unit tests FAILED"
        FAIL=$((FAIL + 1))
    fi
    echo ""
fi

# ---- Stage 2: Smoke tests ---------------------------------------------------
if $RUN_SMOKE; then
    echo "╔══════════════════════════════════════╗"
    echo "║  Stage 2: Smoke Tests (IDF Linux)    ║"
    echo "╚══════════════════════════════════════╝"
    SMOKE_SCRIPT="run_smoke.sh"; $COVERAGE && SMOKE_SCRIPT="run_coverage.sh"
    if bash "$REPO_ROOT/test/smoke/$SMOKE_SCRIPT"; then
        echo "✓ Smoke tests PASSED"
        PASS=$((PASS + 1))
    else
        echo "✗ Smoke tests FAILED"
        FAIL=$((FAIL + 1))
    fi
    echo ""
fi

# ---- Stage 3: Device test ---------------------------------------------------
if $RUN_DEVICE; then
    echo "╔══════════════════════════════════════╗"
    echo "║  Stage 3: On-device Smoke Test       ║"
    echo "╚══════════════════════════════════════╝"
    if bash "$REPO_ROOT/test/device/run_device_test.sh"; then
        echo "✓ Device tests PASSED"
        PASS=$((PASS + 1))
    else
        echo "✗ Device tests FAILED"
        FAIL=$((FAIL + 1))
    fi
    echo ""
fi

# ---- Summary ----------------------------------------------------------------
echo "════════════════════════════════════════"
echo "  Results: $PASS passed, $FAIL failed"
echo "════════════════════════════════════════"
[[ $FAIL -eq 0 ]]
