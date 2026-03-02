# test_api.py — API and service-layer tests.

import json
import time
from unittest.mock import patch

import pytest
import pytest_asyncio

import sys, os
sys.path.insert(0, os.path.dirname(os.path.dirname(__file__)))

from app import device_service, mqtt_handler

UUID = "aaaaaaaa-bbbb-5ccc-8ddd-eeeeeeeeeeee"
CAPS = {"ens160": True, "scd40": True, "aht": False, "pms5003": True}


# ---- API endpoint tests ------------------------------------------------------

class TestListDevices:

    @pytest.mark.asyncio
    async def test_list_devices_empty(self, api):
        """GET /devices returns empty list when no devices are registered."""
        r = await api.get("/devices")
        assert r.status_code == 200
        assert r.json() == []

    @pytest.mark.asyncio
    async def test_list_devices_returns_list(self, api):
        """GET /devices always returns a JSON array."""
        r = await api.get("/devices")
        assert isinstance(r.json(), list)


class TestGetDevice:

    @pytest.mark.asyncio
    async def test_get_nonexistent_device(self, api):
        """GET /devices/{uuid} returns 404 for unknown UUID."""
        r = await api.get(f"/devices/{UUID}")
        assert r.status_code == 404

    @pytest.mark.asyncio
    async def test_get_defaults(self, api):
        """GET /config/defaults returns all expected keys."""
        r = await api.get("/config/defaults")
        assert r.status_code == 200
        d = r.json()
        for key in ("cadence_s", "heartbeat_interval_s", "heartbeat_miss_limit",
                    "scd40_altitude_m", "temp_offset_c", "ens160_comp_enable"):
            assert key in d, f"missing key: {key}"

    @pytest.mark.asyncio
    async def test_put_defaults_updates_value(self, api):
        """PUT /config/defaults persists new values."""
        r = await api.put("/config/defaults",
                          json={"cadence_s": 10, "scd40_altitude_m": 100})
        assert r.status_code == 200
        d = r.json()
        assert d["cadence_s"] == 10
        assert d["scd40_altitude_m"] == 100

    @pytest.mark.asyncio
    async def test_put_defaults_reflected_in_get(self, api):
        """Values updated via PUT /config/defaults are visible via GET."""
        await api.put("/config/defaults", json={"cadence_s": 7})
        r = await api.get("/config/defaults")
        assert r.json()["cadence_s"] == 7


# ---- Service-layer tests (direct, no HTTP) -----------------------------------

class TestDeviceRegistration:

    @pytest.mark.asyncio
    async def test_device_registered_on_hello(self, db):
        """register_or_update inserts a new device row."""
        with patch.object(mqtt_handler, "publish"):
            await device_service.register_or_update(db, UUID, "1.0.0", CAPS)

        row = await (await db.execute(
            "SELECT uuid FROM devices WHERE uuid=?", (UUID,)
        )).fetchone()
        assert row is not None, "device not in DB after registration"
        assert row["uuid"] == UUID

    @pytest.mark.asyncio
    async def test_device_name_defaults_to_uuid(self, db):
        """A newly registered device gets name == uuid."""
        with patch.object(mqtt_handler, "publish"):
            await device_service.register_or_update(db, UUID, "1.0.0", CAPS)

        row = await (await db.execute(
            "SELECT name FROM devices WHERE uuid=?", (UUID,)
        )).fetchone()
        assert row["name"] == UUID

    @pytest.mark.asyncio
    async def test_register_pushes_config(self, db):
        """register_or_update triggers an MQTT config publish."""
        with patch.object(mqtt_handler, "publish") as mock_pub:
            await device_service.register_or_update(db, UUID, "1.0.0", CAPS)

        mock_pub.assert_called_once()
        topic = mock_pub.call_args[0][0]
        assert UUID in topic, f"config not pushed to device topic; got {topic}"

    @pytest.mark.asyncio
    async def test_device_uuid_visible_in_detail_via_api(self, api, db):
        """GET /devices/{uuid} returns the device with correct uuid after registration."""
        with patch.object(mqtt_handler, "publish"):
            await device_service.register_or_update(db, UUID, "1.0.0", CAPS)

        r = await api.get(f"/devices/{UUID}")
        assert r.status_code == 200
        assert r.json()["uuid"] == UUID


# ---- Heartbeat tests ---------------------------------------------------------

class TestHeartbeat:

    @pytest.mark.asyncio
    async def test_record_heartbeat_updates_db(self, db):
        """record_heartbeat updates last_heartbeat and keeps online=1."""
        with patch.object(mqtt_handler, "publish"):
            await device_service.register_or_update(db, UUID, "1.0.0", CAPS)

        before = time.time()
        await device_service.record_heartbeat(db, UUID)

        row = await (await db.execute(
            "SELECT online, last_heartbeat FROM devices WHERE uuid=?", (UUID,)
        )).fetchone()
        assert row["online"] == 1
        assert row["last_heartbeat"] >= before

    @pytest.mark.asyncio
    async def test_device_goes_offline_after_missed_heartbeats(self, db):
        """check_heartbeats marks a device offline when the threshold is exceeded."""
        with patch.object(mqtt_handler, "publish"):
            await device_service.register_or_update(db, UUID, "1.0.0", CAPS)

        old_ts = time.time() - 1000  # far in the past, well beyond 30 s * 3 = 90 s
        await db.execute(
            "UPDATE devices SET last_heartbeat=?, online=1 WHERE uuid=?",
            (old_ts, UUID),
        )
        await db.commit()

        await device_service.check_heartbeats(db)

        row = await (await db.execute(
            "SELECT online FROM devices WHERE uuid=?", (UUID,)
        )).fetchone()
        assert row["online"] == 0, "device should be offline after missed heartbeats"

    @pytest.mark.asyncio
    async def test_device_stays_online_with_recent_heartbeat(self, db):
        """check_heartbeats does not mark a device offline with a recent heartbeat."""
        with patch.object(mqtt_handler, "publish"):
            await device_service.register_or_update(db, UUID, "1.0.0", CAPS)

        await device_service.record_heartbeat(db, UUID)
        await device_service.check_heartbeats(db)

        row = await (await db.execute(
            "SELECT online FROM devices WHERE uuid=?", (UUID,)
        )).fetchone()
        assert row["online"] == 1, "device with recent heartbeat should remain online"
