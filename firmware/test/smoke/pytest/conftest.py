"""
conftest.py — Fixtures for smoke-test suite.

Brings up:
  1. amqtt MQTT broker on localhost:1883
  2. smoke_test.elf (IDF Linux binary with mock sensors)

Messages are routed into typed queues:
  - mqtt_messages      — sensor data readings  (esp32/env_sensor/+)
  - hello_messages     — device hello events   (esp32/devices/+/hello)
  - heartbeat_messages — device heartbeats     (esp32/devices/+/heartbeat)

Usage (from test/smoke/):
  pytest pytest/
or via run_smoke.sh which handles build + cleanup.
"""

import json
import os
import queue
import subprocess
import sys
import time

import paho.mqtt.client as mqtt
import pytest

# ---- paths and constants -----------------------------------------------------

REPO_ROOT    = os.path.abspath(os.path.join(os.path.dirname(__file__), "../../.."))
SMOKE_DIR    = os.path.join(REPO_ROOT, "test/smoke")
SMOKE_ELF    = os.path.join(SMOKE_DIR, "build/smoke_test.elf")

# Fixed UUID returned by mock_device_id.cpp
SMOKE_UUID   = "00000000-0000-5000-8000-aabbccddeeff"
CONFIG_TOPIC = f"esp32/devices/{SMOKE_UUID}/config"

# ---- amqtt broker fixture ----------------------------------------------------

@pytest.fixture(scope="session")
def mqtt_broker():
    """Start amqtt broker on port 1883, stop after session."""
    proc = subprocess.Popen(
        ["amqtt"],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )
    time.sleep(1.0)   # wait for broker to be ready
    yield proc
    proc.terminate()
    proc.wait(timeout=5)


# ---- MQTT subscriber fixtures ------------------------------------------------

@pytest.fixture(scope="session")
def _mqtt_session(mqtt_broker):
    """
    Single MQTT client subscribed to esp32/# that routes incoming messages
    into typed queues.  Yields (client, sensor_q, hello_q, hb_q).
    """
    sensor_q = queue.Queue()
    hello_q  = queue.Queue()
    hb_q     = queue.Queue()

    def on_message(client, userdata, message):
        try:
            payload = json.loads(message.payload.decode())
            payload["_topic"] = message.topic
            parts = message.topic.split("/")
            # esp32/devices/{uuid}/hello  or  esp32/devices/{uuid}/heartbeat
            if len(parts) >= 4 and parts[1] == "devices":
                if parts[3] == "hello":
                    hello_q.put(payload)
                elif parts[3] == "heartbeat":
                    hb_q.put(payload)
            elif message.topic.startswith("esp32/env_sensor/"):
                sensor_q.put(payload)
        except json.JSONDecodeError:
            pass   # ignore non-JSON (e.g. empty retained-clear payloads)

    client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="pytest_smoke")
    client.on_message = on_message
    client.connect("localhost", 1883)
    client.subscribe("esp32/#")
    client.loop_start()

    yield client, sensor_q, hello_q, hb_q

    client.loop_stop()
    client.disconnect()


@pytest.fixture(scope="session")
def mqtt_client(_mqtt_session):
    """Shared MQTT client (for publishing test config/commands)."""
    client, _, _, _ = _mqtt_session
    return client


@pytest.fixture(scope="session")
def mqtt_messages(_mqtt_session):
    """Queue of parsed JSON sensor readings (esp32/env_sensor/+)."""
    _, sensor_q, _, _ = _mqtt_session
    return sensor_q


@pytest.fixture(scope="session")
def hello_messages(_mqtt_session):
    """Queue of parsed JSON hello messages (esp32/devices/+/hello)."""
    _, _, hello_q, _ = _mqtt_session
    return hello_q


@pytest.fixture(scope="session")
def heartbeat_messages(_mqtt_session):
    """Queue of parsed JSON heartbeat messages (esp32/devices/+/heartbeat)."""
    _, _, _, hb_q = _mqtt_session
    return hb_q


# ---- first_hello cache fixture -----------------------------------------------

@pytest.fixture(scope="session")
def first_hello(hello_messages, smoke_app):
    """
    Wait for and cache the first hello message for the lifetime of the session.
    Tests that need to inspect hello content should use this instead of
    consuming directly from hello_messages, so only one message is needed.
    """
    deadline = time.time() + 10.0
    while time.time() < deadline:
        try:
            return hello_messages.get(timeout=1.0)
        except queue.Empty:
            pass
    pytest.fail("no hello message received within 10 s")


# ---- smoke app fixtures -------------------------------------------------------

