"""Telemetry and command payload models (PROJECT_SEED §7).

Pydantic models give us validation on the wire boundary and a typed mirror of
each module's last-known state.
"""

from __future__ import annotations

from typing import Literal

from pydantic import BaseModel, Field

State = Literal["OFF", "ON", "FAULT"]


class RomTemp(BaseModel):
    rom: str
    c: float


class Temps(BaseModel):
    """`chamber/m{N}/temps` payload. Every DS18B20, tagged by ROM."""

    sensors: list[RomTemp] = Field(default_factory=list)
    ts: int


class Relays(BaseModel):
    """Logical coil states. True means the coil is on (active-low GPIO at GND)."""

    spare: bool = False
    inlet: bool = False
    outlet: bool = False
    heater: bool = False


class Status(BaseModel):
    """`chamber/m{N}/state` payload (retained)."""

    state: State
    duty: float = Field(ge=0.0, le=1.0, default=0.0)
    pwm: float = Field(ge=0.0, le=1.0, default=0.0)
    relays: Relays = Field(default_factory=Relays)
    fan_in: bool = False
    fan_out: bool = False
    relay_spare: bool = False
    relay_heater: bool = False
    relay4: Literal["off", "warmup", "on", "holdoff"] = "off"
    pending_duty: float = Field(ge=0.0, le=1.0, default=0.0)
    relay4_closures: int = Field(ge=0, default=0)
    relay4_wait_min_off: bool = False
    faults: list[str] = Field(default_factory=list)
    uptime_s: int
    rssi: int
    fw: str | None = None
    limits_clamped: bool = False


class Fault(BaseModel):
    """`chamber/m{N}/fault` payload."""

    code: str
    value: float
    ts: int


# --- Commands ----------------------------------------------------------------
class HeaterCmd(BaseModel):
    duty: float = Field(ge=0.0, le=1.0)


class LimitsCmd(BaseModel):
    hard_temp_max_c: float | None = None
    max_duty: float | None = None
    max_heater_on_ms: int | None = None
    heartbeat_timeout_ms: int | None = None
    sensor_loss_timeout_ms: int | None = None
    supply_warmup_ms: int | None = None
    relay_min_off_ms: int | None = None
    relay_holdoff_ms: int | None = None


class FanCmd(BaseModel):
    on: bool


class PurgeCmd(BaseModel):
    duration_s: int = 60
    settle_s: int = 30


class PidGains(BaseModel):
    kp: float
    ki: float
    kd: float


class ConfigCmd(BaseModel):
    pid: PidGains
    limits: dict[str, float] = Field(default_factory=dict)


OtaPhase = Literal[
    "STARTED", "DOWNLOADING", "SUCCESS", "FAILED", "REJECTED",
]


class OtaCmd(BaseModel):
    """`chamber/m{N}/cmd/ota` payload — the image for a module to pull."""

    url: str
    version: str
    md5: str
    size: int


class OtaStatus(BaseModel):
    """`chamber/m{N}/ota` payload — progress/result reported by the module."""

    phase: OtaPhase
    progress: int = 0           # 0..100
    version: str = ""           # target version of the in-flight update
    error: str | None = None


class ModuleSnapshot(BaseModel):
    """Last-known full state of one module, held in memory by the manager."""

    module_id: str
    temps: Temps | None = None
    status: Status | None = None
    last_fault: Fault | None = None
    last_ota: OtaStatus | None = None
    online: bool = False

    @property
    def fw(self) -> str | None:
        return self.status.fw if self.status else None
