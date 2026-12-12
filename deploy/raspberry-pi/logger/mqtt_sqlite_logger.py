#!/usr/bin/env python3
"""Subscribe to the chamber MQTT tree and record every sample in SQLite.

Fills the gap left by inventor-loco/idetic-atmospheric-chamber
orchestrator/src/orchestrator/logging/writer.py (HDF5 writer is still a stub).
The digital-twin recorder (idetic-atmospheric-chamber-gui/chamber_gui/recorder.py)
writes CSV + HDF5 with wall-clock UTC plus firmware boot ``ts``; this logger
does the same pairing, plus optional NTP ``unix_ts`` / raw ADC, in SQLite on
the Pi.

Payload convention (docs/07-mqtt-schema.md):

    chamber/m{N}/temps  {"ctrl": <float>, "array": [5], "ts": <int>, ...}

``ts`` is seconds since ESP32 boot in the production firmware. This logger
stores it as ``device_ts`` and always stamps ``recv_ts_utc`` / ``recv_ts_unix``
on arrival. If the publisher also sends ``unix_ts`` / ``unix_ts_ms`` (NTP),
those go in their own columns.

Usage on the Pi:

    python3 -m venv .venv && .venv/bin/pip install -r requirements.txt
    .venv/bin/python mqtt_sqlite_logger.py --host 127.0.0.1 --db chamber_samples.db
"""

from __future__ import annotations

import argparse
import json
import logging
import sqlite3
import sys
from datetime import datetime, timezone
from pathlib import Path

import paho.mqtt.client as mqtt

log = logging.getLogger("chamber-logger")

SCHEMA = """
CREATE TABLE IF NOT EXISTS samples (
    id            INTEGER PRIMARY KEY AUTOINCREMENT,
    recv_ts_utc   TEXT    NOT NULL,
    recv_ts_unix  REAL    NOT NULL,
    module_id     TEXT    NOT NULL,
    topic         TEXT    NOT NULL,
    sample_index  INTEGER NOT NULL,
    role          TEXT    NOT NULL,
    value         REAL,
    adc           INTEGER,
    volt          REAL,
    device_ts     INTEGER,
    unix_ts       INTEGER,
    unix_ts_ms    INTEGER,
    ntp_ok        INTEGER,
    unit          TEXT,
    raw_payload   TEXT    NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_samples_module_recv
    ON samples (module_id, recv_ts_unix);

CREATE TABLE IF NOT EXISTS status (
    id           INTEGER PRIMARY KEY AUTOINCREMENT,
    recv_ts_utc  TEXT    NOT NULL,
    recv_ts_unix REAL    NOT NULL,
    module_id    TEXT    NOT NULL,
    state        TEXT,
    pwm          REAL,
    fan_in       INTEGER,
    fan_out      INTEGER,
    uptime_s     INTEGER,
    rssi         INTEGER,
    fw           TEXT,
    raw_payload  TEXT    NOT NULL
);
"""


def connect_db(path: Path) -> sqlite3.Connection:
    conn = sqlite3.connect(path, check_same_thread=False)
    conn.execute("PRAGMA journal_mode=WAL;")
    conn.execute("PRAGMA synchronous=NORMAL;")
    conn.executescript(SCHEMA)
    _migrate_status_fans(conn)
    conn.commit()
    return conn


def _migrate_status_fans(conn: sqlite3.Connection) -> None:
    """Older databases stored one `fan` column. Split it into fan_in / fan_out."""
    cols = [row[1] for row in conn.execute("PRAGMA table_info(status)")]
    if "fan_in" not in cols:
        if "fan" in cols:
            conn.execute("ALTER TABLE status RENAME COLUMN fan TO fan_in")
        else:
            conn.execute("ALTER TABLE status ADD COLUMN fan_in INTEGER")
    if "fan_out" not in cols:
        conn.execute("ALTER TABLE status ADD COLUMN fan_out INTEGER")


def _num(value, cast=float):
    if value is None:
        return None
    try:
        return cast(value)
    except (TypeError, ValueError):
        return None


def rows_from_temps(module_id: str, topic: str, payload: dict, raw: str, recv: datetime) -> list[tuple]:
    recv_utc = recv.isoformat()
    recv_unix = recv.timestamp()
    device_ts = _num(payload.get("ts"), int)
    unix_ts = _num(payload.get("unix_ts"), int)
    unix_ts_ms = _num(payload.get("unix_ts_ms"), int)
    ntp_ok = payload.get("ntp_ok")
    ntp_flag = None if ntp_ok is None else int(bool(ntp_ok))
    unit = payload.get("unit")
    array = payload.get("array") or []
    adc = payload.get("adc") if isinstance(payload.get("adc"), list) else []
    volt = payload.get("volt") if isinstance(payload.get("volt"), list) else []

    def pack(index: int, role: str, value) -> tuple:
        adc_i = adc[index] if 0 <= index < len(adc) else None
        volt_i = volt[index] if 0 <= index < len(volt) else None
        if volt_i is None and role == "array" and unit == "V":
            volt_i = value
        return (
            recv_utc,
            recv_unix,
            module_id,
            topic,
            index,
            role,
            _num(value),
            _num(adc_i, int),
            _num(volt_i),
            device_ts,
            unix_ts,
            unix_ts_ms,
            ntp_flag,
            unit,
            raw,
        )

    sensors = payload.get("sensors")
    if isinstance(sensors, list):
        rows = []
        for i, item in enumerate(sensors):
            if not isinstance(item, dict):
                continue
            rows.append(pack(i, str(item.get("rom") or "rom"), item.get("c")))
        return rows
    rows = [pack(-1, "ctrl", payload.get("ctrl"))]
    for i, value in enumerate(array):
        rows.append(pack(i, "array", value))
    return rows


