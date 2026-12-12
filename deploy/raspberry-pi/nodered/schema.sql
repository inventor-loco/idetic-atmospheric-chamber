-- Esquema compartido con deploy/raspberry-pi/logger/mqtt_sqlite_logger.py
-- Una fila por lectura: ctrl (sample_index = -1) o elemento del array (0..4).
-- Las columnas no se han cambiado, para que el logger Python y Node-RED
-- sean intercambiables. WAL, como en el logger y en el criterio P6 del Bloque II.
-- Atención: recv_ts_unix está en segundos UTC (tiempo Unix). En la guía del
-- Bloque II la recepción se expresa en milisegundos; multiplique por 1000
-- si necesita esa unidad (recv_ts_unix * 1000).

PRAGMA journal_mode=WAL;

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
