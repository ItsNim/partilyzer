# db.py — aiosqlite helpers and schema initialisation.

import json
import os
import time
from typing import Any, Optional

import aiosqlite

DB_PATH = os.environ.get("DB_PATH", "data/devices.db")

_DEFAULT_CONFIG_DEFAULTS = {
    "cadence_s":            "5",
    "heartbeat_interval_s": "30",
    "heartbeat_miss_limit": "3",
    "scd40_altitude_m":     "15",
    "temp_offset_c":        "0.0",
    "ens160_comp_enable":   "true",
}


async def get_db() -> aiosqlite.Connection:
    db = await aiosqlite.connect(DB_PATH)
    db.row_factory = aiosqlite.Row
    return db


async def init_db() -> None:
    async with aiosqlite.connect(DB_PATH) as db:
        await db.execute("""
            CREATE TABLE IF NOT EXISTS devices (
                uuid             TEXT PRIMARY KEY,
                name             TEXT NOT NULL,
                first_seen       REAL NOT NULL,
                last_seen        REAL NOT NULL,
                last_heartbeat   REAL,
                online           INTEGER NOT NULL DEFAULT 0,
                firmware_version TEXT,
                capabilities     TEXT,
                config           TEXT NOT NULL
            )
        """)
        await db.execute("""
            CREATE TABLE IF NOT EXISTS config_defaults (
                key   TEXT PRIMARY KEY,
                value TEXT NOT NULL
            )
        """)
        # Seed defaults only if the table is empty
        row = await db.execute("SELECT COUNT(*) FROM config_defaults")
        count = (await row.fetchone())[0]
        if count == 0:
            for k, v in _DEFAULT_CONFIG_DEFAULTS.items():
                await db.execute(
                    "INSERT INTO config_defaults(key, value) VALUES (?, ?)", (k, v)
                )
        await db.commit()


async def get_defaults(db: aiosqlite.Connection) -> dict[str, Any]:
    cursor = await db.execute("SELECT key, value FROM config_defaults")
    rows = await cursor.fetchall()
    result: dict[str, Any] = {}
    for row in rows:
        k, v = row["key"], row["value"]
        # Coerce to native Python type
        if v.lower() in ("true", "false"):
            result[k] = v.lower() == "true"
        else:
            try:
                result[k] = int(v)
            except ValueError:
                try:
                    result[k] = float(v)
                except ValueError:
                    result[k] = v
    return result


async def build_default_config(db: aiosqlite.Connection) -> dict:
    """Build a device config dict from the current config_defaults rows."""
    defaults = await get_defaults(db)
    return {
        "cadence_s":            defaults.get("cadence_s", 5),
        "heartbeat_interval_s": defaults.get("heartbeat_interval_s", 30),
        "active_sensors":       {"ens160": True, "scd40": True, "aht": True, "pms5003": True},
        "sensor_params": {
            "scd40_altitude_m":   defaults.get("scd40_altitude_m", 15),
            "temp_offset_c":      defaults.get("temp_offset_c", 0.0),
            "ens160_comp_enable": defaults.get("ens160_comp_enable", True),
        },
    }
