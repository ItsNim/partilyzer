#!/usr/bin/env bash
# run_meta_test.sh — Validate Stage 3 device test cases without physical hardware.
#
# Starts a local MQTT broker and simulate_device.py to stand in for the device,
# then verifies that:
#   1. Good data  → all 9 tests pass
#   2. bad-co2    → test_co2_plausible fails
#   3. bad-temp   → test_temperature_plausible fails
#   4. bad-aqi    → test_ens160_aqi_range fails
#   5. bad-keys   → test_required_keys_present fails
#
# Usage:
#   bash test/device/run_meta_test.sh
#
# Requirements:
#   pip install paho-mqtt pytest amqtt

set -uo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PYTEST_DIR="$SCRIPT_DIR/pytest"
SIM="$SCRIPT_DIR/simulate_device.py"

PYTHON="${HOME}/miniconda3/bin/python"
PYTEST="${HOME}/miniconda3/bin/pytest"
AMQTT="${HOME}/miniconda3/bin/amqtt"

LOCAL_BROKER_PORT=11883     # non-standard port to avoid colliding with production

BROKER_PID=""
SIM_PID=""
AMQTT_CFG=""

# ---- Cleanup -----------------------------------------------------------------

cleanup() {
    [[ -n "$SIM_PID"    ]] && kill "$SIM_PID"    2>/dev/null || true
    [[ -n "$BROKER_PID" ]] && kill "$BROKER_PID" 2>/dev/null || true
    [[ -n "$AMQTT_CFG"  ]] && rm -f "$AMQTT_CFG"
    wait 2>/dev/null || true
}
trap cleanup EXIT

# ---- Start local broker ------------------------------------------------------
# amqtt takes a config file (no --port flag); write a minimal one to a tempfile.

AMQTT_CFG=$(mktemp --suffix=.yaml)
cat > "$AMQTT_CFG" <<EOF
listeners:
  default:
    type: tcp
    bind: 0.0.0.0:${LOCAL_BROKER_PORT}
EOF

echo "=== Starting local MQTT broker on port $LOCAL_BROKER_PORT ==="
"$AMQTT" -c "$AMQTT_CFG" >/dev/null 2>&1 &
BROKER_PID=$!
sleep 1.5     # wait for broker to be ready

# Sanity check: verify broker is accepting connections before running any test
if ! "$PYTHON" -c "
import socket, sys
s = socket.socket()
s.settimeout(2)
try:
    s.connect(('localhost', ${LOCAL_BROKER_PORT}))
    s.close()
    print('broker OK')
except Exception as e:
    print(f'broker NOT reachable: {e}', file=sys.stderr)
    sys.exit(1)
"; then
    echo "ERROR: local MQTT broker did not start on port $LOCAL_BROKER_PORT" >&2
    exit 1
fi

# ---- Helper: run one scenario ------------------------------------------------

PASS_COUNT=0
FAIL_COUNT=0

# run_scenario MODE EXPECTED_FAILING_TEST
#   MODE                — simulator mode (good|bad-co2|bad-temp|bad-aqi|bad-keys)
#   EXPECTED_FAILING_TEST — pytest node ID fragment that should appear as FAILED
#                           (empty string "" means all tests should pass)
run_scenario() {
    local mode="$1"
    local expected_fail="$2"
    local scenario_label
    if [[ -z "$expected_fail" ]]; then
        scenario_label="$mode → all tests PASS"
    else
        scenario_label="$mode → $expected_fail FAIL"
    fi

    echo ""
    echo "--- Scenario: $scenario_label ---"

    # Start simulator (publishes every 2 s, runs until killed)
    "$PYTHON" "$SIM" \
        --broker localhost \
        --port   "$LOCAL_BROKER_PORT" \
        --topic  "esp32/env_sensor/living_room" \
        --cadence 2 \
        --mode   "$mode" \
        >/dev/null 2>&1 &
    SIM_PID=$!

    # Let the simulator connect and publish the retained status + a few readings
    sleep 2.5

    # Run pytest against the local broker
    pytest_output=$(
        MQTT_BROKER_HOST=localhost \
        MQTT_BROKER_PORT="$LOCAL_BROKER_PORT" \
        "$PYTEST" "$PYTEST_DIR" -v --tb=no 2>&1
    )

    # Kill the simulator before evaluating results
    kill "$SIM_PID" 2>/dev/null || true
    wait "$SIM_PID" 2>/dev/null || true
    SIM_PID=""

    if [[ -z "$expected_fail" ]]; then
        # Good mode: expect zero failures
        if echo "$pytest_output" | grep -q "failed"; then
            echo "  FAIL: expected all tests to pass but got failures:"
            echo "$pytest_output" | grep -E "(FAILED|ERROR)" | sed 's/^/    /'
            FAIL_COUNT=$((FAIL_COUNT + 1))
        else
            echo "  PASS: all tests passed as expected"
            PASS_COUNT=$((PASS_COUNT + 1))
        fi
    else
        # Bad-data mode: expect the named test to appear as FAILED
        if echo "$pytest_output" | grep -qF "FAILED" && \
           echo "$pytest_output" | grep "FAILED" | grep -qF "$expected_fail"; then
            echo "  PASS: $expected_fail failed as expected"
            PASS_COUNT=$((PASS_COUNT + 1))
        else
            echo "  FAIL: expected $expected_fail to fail, but it didn't"
            echo "$pytest_output" | grep -E "(PASSED|FAILED|ERROR)" | sed 's/^/    /'
            FAIL_COUNT=$((FAIL_COUNT + 1))
        fi
    fi
}

# ---- Run all scenarios -------------------------------------------------------

echo ""
echo "=== Meta-test: validating Stage 3 device test cases ==="
echo "    Broker: localhost:$LOCAL_BROKER_PORT  (isolated, no real device needed)"
echo ""

run_scenario "good"       ""
run_scenario "bad-co2"    "test_co2_plausible"
run_scenario "bad-temp"   "test_temperature_plausible"
run_scenario "bad-aqi"    "test_ens160_aqi_range"
run_scenario "bad-keys"   "test_required_keys_present"

# ---- Summary -----------------------------------------------------------------

echo ""
echo "=== Meta-test summary: $PASS_COUNT passed, $FAIL_COUNT failed ==="

if [[ "$FAIL_COUNT" -gt 0 ]]; then
    echo "FAIL: one or more scenarios did not behave as expected" >&2
    exit 1
fi

echo "PASS: all scenarios validated"
exit 0