def insert_temps(conn: sqlite3.Connection, rows: list[tuple]) -> None:
    conn.executemany(
        """
        INSERT INTO samples (
            recv_ts_utc, recv_ts_unix, module_id, topic, sample_index, role,
            value, adc, volt, device_ts, unix_ts, unix_ts_ms, ntp_ok, unit,
            raw_payload
        ) VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)
        """,
        rows,
    )
    conn.commit()


def _flag(value):
    if value is None:
        return None
    return int(bool(value))


def insert_status(conn: sqlite3.Connection, module_id: str, payload: dict, raw: str, recv: datetime) -> None:
    conn.execute(
        """
        INSERT INTO status (
            recv_ts_utc, recv_ts_unix, module_id, state, pwm, fan_in, fan_out,
            uptime_s, rssi, fw, raw_payload
        ) VALUES (?,?,?,?,?,?,?,?,?,?,?)
        """,
        (
            recv.isoformat(),
            recv.timestamp(),
            module_id,
            payload.get("state"),
            _num(payload.get("pwm")),
            _flag(payload.get("fan_in")),
            _flag(payload.get("fan_out")),
            _num(payload.get("uptime_s"), int),
            _num(payload.get("rssi"), int),
            payload.get("fw"),
            raw,
        ),
    )
    conn.commit()


def parse_module(topic: str) -> tuple[str, str] | None:
    parts = topic.split("/")
    if len(parts) < 3 or parts[0] != "chamber":
        return None
    return parts[1], parts[2]


def build_client(args, conn: sqlite3.Connection) -> mqtt.Client:
    client = mqtt.Client(
        callback_api_version=mqtt.CallbackAPIVersion.VERSION2,
        client_id=args.client_id,
    )
    if args.username:
        client.username_pw_set(args.username, args.password or "")

    def on_connect(client, userdata, flags, reason_code, properties):
        failed = getattr(reason_code, "is_failure", None)
        if failed is None:
            failed = int(reason_code) != 0
        if failed:
            log.error("broker refused the connection: %s", reason_code)
            return
        client.subscribe("chamber/+/temps", qos=0)
        client.subscribe("chamber/+/status", qos=0)
        log.info("connected; subscribed to chamber/+/temps and chamber/+/status")

    def on_message(client, userdata, message):
        recv = datetime.now(timezone.utc)
        parsed = parse_module(message.topic)
        if parsed is None:
            return
        module_id, kind = parsed
        try:
            raw = message.payload.decode("utf-8")
            payload = json.loads(raw) if raw.strip() else {}
        except (UnicodeDecodeError, json.JSONDecodeError) as exc:
            log.warning("bad payload on %s: %s", message.topic, exc)
            return
        if not isinstance(payload, dict):
            log.warning("payload on %s is not a JSON object", message.topic)
            return
        if kind == "temps":
            rows = rows_from_temps(module_id, message.topic, payload, raw, recv)
            insert_temps(conn, rows)
            log.info(
                "%s %s ctrl=%s array=%s device_ts=%s unix_ts=%s",
                recv.strftime("%H:%M:%S"),
                module_id,
                payload.get("ctrl"),
                payload.get("array"),
                payload.get("ts"),
                payload.get("unix_ts"),
            )
        elif kind == "status":
            insert_status(conn, module_id, payload, raw, recv)

    client.on_connect = on_connect
    client.on_message = on_message
    return client


def print_summary(db: Path) -> None:
    conn = sqlite3.connect(db)
    print("samples by module and role:")
    for row in conn.execute(
        "SELECT module_id, role, COUNT(*), MIN(recv_ts_utc), MAX(recv_ts_utc) "
        "FROM samples GROUP BY module_id, role ORDER BY module_id, role"
    ):
        print("  ", row)
    print("latest 8 rows:")
    for row in conn.execute(
        "SELECT recv_ts_utc, module_id, role, sample_index, value, adc, "
        "device_ts, unix_ts FROM samples ORDER BY id DESC LIMIT 8"
    ):
        print("  ", row)
    conn.close()


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--host", default="127.0.0.1", help="broker address (the Pi itself)")
    parser.add_argument("--port", type=int, default=1883)
    parser.add_argument("--db", type=Path, default=Path("chamber_samples.db"))
    parser.add_argument("--client-id", default="chamber-sqlite-logger")
    parser.add_argument("--username", default=None)
    parser.add_argument("--password", default=None)
    parser.add_argument("--query", action="store_true", help="print a summary of an existing DB and exit")
    args = parser.parse_args(argv)

    logging.basicConfig(level=logging.INFO, format="%(asctime)s %(levelname)s %(message)s")

    if args.query:
        if not args.db.exists():
            log.error("no database at %s", args.db)
            return 1
        print_summary(args.db)
        return 0

    conn = connect_db(args.db)
    client = build_client(args, conn)
    try:
        client.connect(args.host, args.port, keepalive=30)
    except OSError as exc:
        log.error("cannot connect to %s:%s (%s)", args.host, args.port, exc)
        return 1

    log.info("logging to %s — Ctrl+C to stop", args.db.resolve())
    try:
        client.loop_forever()
    except KeyboardInterrupt:
        log.info("stopped")
    finally:
        client.disconnect()
        conn.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
