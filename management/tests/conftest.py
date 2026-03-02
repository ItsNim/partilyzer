# conftest.py — shared fixtures for management service tests.
#
# Uses a per-test temporary SQLite file (pytest's tmp_path) so all connections
# within a test share the same DB state.  MQTT is mocked so no broker is needed.

import os
import sys
from unittest.mock import patch

import pytest
import pytest_asyncio
from httpx import AsyncClient, ASGITransport

sys.path.insert(0, os.path.dirname(os.path.dirname(__file__)))


@pytest.fixture(scope="function", autouse=True)
def tmp_db(tmp_path):
    """
    Patch DB_PATH to a per-test temp file for both the module-level constant
    (used by get_db / init_db) and the env var (used by main.py callbacks).
    """
    db_file = str(tmp_path / "test.db")
    with patch("app.db.DB_PATH", db_file), \
         patch.dict(os.environ, {"DB_PATH": db_file}):
        yield db_file


@pytest.fixture(scope="function")
def mock_mqtt():
    """Patch mqtt_handler so tests never need a broker."""
    with patch("app.mqtt_handler.start"), \
         patch("app.mqtt_handler.stop"), \
         patch("app.mqtt_handler.publish") as mock_pub:
        yield mock_pub


@pytest_asyncio.fixture(scope="function")
async def api(mock_mqtt, tmp_db):
    """Async HTTP client against the FastAPI app.
    Manually init DB — ASGITransport does not trigger the ASGI lifespan."""
    from app.db import init_db
    from app.main import app
    await init_db()
    async with AsyncClient(
        transport=ASGITransport(app=app), base_url="http://test"
    ) as ac:
        yield ac


@pytest_asyncio.fixture(scope="function")
async def db():
    """
    Direct aiosqlite connection to the patched DB file (already initialised
    by init_db via the lifespan).  Use this for service-layer tests.
    """
    import aiosqlite
    from app.db import DB_PATH, init_db

    await init_db()     # create schema + seed defaults
    conn = await aiosqlite.connect(DB_PATH)
    conn.row_factory = aiosqlite.Row
    yield conn
    await conn.close()
