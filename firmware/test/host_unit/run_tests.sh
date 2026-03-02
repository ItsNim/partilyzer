#!/usr/bin/env bash
# Build and run SCD40 host-based unit tests.
# Run from anywhere; script locates itself correctly.
#
# Usage:
#   bash run_tests.sh             # build + run tests
#   bash run_tests.sh --coverage  # build + run tests + generate lcov HTML report
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="$SCRIPT_DIR/build"

COVERAGE=false
for arg in "$@"; do
    case "$arg" in
        --coverage) COVERAGE=true ;;
        *) echo "Unknown option: $arg"; exit 1 ;;
    esac
done

# Source IDF environment if idf.py isn't already on PATH (needed for IDF_PATH).
if [[ -z "${IDF_PATH:-}" ]]; then
    source ~/esp/esp-idf/export.sh > /dev/null 2>&1
fi

mkdir -p "$BUILD_DIR"
cd "$BUILD_DIR"

CMAKE_EXTRA=""
$COVERAGE && CMAKE_EXTRA="-DCOVERAGE=ON"

cmake "$SCRIPT_DIR" -DCMAKE_BUILD_TYPE=Debug -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
    $CMAKE_EXTRA --log-level=WARNING 2>&1

make -j"$(nproc)"

echo ""
"$BUILD_DIR/test_scd40"
echo ""
"$BUILD_DIR/test_aqi"
echo ""
"$BUILD_DIR/test_device_id"

if $COVERAGE; then
    echo ""
    echo "=== Generating Stage-1 coverage report ==="
    make coverage
    echo ""
    lcov --summary "$BUILD_DIR/coverage.info" --rc branch_coverage=1 2>&1 \
        | grep -E "(lines|functions|branches)"
    echo "Report: file://${BUILD_DIR}/coverage_html/index.html"
fi
