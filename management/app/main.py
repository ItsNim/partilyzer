# main.py — FastAPI application: MQTT bridge + heartbeat monitor + REST API.

import asyncio
import logging
import os

from contextlib import asynccontextmanager
from fastapi import FastAPI
from fastapi.responses import StreamingResponse
from fastapi.staticfiles import StaticFiles
import aiosqlite

from .db import init_db, get_db
from . import mqtt_handler, device_service
from .routers import devices, defaults

logging.basicConfig(level=logging.INFO)
log = logging.getLogger("main")

STATIC_DIR = os.path.join(os.path.dirname(__file__), "static")


# ---- MQTT callbacks (called from paho thread, dispatched to event loop) ------

async def _on_hello(uuid: str, firmware_version, capabilities) -> None:
    async with aiosqlite.connect(os.environ.get("DB_PATH", "data/devices.db")) as db:
        db.row_factory = aiosqlite.Row
        await device_service.register_or_update(db, uuid, firmware_version, capabilities)


async def _on_heartbeat(uuid: str) -> None:
    async with aiosqlite.connect(os.environ.get("DB_PATH", "data/devices.db")) as db:
        db.row_factory = aiosqlite.Row
        await device_service.record_heartbeat(db, uuid)


# ---- Background heartbeat monitor -------------------------------------------

async def _heartbeat_monitor() -> None:
    """Every 10 s, check all online devices for missed heartbeats."""
    while True:
        await asyncio.sleep(10)
        try:
            async with aiosqlite.connect(
                os.environ.get("DB_PATH", "data/devices.db")
            ) as db:
                db.row_factory = aiosqlite.Row
                await device_service.check_heartbeats(db)
        except Exception as exc:
            log.error("heartbeat monitor error: %s", exc)


# ---- App lifecycle -----------------------------------------------------------

@asynccontextmanager
async def lifespan(app: FastAPI):
    await init_db()
    loop = asyncio.get_running_loop()
    mqtt_handler.start(loop, _on_hello, _on_heartbeat)
    monitor_task = asyncio.create_task(_heartbeat_monitor())
    try:
        yield
    finally:
        monitor_task.cancel()
        mqtt_handler.stop()


app = FastAPI(title="Sensor Management", lifespan=lifespan)

app.include_router(devices.router)
app.include_router(defaults.router)


@app.get("/readings", tags=["readings"])
def get_readings():
    """Latest sensor reading per location, as published to esp32/env_sensor/#."""
    return mqtt_handler.get_readings()


@app.get("/stream", tags=["readings"])
async def stream_readings():
    """SSE stream — pushes a JSON event whenever a sensor reading arrives."""
    q: asyncio.Queue = asyncio.Queue()
    mqtt_handler.add_sse_client(q)

    async def gen():
        try:
            while True:
                data = await q.get()
                yield f"data: {data}\n\n"
        except asyncio.CancelledError:
            pass
        finally:
            mqtt_handler.remove_sse_client(q)

    return StreamingResponse(
        gen(),
        media_type="text/event-stream",
        headers={"Cache-Control": "no-cache", "X-Accel-Buffering": "no"},
    )


if os.path.isdir(STATIC_DIR):
    app.mount("/", StaticFiles(directory=STATIC_DIR, html=True), name="static")
