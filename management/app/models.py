# models.py — Pydantic request/response models.

from typing import Any, Optional
from pydantic import BaseModel


class Capabilities(BaseModel):
    ens160:  bool
    scd40:   bool
    aht:     bool
    pms5003: bool


class ActiveSensors(BaseModel):
    ens160:  Optional[bool] = None
    scd40:   Optional[bool] = None
    aht:     Optional[bool] = None
    pms5003: Optional[bool] = None


class SensorParams(BaseModel):
    scd40_altitude_m:   Optional[int]   = None
    temp_offset_c:      Optional[float] = None
    ens160_comp_enable: Optional[bool]  = None


class DeviceConfigUpdate(BaseModel):
    """Fields accepted by PUT /devices/{uuid}."""
    name:                 Optional[str]           = None
    location:             Optional[str]           = None
    cadence_s:            Optional[float]         = None
    active_sensors:       Optional[ActiveSensors] = None
    sensor_params:        Optional[SensorParams]  = None
    heartbeat_interval_s: Optional[int]           = None


class DeviceSummary(BaseModel):
    uuid:             str
    name:             str
    online:           bool
    last_seen:        Optional[float] = None
    firmware_version: Optional[str]  = None
    location:         Optional[str]  = None


class DeviceDetail(DeviceSummary):
    first_seen:        float
    last_heartbeat:    Optional[float]
    firmware_version:  Optional[str]
    capabilities:      Optional[dict]
    config:            dict


class DefaultsUpdate(BaseModel):
    """Arbitrary key→value pairs for config defaults."""
    updates: dict[str, Any]
