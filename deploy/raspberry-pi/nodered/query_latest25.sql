SELECT id, recv_ts_utc, module_id, role, sample_index,
       value, adc, volt, unit, device_ts, unix_ts
FROM samples
ORDER BY id DESC
LIMIT 25;
