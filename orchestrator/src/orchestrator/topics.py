"""MQTT topic schema — the single source of truth, mirrors PROJECT_SEED §7.

The firmware (firmware/esp32-module/src/mqtt_client.cpp) must stay in sync with
this module. Module IDs are ``m1`` … ``m5``.
"""

from __future__ import annotations

MODULE_IDS = [f"m{n}" for n in range(1, 6)]

# --- ESP32 -> Pi (telemetry) -------------------------------------------------
def temps(module_id: str) -> str:
    return f"chamber/{module_id}/temps"


def status(module_id: str) -> str:
    return f"chamber/{module_id}/status"


def fault(module_id: str) -> str:
    return f"chamber/{module_id}/fault"


def ota(module_id: str) -> str:
    """OTA progress/result reported by the module."""
    return f"chamber/{module_id}/ota"


# --- Pi -> ESP32 (commands) --------------------------------------------------
def cmd_heater(module_id: str) -> str:
    return f"chamber/{module_id}/cmd/heater"


def cmd_fan_in(module_id: str) -> str:
    """Inlet fans: mix gases inside the chamber."""
    return f"chamber/{module_id}/cmd/fan_in"


def cmd_fan_out(module_id: str) -> str:
    """Outlet fans: clear-up / discharge gases."""
    return f"chamber/{module_id}/cmd/fan_out"


def cmd_spare(module_id: str) -> str:
    return f"chamber/{module_id}/cmd/spare"


def cmd_heartbeat(module_id: str) -> str:
    return f"chamber/{module_id}/cmd/heartbeat"


def cmd_limits(module_id: str) -> str:
    return f"chamber/{module_id}/cmd/limits"


def cmd_reset_fault(module_id: str) -> str:
    return f"chamber/{module_id}/cmd/reset_fault"


def cmd_stop(module_id: str) -> str:
    return f"chamber/{module_id}/cmd/stop"


def cmd_ota(module_id: str) -> str:
    """Trigger an OTA pull. No broadcast equivalent — OTA rolls out per module,
    sequentially, so a bad image can never brick all five at once."""
    return f"chamber/{module_id}/cmd/ota"


# --- Broadcast ---------------------------------------------------------------
ALL_STOP = "chamber/all/cmd/stop"
ALL_HEARTBEAT = "chamber/all/cmd/heartbeat"

# Subscription wildcard covering all telemetry from all modules.
TELEMETRY_WILDCARD = "chamber/+/+"

# QoS policy (PROJECT_SEED §7): commands reliable, telemetry fire-and-forget.
QOS_COMMAND = 1
QOS_TELEMETRY = 0
