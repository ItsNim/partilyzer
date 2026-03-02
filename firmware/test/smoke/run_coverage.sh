#!/usr/bin/env bash
# run_coverage.sh — Build the smoke target with gcov instrumentation, run the
# pytest suite to generate .gcda hit-count files, then produce an lcov HTML
# report covering the production source files under main/.
#
# Usage (from test/smoke/):
#   bash run_coverage.sh
#
# Output:
#   coverage_html/index.html   — open in browser
#   coverage.info              — filtered lcov trace (for CI badge tools etc.)
#
# Requirements: lcov, genhtml  (sudo apt install lcov)

set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"

# ---- 1. IDF environment ------------------------------------------------------
echo "=== Activating IDF environment ==="
# shellcheck disable=SC1091
source ~/esp/esp-idf/export.sh --no-fish --quiet 2>&1 | grep -E "^(Done|Detecting)" || true

# ---- 2. Clean stale .gcda files so we start from zero -----------------------
echo "=== Cleaning stale coverage data ==="
find build -name "*.gcda" -delete 2>/dev/null || true

# ---- 3. Build with coverage instrumentation ----------------------------------
echo "=== Building with coverage flags ==="
COVERAGE=1 IDF_TARGET=linux idf.py --preview build

# ---- 4. Run tests — this populates the .gcda files --------------------------
echo "=== Running smoke pytest suite ==="
# Note: pytest runs the ELF, which exits via the SIGTERM→exit(0) shim,
# flushing all .gcda counters before the process dies.
"${HOME}/miniconda3/bin/pytest" pytest/ -v

# ---- 5. Capture coverage -----------------------------------------------------
echo "=== Collecting coverage data ==="
lcov --capture \
     --directory build \
     --output-file coverage_raw.info \
     --rc branch_coverage=1 \
     --ignore-errors inconsistent \
     --quiet

# ---- 6. Filter: keep only our production source, drop framework + mocks -----
echo "=== Filtering coverage data ==="
lcov --remove coverage_raw.info \
     "*/esp-idf/*"           \
     "*/test/smoke/main/*"   \
     --output-file coverage.info \
     --rc branch_coverage=1 \
     --ignore-errors inconsistent,unused \
     --quiet

# ---- 7. HTML report ----------------------------------------------------------
echo "=== Generating HTML report ==="
genhtml coverage.info \
        --output-directory coverage_html \
        --branch-coverage \
        --title "Stage-2 smoke tests — $(date '+%Y-%m-%d')" \
        --ignore-errors inconsistent,corrupt \
        --quiet

# ---- 8. Summary --------------------------------------------------------------
echo ""
lcov --summary coverage.info --rc branch_coverage=1 --ignore-errors inconsistent,corrupt 2>&1 | grep -E "(lines|functions|branches)"
echo ""
echo "Report: file://${SCRIPT_DIR}/coverage_html/index.html"
