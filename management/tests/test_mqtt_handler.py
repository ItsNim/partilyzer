# test_mqtt_handler.py — unit tests for the MQTT message routing logic.
#
# Tests the handler's routing decisions by directly calling the internal
# _on_message function with synthetic paho message objects, then verifying
# the correct async callback is invoked.

import asyncio
import json
import sys, os
from types import SimpleNamespace
from unittest.mock import AsyncMock, MagicMock, patch

import pytest
import pytest_asyncio

sys.path.insert(0, os.path.dirname(os.path.dirname(__file__)))

import app.mqtt_handler as handler

TEST_UUID = "11111111-2222-5333-8444-555555555555"


def make_msg(topic: str, payload: dict) -> SimpleNamespace:
    """Build a minimal paho-like message object."""
    return SimpleNamespace(
        topic=topic,
        payload=json.dumps(payload).encode(),
    )


@pytest.fixture(autouse=True)
def reset_handler():
    """Reset handler module-level state between tests."""
    old = (handler._client, handler._loop, handler._on_hello, handler._on_hb)
    yield
    handler._client, handler._loop, handler._on_hello, handler._on_hb = old


class TestHelloRouting:

    def test_hello_triggers_on_hello_callback(self):
        """A message on esp32/devices/{uuid}/hello invokes _on_hello."""
        calls = []

        async def fake_hello(uuid, fw, caps):
            calls.append((uuid, fw, caps))

        loop = asyncio.new_event_loop()
        handler._loop     = loop
        handler._on_hello = fake_hello
        handler._on_hb    = None

        msg = make_msg(
            f"esp32/devices/{TEST_UUID}/hello",
            {"firmware_version": "1.0.0", "capabilities": {"ens160": True}},
        )
        handler._on_message(None, None, msg)

        # Run the coroutine that was scheduled
        loop.run_until_complete(asyncio.sleep(0.05))
        loop.close()

        assert calls, "on_hello was not called"
        assert calls[0][0] == TEST_UUID

    def test_hello_passes_firmware_and_capabilities(self):
        """_on_hello receives correct firmware_version and capabilities."""
        calls = []

        async def fake_hello(uuid, fw, caps):
            calls.append((uuid, fw, caps))

        loop = asyncio.new_event_loop()
        handler._loop     = loop
        handler._on_hello = fake_hello
        handler._on_hb    = None

        msg = make_msg(
            f"esp32/devices/{TEST_UUID}/hello",
            {"firmware_version": "2.0.0", "capabilities": {"ens160": False, "scd40": True}},
        )
        handler._on_message(None, None, msg)
        loop.run_until_complete(asyncio.sleep(0.05))
        loop.close()

        assert calls[0][1] == "2.0.0"
        assert calls[0][2] == {"ens160": False, "scd40": True}


class TestHeartbeatRouting:

    def test_heartbeat_triggers_on_hb_callback(self):
        """A message on esp32/devices/{uuid}/heartbeat invokes _on_hb."""
        calls = []

        async def fake_hb(uuid):
            calls.append(uuid)

        loop = asyncio.new_event_loop()
        handler._loop     = loop
        handler._on_hello = None
        handler._on_hb    = fake_hb

        msg = make_msg(
            f"esp32/devices/{TEST_UUID}/heartbeat",
            {"uptime_ms": 12345},
        )
        handler._on_message(None, None, msg)
        loop.run_until_complete(asyncio.sleep(0.05))
        loop.close()

        assert calls == [TEST_UUID]


class TestUnknownTopicIgnored:

    def test_unknown_topic_ignored(self):
        """Messages on unrelated topics do not invoke any callback."""
        hello_calls = []
        hb_calls    = []

        async def fake_hello(*a): hello_calls.append(a)
        async def fake_hb(*a):    hb_calls.append(a)

        loop = asyncio.new_event_loop()
        handler._loop     = loop
        handler._on_hello = fake_hello
        handler._on_hb    = fake_hb

        msg = make_msg("esp32/env_sensor/living_room", {"temp": 22.5})
        handler._on_message(None, None, msg)
        loop.run_until_complete(asyncio.sleep(0.05))
        loop.close()

        assert not hello_calls, "on_hello should not be called for env_sensor topic"
        assert not hb_calls,    "on_hb should not be called for env_sensor topic"

    def test_invalid_json_ignored(self):
        """Messages with invalid JSON payload are silently ignored."""
        loop = asyncio.new_event_loop()
        handler._loop     = loop
        handler._on_hello = AsyncMock()
        handler._on_hb    = AsyncMock()

        msg = SimpleNamespace(
            topic=f"esp32/devices/{TEST_UUID}/hello",
            payload=b"not-json!!",
        )
        handler._on_message(None, None, msg)   # must not raise
        loop.run_until_complete(asyncio.sleep(0.05))
        loop.close()
