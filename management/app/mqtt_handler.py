# mqtt_handler.py — paho-mqtt thread → asyncio queue bridge.
#
# Subscribes to:
#   esp32/devices/+/hello
#   esp32/devices/+/heartbeat
#
# Posts decoded events to the FastAPI event loop via asyncio.run_coroutine_threadsafe().

import asyncio
import json
import logging
import os
import time

import paho.mqtt.client as mqtt

log = logging.getLogger("mqtt_handler")

BROKER   = os.environ.get("MQTT_BROKER", "localhost")
PORT     = int(os.environ.get("MQTT_PORT",  "1883"))

_client:    mqtt.Client | None = None
_loop:      asyncio.AbstractEventLoop | None = None
_on_hello:  object = None   # async callable(uuid, firmware_version, capabilities)
_on_hb:     object = None   # async callable(uuid)

# Latest sensor reading per location, updated on every env_sensor message.
_latest_readings: dict[str, dict] = {}

# SSE clients: set of asyncio.Queue, one per connected browser tab.
_sse_queues: set = set()


def get_readings() -> dict:
    """Return a snapshot of the latest sensor readings, keyed by location."""
    return dict(_latest_readings)


def add_sse_client(q: asyncio.Queue) -> None:
    _sse_queues.add(q)


def remove_sse_client(q: asyncio.Queue) -> None:
    _sse_queues.discard(q)


def _on_connect(client, userdata, flags, reason_code, properties):
    log.info("MQTT connected rc=%s", reason_code)
    client.subscribe("esp32/devices/+/hello",     qos=1)
    client.subscribe("esp32/devices/+/heartbeat", qos=1)
    client.subscribe("esp32/env_sensor/#",        qos=0)


def _on_message(client, userdata, message):
    parts = message.topic.split("/")

    # Sensor readings: esp32/env_sensor/{location}
    if len(parts) == 3 and parts[1] == "env_sensor":
        location = parts[2]
        try:
            payload = json.loads(message.payload.decode())
            _latest_readings[location] = {"_ts": time.time(), **payload}
        except (json.JSONDecodeError, UnicodeDecodeError):
            return
        if _loop and _sse_queues:
            msg = json.dumps({"location": location, "data": _latest_readings[location]})
            for q in list(_sse_queues):
                asyncio.run_coroutine_threadsafe(q.put(msg), _loop)
        return

    # Device management: esp32/devices/{uuid}/{event}
    if len(parts) < 4 or parts[1] != "devices":
        return

    try:
        payload = json.loads(message.payload.decode())
    except (json.JSONDecodeError, UnicodeDecodeError):
        return

    uuid  = parts[2]
    event = parts[3]

    if event == "hello" and _on_hello and _loop:
        asyncio.run_coroutine_threadsafe(
            _on_hello(uuid,
                      payload.get("firmware_version"),
                      payload.get("capabilities")),
            _loop,
        )
    elif event == "heartbeat" and _on_hb and _loop:
        asyncio.run_coroutine_threadsafe(_on_hb(uuid), _loop)


def start(loop: asyncio.AbstractEventLoop, on_hello, on_heartbeat) -> None:
    global _client, _loop, _on_hello, _on_hb
    _loop     = loop
    _on_hello = on_hello
    _on_hb    = on_heartbeat

    _client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2,
                          client_id="mgmt_service")
    _client.on_connect = _on_connect
    _client.on_message = _on_message
    _client.connect(BROKER, PORT)
    _client.loop_start()
    log.info("MQTT handler started → %s:%d", BROKER, PORT)


def stop() -> None:
    if _client:
        _client.loop_stop()
        _client.disconnect()
    log.info("MQTT handler stopped")


def publish(topic: str, payload: str, *, qos: int = 1, retain: bool = False) -> None:
    if _client:
        _client.publish(topic, payload, qos=qos, retain=retain)
