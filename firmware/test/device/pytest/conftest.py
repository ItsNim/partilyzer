"""
conftest.py — Fixtures for Stage 3 on-device smoke tests.

Connects directly to the production MQTT broker (no broker to manage here).
The device must already be flashed and on the network.

Messages are routed into two queues:
  - mqtt_messages   — sensor data readings  (topics that do NOT end with /status)
  - status_messages — device status events  (topics ending in /status)
"""

import json
import os
import queue

import paho.mqtt.client as mqtt
import pytest

# Production defaults; overridden by env vars for meta/simulator tests.
BROKER_HOST = os.environ.get("MQTT_BROKER_HOST", "192.168.1.161")
BROKER_PORT = int(os.environ.get("MQTT_BROKER_PORT", "1883"))
MQTT_TOPIC  = os.environ.get("MQTT_TOPIC",        "esp32/env_sensor/#")


@pytest.fixture(scope="session")
def _mqtt_queues():
    sensor_q = queue.Queue()
    status_q = queue.Queue()

    def on_message(client, userdata, message):
        try:
            payload = json.loads(message.payload.decode())
            payload["_topic"] = message.topic
            if message.topic.endswith("/status"):
                status_q.put(payload)
            else:
                sensor_q.put(payload)
        except json.JSONDecodeError:
            pass

    client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="pytest_device")
    client.on_message = on_message
    try:
        client.connect(BROKER_HOST, BROKER_PORT, keepalive=60)
    except OSError as e:
        pytest.exit(f"Cannot reach MQTT broker at {BROKER_HOST}:{BROKER_PORT} — {e}")
    client.subscribe(MQTT_TOPIC)
    client.loop_start()

    yield sensor_q, status_q

    client.loop_stop()
    client.disconnect()


@pytest.fixture(scope="session")
def mqtt_messages(_mqtt_queues):
    """Queue of parsed JSON sensor readings."""
    sensor_q, _ = _mqtt_queues
    return sensor_q


@pytest.fixture(scope="session")
def status_messages(_mqtt_queues):
    """Queue of parsed JSON status messages."""
    _, status_q = _mqtt_queues
    return status_q
