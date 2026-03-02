"""
test_smoke.py — Smoke tests: verify that the IDF Linux binary publishes
well-formed JSON sensor readings over MQTT, sends a hello on connect,
and applies runtime config changes.

All tests share session-scoped fixtures started by conftest.py.
"""

import json
import queue
import time

import paho.mqtt.client as mqtt
import pytest

from conftest import drain_queue, SMOKE_UUID


# ---- helpers -----------------------------------------------------------------

def collect_readings(msg_queue, n=3, timeout_s=15.0):
    """Block until at least *n* messages arrive, then return all available."""
    deadline = time.time() + timeout_s
    readings = []
    while len(readings) < n and time.time() < deadline:
        try:
            readings.append(msg_queue.get(timeout=1.0))
        except queue.Empty:
            pass
    return readings


# ---- tests -------------------------------------------------------------------

class TestTopicAndSchema:
    """Verify topic name and that all expected JSON keys are present."""

    def test_publishes_to_correct_topic(self, smoke_app, mqtt_messages):
        readings = collect_readings(mqtt_messages)
        assert readings, "no messages received"
        for r in readings:
            assert r["_topic"] == "esp32/env_sensor/smoke_test", (
                f"unexpected topic: {r['_topic']}"
            )

    def test_json_has_required_keys(self, smoke_app, mqtt_messages):
        required = {
            "aqi_ens", "tvoc", "eco2", "co2_scd",
            "temp", "rh", "temp_src",
            "pm1", "pm25", "pm10", "aqi_pms", "hcho",
            "cnt_03um", "cnt_05um", "cnt_10um",
            "cnt_25um", "cnt_50um", "cnt_100um",
        }
        readings = collect_readings(mqtt_messages)
        assert readings, "no messages received"
        for r in readings:
            missing = required - r.keys()
            assert not missing, f"missing keys: {missing}"


class TestSensorValues:
    """Verify mock sensor values are within expected ranges and match canned data."""

    def test_ens160_values(self, smoke_app, mqtt_messages):
        readings = collect_readings(mqtt_messages)
        for r in readings:
            assert r["aqi_ens"] == 1,   f"aqi_ens={r['aqi_ens']}"
            assert r["tvoc"] == 45,     f"tvoc={r['tvoc']}"
            assert r["eco2"] == 450,    f"eco2={r['eco2']}"

    def test_scd40_co2(self, smoke_app, mqtt_messages):
        readings = collect_readings(mqtt_messages)
        for r in readings:
            assert r["co2_scd"] == 850, f"co2_scd={r['co2_scd']}"

    def test_ambient_temp_from_aht(self, smoke_app, mqtt_messages):
        """AHT has priority over SCD for ambient T/RH."""
        readings = collect_readings(mqtt_messages)
        for r in readings:
            assert r["temp_src"] == "AHT",          f"temp_src={r['temp_src']}"
            assert abs(r["temp"] - 22.50) < 0.01,   f"temp={r['temp']}"
            assert abs(r["rh"]   - 44.80) < 0.01,   f"rh={r['rh']}"

    def test_pms5003_pm_values(self, smoke_app, mqtt_messages):
        readings = collect_readings(mqtt_messages)
        for r in readings:
            assert r["pm1"]  == 5,  f"pm1={r['pm1']}"
            assert r["pm25"] == 8,  f"pm25={r['pm25']}"
            assert r["pm10"] == 12, f"pm10={r['pm10']}"

    def test_pms5003_hcho(self, smoke_app, mqtt_messages):
        readings = collect_readings(mqtt_messages)
        for r in readings:
            assert r["hcho"] == 3, f"hcho={r['hcho']}"

    def test_pms5003_particle_counts(self, smoke_app, mqtt_messages):
        readings = collect_readings(mqtt_messages)
        expected = {
            "cnt_03um": 1000, "cnt_05um": 500,  "cnt_10um": 200,
            "cnt_25um": 50,   "cnt_50um": 10,   "cnt_100um": 2,
        }
        for r in readings:
            for key, val in expected.items():
                assert r[key] == val, f"{key}={r[key]} (expected {val})"

    def test_aqi_pms_positive(self, smoke_app, mqtt_messages):
        """AQI derived from PM2.5=8 and PM10=12 should be a valid non-negative value."""
        readings = collect_readings(mqtt_messages)
        for r in readings:
            assert r["aqi_pms"] >= 0, f"aqi_pms={r['aqi_pms']}"