@pytest.fixture(scope="session")
def smoke_app(mqtt_broker, mqtt_messages):
    """
    Run smoke_test.elf, wait for it to publish at least one sensor reading,
    then yield.  Terminates the process after the session.
    """
    if not os.path.exists(SMOKE_ELF):
        pytest.skip(f"smoke_test.elf not found: {SMOKE_ELF}")

    proc = subprocess.Popen(
        [SMOKE_ELF],
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
    )

    # Wait up to 15 s for the first MQTT message to arrive
    deadline = time.time() + 15.0
    while time.time() < deadline:
        if not mqtt_messages.empty():
            break
        time.sleep(0.2)
    else:
        proc.terminate()
        out, _ = proc.communicate(timeout=5)
        print("\n--- smoke_test.elf stdout ---", file=sys.stderr)
        print(out.decode(errors="replace"), file=sys.stderr)
        pytest.fail("smoke app did not publish any MQTT message within 15 s")

    # Let it publish a few more readings (cadence = 1 s)
    time.sleep(3.0)

    yield proc

    proc.terminate()
    proc.wait(timeout=5)


@pytest.fixture(scope="session")
def smoke_app_with_config(_mqtt_session, mqtt_broker):
    """
    Publish a retained config message, then start a fresh smoke_test.elf.
    The device receives the retained config on connect and applies it.

    Config injected:
      - location              = "test_room"  → data topic changes
      - sensor_params.temp_offset_c = 5.0   → temp reading += 5
      - active_sensors.ens160 = false        → aqi_ens → -1
    """
    if not os.path.exists(SMOKE_ELF):
        pytest.skip(f"smoke_test.elf not found: {SMOKE_ELF}")

    client, sensor_q, _, _ = _mqtt_session

    config = {
        "location": "test_room",
        "sensor_params": {
            "temp_offset_c": 5.0,
        },
        "active_sensors": {
            "ens160":  False,
            "scd40":   True,
            "aht":     True,
            "pms5003": True,
        },
    }
    client.publish(CONFIG_TOPIC, json.dumps(config), qos=1, retain=True)
    time.sleep(0.5)   # ensure broker stores retained message before elf connects

    proc = subprocess.Popen(
        [SMOKE_ELF],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )

    # Config is retained → device receives it immediately on subscribe.
    # Allow connect + config apply + first publish: MQTT_STARTUP_DELAY_MS*2 + cadence = ~3 s.
    # Use 8 s for comfortable margin.
    time.sleep(8.0)

    yield proc, sensor_q

    proc.terminate()
    proc.wait(timeout=5)
    # Clear the retained config so later runs are not affected
    client.publish(CONFIG_TOPIC, "", qos=1, retain=True)


# ---- error-injection app fixtures -------------------------------------------
# These run additional smoke_test.elf instances concurrently with the normal
# smoke_app, using env vars to trigger sensor failures.  Messages from all
# instances share the same mqtt_messages queue; tests identify the source by
# filtering on sentinel values (e.g. aqi_ens==-1 → ENS160 failed in that msg).

def _start_fail_app(env_var: str):
    """Launch smoke_test.elf with a single error-injection env var set."""
    if not os.path.exists(SMOKE_ELF):
        pytest.skip(f"smoke_test.elf not found: {SMOKE_ELF}")
    env = os.environ.copy()
    env[env_var] = "1"
    proc = subprocess.Popen(
        [SMOKE_ELF],
        env=env,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.DEVNULL,
    )
    time.sleep(3.0)   # give it time to connect and publish a few readings
    return proc


@pytest.fixture(scope="session")
def smoke_app_ens_fail(mqtt_broker):
    """Run smoke_test.elf with MOCK_ENS160_FAIL=1 (ENS160 read returns ESP_FAIL)."""
    proc = _start_fail_app("MOCK_ENS160_FAIL")
    yield proc
    proc.terminate()
    proc.wait(timeout=5)


@pytest.fixture(scope="session")
def smoke_app_aht_fail(mqtt_broker):
    """Run smoke_test.elf with MOCK_AHT_FAIL=1 (AHT read returns ESP_FAIL, SCD fallback)."""
    proc = _start_fail_app("MOCK_AHT_FAIL")
    yield proc
    proc.terminate()
    proc.wait(timeout=5)


# ---- convenience helper ------------------------------------------------------

def drain_queue(q, timeout=0.2):
    """Return all items currently in *q* plus any that arrive within *timeout*."""
    items = []
    deadline = time.time() + timeout
    while True:
        try:
            items.append(q.get(timeout=max(0.01, deadline - time.time())))
        except queue.Empty:
            break
    return items
