# device_service.py — business logic for device registration, config push, heartbeats.

import asyncio
import json
import logging
import time
from typing import Optional

import aiosqlite

from . import mqtt_handler
from .db import build_default_config, get_defaults

log = logging.getLogger("device_service")


def config_topic(uuid: str) -> str:
    return f"esp32/devices/{uuid}/config"


async def register_or_update(
    db: aiosqlite.Connection,
    uuid: str,
    firmware_version: Optional[str],
    capabilities: Optional[dict],
) -> None:
    """Insert new device or update existing one, then push stored config."""
    now = time.time()

    row = await (await db.execute("SELECT uuid FROM devices WHERE uuid=?", (uuid,))).fetchone()

    if row is None:
        # New device — build default config
        cfg = await build_default_config(db)
        await db.execute(
            """INSERT INTO devices
               (uuid, name, first_seen, last_seen, online, firmware_version, capabilities, config)
               VALUES (?,?,?,?,1,?,?,?)""",
            (uuid, uuid, now, now,
             firmware_version,
             json.dumps(capabilities) if capabilities else None,
             json.dumps(cfg)),
        )
        log.info("Registered new device %s", uuid)
    else:
        await db.execute(
            """UPDATE devices
               SET last_seen=?, online=1, firmware_version=?, capabilities=?
               WHERE uuid=?""",
            (now,
             firmware_version,
             json.dumps(capabilities) if capabilities else None,
             uuid),
        )

    await db.commit()
    await push_config(db, uuid)


async def push_config(db: aiosqlite.Connection, uuid: str) -> None:
    """Publish stored config as a retained MQTT message."""
    row = await (await db.execute(
        "SELECT config FROM devices WHERE uuid=?", (uuid,)
    )).fetchone()
    if not row:
        return
    mqtt_handler.publish(config_topic(uuid), row["config"], qos=1, retain=True)
    log.debug("Pushed config to %s", uuid)


async def record_heartbeat(db: aiosqlite.Connection, uuid: str) -> None:
    now = time.time()
    await db.execute(
        "UPDATE devices SET last_heartbeat=?, last_seen=?, online=1 WHERE uuid=?",
        (now, now, uuid),
    )
    await db.commit()


async def check_heartbeats(db: aiosqlite.Connection) -> None:
    """Mark devices offline if they have missed too many heartbeats."""
    defaults = await get_defaults(db)
    interval     = float(defaults.get("heartbeat_interval_s", 30))
    miss_limit   = int(defaults.get("heartbeat_miss_limit",   3))
    threshold    = interval * miss_limit
    now          = time.time()

    cursor = await db.execute(
        "SELECT uuid, last_heartbeat FROM devices WHERE online=1"
    )
    rows = await cursor.fetchall()
    for row in rows:
        lh = row["last_heartbeat"]
        if lh is None or (now - lh) > threshold:
            await db.execute(
                "UPDATE devices SET online=0 WHERE uuid=?", (row["uuid"],)
            )
            log.info("Device %s marked offline (missed heartbeats)", row["uuid"])
    await db.commit()
