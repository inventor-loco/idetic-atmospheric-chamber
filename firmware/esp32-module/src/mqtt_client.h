// mqtt_client.h — WiFi + MQTT. Topic list: docs/ARCHITECTURE.md and PROJECT_SEED §7.
#pragma once
#include <Arduino.h>
#include <stdint.h>
#include <functional>
#include "sensors.h"
#include "safety_policy.h"

struct Command {
  enum Type {
    NONE, HEATER, FAN_IN, FAN_OUT, SPARE, HEARTBEAT, RESET_FAULT, LIMITS, STOP, OTA
  } type = NONE;
  float duty = 0.0f;
  bool relay_on = false;
  LimitRequest limits = {};
  String ota_url;
  String ota_md5;
  String ota_version;
  size_t ota_size = 0;
};

struct StatusReport {
  const char* state;
  float duty;
  float pending_duty;
  const char* relay4;
  uint32_t relay4_closures;
  bool relay4_wait_min_off;
  bool fan_in;
  bool fan_out;
  bool relay_spare;
  bool relay_heater;
  uint32_t faults;
  uint32_t uptime_s;
  int rssi;
  bool limits_clamped;
};

class MqttClient {
 public:
  using CommandHandler = std::function<void(const Command&)>;

  void begin(CommandHandler on_command);
  void loop();
  bool connected() const;

  void publishTemps(const SensorReadings& r, uint32_t ts);
  void publishStatus(const StatusReport& s);
  void publishFault(const char* code, float value, uint32_t ts);
  void publishOta(const char* phase, int progress, const char* err, const char* version);

 private:
  void reconnect_();
  void subscribe_();

  CommandHandler on_command_;
};