class TestHello:
    """Verify the device publishes a hello message on MQTT connect."""

    def test_hello_published_on_connect(self, first_hello):
        """A hello message must arrive on esp32/devices/{uuid}/hello within 10 s."""
        assert first_hello is not None, "no hello message received"

    def test_hello_has_uuid(self, first_hello):
        """Hello payload must contain uuid matching the smoke mock UUID."""
        assert "uuid" in first_hello, f"no uuid key in hello: {first_hello}"
        assert first_hello["uuid"] == SMOKE_UUID, (
            f"uuid mismatch: got {first_hello['uuid']!r}, expected {SMOKE_UUID!r}"
        )

    def test_hello_has_capabilities(self, first_hello):
        """Hello payload must contain capabilities with all four sensor keys."""
        assert "capabilities" in first_hello, f"no capabilities key: {first_hello}"
        caps = first_hello["capabilities"]
        for key in ("ens160", "scd40", "aht", "pms5003"):
            assert key in caps, f"missing capabilities.{key}: {caps}"
            assert isinstance(caps[key], bool), f"capabilities.{key} not bool: {caps[key]}"

    def test_hello_is_retained(self, smoke_app):
        """A fresh MQTT client connecting after device boot must receive retained hello."""
        received = []

        def on_msg(cl, ud, m):
            try:
                received.append(json.loads(m.payload.decode()))
            except json.JSONDecodeError:
                pass

        c = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="pytest_retained_check")
        c.on_message = on_msg
        c.connect("localhost", 1883)
        c.subscribe("esp32/devices/+/hello", qos=1)
        c.loop_start()
        time.sleep(2.0)
        c.loop_stop()
        c.disconnect()

        assert received, "fresh client did not receive retained hello"
        assert received[0].get("uuid") == SMOKE_UUID, (
            f"retained hello has wrong uuid: {received[0]}"
        )


class TestHeartbeat:
    """Verify the device publishes periodic heartbeat messages."""

    def test_heartbeat_arrives_within_5s(self, smoke_app, heartbeat_messages):
        """Heartbeat must arrive within 5 s (smoke default: 2 s interval)."""
        deadline = time.time() + 5.0
        msg = None
        while time.time() < deadline:
            try:
                msg = heartbeat_messages.get(timeout=1.0)
                break
            except queue.Empty:
                pass
        assert msg is not None, "no heartbeat received within 5 s"

    def test_heartbeat_has_uptime(self, smoke_app, heartbeat_messages):
        """Heartbeat payload must contain uptime_ms >= 0."""
        deadline = time.time() + 5.0
        msg = None
        while time.time() < deadline:
            try:
                msg = heartbeat_messages.get(timeout=1.0)
                break
            except queue.Empty:
                pass
        if msg is None:
            pytest.skip("no heartbeat available (relies on test ordering)")
        assert "uptime_ms" in msg, f"no uptime_ms in heartbeat: {msg}"
        assert msg["uptime_ms"] >= 0, f"uptime_ms is negative: {msg['uptime_ms']}"


class TestCadence:
    """Verify the smoke app publishes at roughly the expected cadence (1 s)."""

    def test_publishes_multiple_readings(self, smoke_app, mqtt_messages):
        """Expect at least 3 readings within 10 s (cadence=1 s)."""
        readings = collect_readings(mqtt_messages, n=3, timeout_s=10.0)
        assert len(readings) >= 3, (
            f"only {len(readings)} reading(s) received in 10 s"
        )


