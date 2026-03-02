"""
test_device_smoke.py — Stage 3 on-device stability checks.

Connects to the production MQTT broker and verifies:
  1. Device has published status=online (broker retains it, so this works
     even if the device booted before the test started).
  2. Sensor readings arrive at the expected cadence (~5 s).
  3. All expected JSON keys are present in every reading.
  4. Sensor values are within physically plausible ranges.

Run with:
  bash test/device/run_device_test.sh
"""

import queue
import time

import pytest

CADENCE_S = 5.0
TIMEOUT_S = CADENCE_S * 3 + 5.0   # 20 s: 3 full cycles plus margin


def collect_readings(msg_queue, n=3, timeout_s=TIMEOUT_S):
    """Block until at least *n* readings arrive or timeout, return all collected."""
    deadline = time.time() + timeout_s
    readings = []
    while len(readings) < n and time.time() < deadline:
        try:
            readings.append(msg_queue.get(timeout=1.0))
        except queue.Empty:
            pass
    return readings


# ---- Stage 3.1: Device is alive ------------------------------------------------

class TestDeviceOnline:
    """Verify the device has checked in over MQTT."""

    def test_status_online(self, status_messages):
        """
        The broker retains the last status message, so it arrives immediately
        on subscribe regardless of when the device booted.
        """
        try:
            msg = status_messages.get(timeout=10.0)
        except queue.Empty:
            pytest.fail(
                "No status message received within 10 s.\n"
                "Check: device powered on? WiFi connected? Broker reachable?"
            )
        assert msg.get("status") == "online", f"unexpected payload: {msg}"
        assert msg["_topic"].endswith("/status"), f"unexpected topic: {msg['_topic']}"


# ---- Stage 3.2: Sensor loop is running -----------------------------------------

class TestSensorLoop:
    """Verify the sensor loop publishes at the expected cadence."""

    def test_receives_multiple_readings(self, mqtt_messages):
        """Expect at least 3 readings within 3 cadence periods + margin."""
        readings = collect_readings(mqtt_messages, n=3)
        assert len(readings) >= 3, (
            f"only {len(readings)} reading(s) in {TIMEOUT_S:.0f} s "
            f"(expected cadence={CADENCE_S:.0f} s)"
        )

    def test_required_keys_present(self, mqtt_messages):
        required = {
            "aqi_ens", "tvoc", "eco2", "co2_scd",
            "temp", "rh", "temp_src",
            "pm1", "pm25", "pm10", "aqi_pms", "hcho",
            "cnt_03um", "cnt_05um", "cnt_10um",
            "cnt_25um", "cnt_50um", "cnt_100um",
        }
        readings = collect_readings(mqtt_messages, n=3)
        assert readings, "no readings received"
        for r in readings:
            missing = required - r.keys()
            assert not missing, f"missing keys: {missing}"


# ---- Stage 3.3: Sensor values are plausible ------------------------------------

class TestSensorSanity:
    """Verify sensor values are within physically realistic ranges."""

    def test_co2_plausible(self, mqtt_messages):
        """SCD40: 400–1500 ppm covers fresh air through a stuffy room."""
        for r in collect_readings(mqtt_messages):
            assert 400 <= r["co2_scd"] <= 1500, f"CO2 out of range: {r['co2_scd']} ppm"

    def test_temperature_plausible(self, mqtt_messages):
        """10–40 °C covers any reasonable indoor environment."""
        for r in collect_readings(mqtt_messages):
            assert 10.0 <= r["temp"] <= 40.0, f"temp out of range: {r['temp']} °C"

    def test_humidity_plausible(self, mqtt_messages):
        for r in collect_readings(mqtt_messages):
            assert 0.0 <= r["rh"] <= 100.0, f"RH out of range: {r['rh']} %"

    def test_pm_non_negative(self, mqtt_messages):
        for r in collect_readings(mqtt_messages):
            assert r["pm1"]  >= 0, f"pm1 negative: {r['pm1']}"
            assert r["pm25"] >= 0, f"pm25 negative: {r['pm25']}"
            assert r["pm10"] >= 0, f"pm10 negative: {r['pm10']}"

    def test_ens160_aqi_range(self, mqtt_messages):
        """ENS160 AQI is 1–5 per datasheet."""
        for r in collect_readings(mqtt_messages):
            assert 1 <= r["aqi_ens"] <= 5, f"ENS AQI out of range: {r['aqi_ens']}"

    def test_particle_counts_non_negative(self, mqtt_messages):
        count_keys = ["cnt_03um", "cnt_05um", "cnt_10um",
                      "cnt_25um", "cnt_50um", "cnt_100um"]
        for r in collect_readings(mqtt_messages):
            for k in count_keys:
                assert r[k] >= 0, f"{k} negative: {r[k]}"
