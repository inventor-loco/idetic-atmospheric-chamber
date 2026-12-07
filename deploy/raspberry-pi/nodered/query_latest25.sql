-- Últimas 25 filas. recv_ts_unix está en segundos UTC.
-- Equivalente en milisegundos (convenio del Bloque II): recv_ts_unix * 1000.
SELECT id, recv_ts_utc, module_id, role, sample_index,
       value, adc, volt, unit, device_ts, unix_ts,
       (recv_ts_unix * 1000) AS recv_ts_unix_ms
FROM samples
ORDER BY id DESC
LIMIT 25;
