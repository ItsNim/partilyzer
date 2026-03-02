# routers/defaults.py — /config/defaults endpoints.

from typing import Any

from fastapi import APIRouter, Depends
import aiosqlite

from ..db import get_db, get_defaults

router = APIRouter(prefix="/config/defaults", tags=["defaults"])


@router.get("")
async def list_defaults(db: aiosqlite.Connection = Depends(get_db)) -> dict[str, Any]:
    result = await get_defaults(db)
    await db.close()
    return result


@router.put("")
async def update_defaults(
    updates: dict[str, Any],
    db: aiosqlite.Connection = Depends(get_db),
) -> dict[str, Any]:
    for key, value in updates.items():
        await db.execute(
            "INSERT INTO config_defaults(key, value) VALUES(?,?) "
            "ON CONFLICT(key) DO UPDATE SET value=excluded.value",
            (key, str(value)),
        )
    await db.commit()
    result = await get_defaults(db)
    await db.close()
    return result
