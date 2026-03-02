# routers/devices.py — /devices endpoints.

import json
from typing import List

from fastapi import APIRouter, Depends, HTTPException
import aiosqlite

from ..db import get_db
from ..models import DeviceConfigUpdate, DeviceDetail, DeviceSummary
from .. import device_service

router = APIRouter(prefix="/devices", tags=["devices"])


@router.get("", response_model=List[DeviceSummary])
async def list_devices(db: aiosqlite.Connection = Depends(get_db)):
    cursor = await db.execute(
        "SELECT uuid, name, online, last_seen, firmware_version, config FROM devices ORDER BY last_seen DESC"
    )
    rows = await cursor.fetchall()
    await db.close()
    return [
        DeviceSummary(
            uuid=r["uuid"],
            name=r["name"],
            online=bool(r["online"]),
            last_seen=r["last_seen"],
            firmware_version=r["firmware_version"],
            location=json.loads(r["config"]).get("location") if r["config"] else None,
        )
        for r in rows
    ]


@router.get("/{uuid}", response_model=DeviceDetail)
async def get_device(uuid: str, db: aiosqlite.Connection = Depends(get_db)):
    row = await (await db.execute(
        "SELECT * FROM devices WHERE uuid=?", (uuid,)
    )).fetchone()
    await db.close()
    if not row:
        raise HTTPException(status_code=404, detail="device not found")
    cfg = json.loads(row["config"])
    return DeviceDetail(
        uuid=row["uuid"],
        name=row["name"],
        online=bool(row["online"]),
        last_seen=row["last_seen"],
        first_seen=row["first_seen"],
        last_heartbeat=row["last_heartbeat"],
        firmware_version=row["firmware_version"],
        location=cfg.get("location"),
        capabilities=json.loads(row["capabilities"]) if row["capabilities"] else None,
        config=cfg,
    )


@router.put("/{uuid}", response_model=DeviceDetail)
async def update_device(
    uuid: str,
    body: DeviceConfigUpdate,
    db: aiosqlite.Connection = Depends(get_db),
):
    row = await (await db.execute(
        "SELECT * FROM devices WHERE uuid=?", (uuid,)
    )).fetchone()
    if not row:
        raise HTTPException(status_code=404, detail="device not found")

    updates: dict = {}
    cfg: dict = json.loads(row["config"])

    if body.name is not None:
        updates["name"] = body.name
    if body.location is not None:
        cfg["location"] = body.location
    if body.cadence_s is not None:
        cfg["cadence_s"] = body.cadence_s
    if body.heartbeat_interval_s is not None:
        cfg["heartbeat_interval_s"] = body.heartbeat_interval_s
    if body.active_sensors is not None:
        cfg.setdefault("active_sensors", {})
        for field, val in body.active_sensors.model_dump(exclude_none=True).items():
            cfg["active_sensors"][field] = val
    if body.sensor_params is not None:
        cfg.setdefault("sensor_params", {})
        for field, val in body.sensor_params.model_dump(exclude_none=True).items():
            cfg["sensor_params"][field] = val

    updates["config"] = json.dumps(cfg)

    set_clause = ", ".join(f"{k}=?" for k in updates)
    await db.execute(
        f"UPDATE devices SET {set_clause} WHERE uuid=?",
        (*updates.values(), uuid),
    )
    await db.commit()

    await device_service.push_config(db, uuid)

    updated = await (await db.execute(
        "SELECT * FROM devices WHERE uuid=?", (uuid,)
    )).fetchone()
    await db.close()
    return DeviceDetail(
        uuid=updated["uuid"],
        name=updated["name"],
        online=bool(updated["online"]),
        last_seen=updated["last_seen"],
        first_seen=updated["first_seen"],
        last_heartbeat=updated["last_heartbeat"],
        firmware_version=updated["firmware_version"],
        capabilities=json.loads(updated["capabilities"]) if updated["capabilities"] else None,
        config=json.loads(updated["config"]),
    )


@router.post("/{uuid}/push")
async def push_config(uuid: str, db: aiosqlite.Connection = Depends(get_db)):
    row = await (await db.execute(
        "SELECT uuid FROM devices WHERE uuid=?", (uuid,)
    )).fetchone()
    if not row:
        raise HTTPException(status_code=404, detail="device not found")
    await device_service.push_config(db, uuid)
    await db.close()
    return {"status": "pushed"}