class TestSensorErrorPaths:
    """
    Verify that sensor read failures produce sentinel values (-1) in JSON.

    Two fail apps run concurrently with the normal smoke_app, each with one
    sensor forced to return ESP_FAIL.  Messages from all instances share the
    same mqtt_messages queue; tests identify failure-app messages by sentinel
    values:
      - ENS160 fail: aqi_ens == -1  (normal app always sends 1)
      - AHT fail:    temp_src == "SCD"  (normal app always sends "AHT")
    """

    def test_ens160_fail_sentinel_values(self, smoke_app_ens_fail, mqtt_messages):
        """ENS160 ESP_FAIL → aqi_ens, tvoc, eco2 are all -1; other sensors OK."""
        all_msgs = collect_readings(mqtt_messages, n=20, timeout_s=25.0)
        fail_msgs = [r for r in all_msgs if r.get("aqi_ens") == -1]
        assert fail_msgs, (
            "no ENS160-fail readings in batch (expected aqi_ens=-1); "
            f"got {len(all_msgs)} total messages"
        )
        for r in fail_msgs:
            assert r["tvoc"] == -1, f"tvoc should be -1, got {r['tvoc']}"
            assert r["eco2"] == -1, f"eco2 should be -1, got {r['eco2']}"
            assert r["co2_scd"] == 850, f"co2_scd={r['co2_scd']} (SCD unaffected)"
            assert r["pm1"] == 5,       f"pm1={r['pm1']} (PMS unaffected)"

    def test_aht_fail_falls_back_to_scd(self, smoke_app_aht_fail, mqtt_messages):
        """AHT ESP_FAIL → ambient_trh() falls back to SCD; temp_src='SCD'."""
        all_msgs = collect_readings(mqtt_messages, n=20, timeout_s=25.0)
        fallback_msgs = [r for r in all_msgs if r.get("temp_src") == "SCD"]
        assert fallback_msgs, (
            "no AHT-fallback readings (expected temp_src='SCD'); "
            f"got {len(all_msgs)} total messages"
        )
        for r in fallback_msgs:
            assert abs(r["temp"] - 22.34) < 0.01, f"temp={r['temp']} (expected SCD)"
            assert abs(r["rh"]   - 45.12) < 0.01, f"rh={r['rh']} (expected SCD)"


class TestRuntimeConfig:
    """
    Verify that MQTT config messages are applied at runtime without a restart.

    Uses smoke_app_with_config which pre-publishes a retained config:
      - location              = "test_room"
      - temp_offset_c         = 5.0
      - active_sensors.ens160 = false
    """

    def test_config_location_changes_data_topic(self, smoke_app_with_config):
        """Data must be published to esp32/env_sensor/test_room after location config."""
        _, sensor_q = smoke_app_with_config
        all_msgs = collect_readings(sensor_q, n=10, timeout_s=15.0)
        test_room = [r for r in all_msgs if r.get("_topic") == "esp32/env_sensor/test_room"]
        assert test_room, (
            f"no readings on esp32/env_sensor/test_room; "
            f"topics seen: {sorted({r.get('_topic') for r in all_msgs})}"
        )

    def test_config_temp_offset_applied(self, smoke_app_with_config):
        """temp_offset_c=5.0 must shift AHT temperature from 22.50 → 27.50.
        Filter to AHT readings only — the session-scoped AHT-fail elf also
        receives this retained config and publishes SCD-fallback readings."""
        _, sensor_q = smoke_app_with_config
        all_msgs = collect_readings(sensor_q, n=10, timeout_s=15.0)
        test_room = [r for r in all_msgs if r.get("_topic") == "esp32/env_sensor/test_room"]
        assert test_room, "no test_room readings for temp offset check"
        aht_readings = [r for r in test_room if r.get("temp_src") == "AHT"]
        assert aht_readings, (
            f"no AHT readings in test_room messages; "
            f"temp_src values: {[r.get('temp_src') for r in test_room]}"
        )
        for r in aht_readings:
            assert abs(r["temp"] - 27.50) < 0.05, (
                f"expected temp≈27.50 (22.50 + offset 5.0), got {r['temp']}"
            )

    def test_config_inactive_sensor_publishes_sentinel(self, smoke_app_with_config):
        """active_sensors.ens160=false must cause aqi_ens==-1 in published readings."""
        _, sensor_q = smoke_app_with_config
        all_msgs = collect_readings(sensor_q, n=10, timeout_s=15.0)
        test_room = [r for r in all_msgs if r.get("_topic") == "esp32/env_sensor/test_room"]
        assert test_room, "no test_room readings for inactive sensor check"
        for r in test_room:
            assert r["aqi_ens"] == -1, f"expected aqi_ens=-1 (ens160 disabled), got {r['aqi_ens']}"
            assert r["tvoc"] == -1,    f"expected tvoc=-1, got {r['tvoc']}"
            assert r["eco2"] == -1,    f"expected eco2=-1, got {r['eco2']}"
