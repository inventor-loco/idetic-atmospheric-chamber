#include "mqtt_client.h"
#include "board_config.h"
#include "safety.h"
#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>

namespace {
WiFiClient net;
PubSubClient mqtt(net);

String base() { return String("chamber/") + MODULE_ID; }

MqttClient* g_self = nullptr;

void readLimit(const JsonDocument& doc, const char* key, bool& has, float& out) {
  if (doc[key].isNull()) return;
  has = true;
  out = doc[key].as<float>();
}

void readLimitMs(const JsonDocument& doc, const char* key, bool& has, uint32_t& out) {
  if (doc[key].isNull()) return;
  has = true;
  out = doc[key].as<uint32_t>();
}

Command decode(const String& topic, const JsonDocument& doc) {
  Command c;
  if (topic.endsWith("/cmd/heater")) {
    c.type = Command::HEATER;
    c.duty = doc["duty"] | 0.0f;
  } else if (topic.endsWith("/cmd/fan_in")) {
    c.type = Command::FAN_IN;
    c.relay_on = doc["on"] | false;
  } else if (topic.endsWith("/cmd/fan_out")) {
    c.type = Command::FAN_OUT;
    c.relay_on = doc["on"] | false;
  } else if (topic.endsWith("/cmd/spare")) {
    c.type = Command::SPARE;
    c.relay_on = doc["on"] | false;
  } else if (topic.endsWith("/cmd/heartbeat")) {
    c.type = Command::HEARTBEAT;
  } else if (topic.endsWith("/cmd/reset_fault")) {
    c.type = Command::RESET_FAULT;
  } else if (topic.endsWith("/cmd/limits")) {
    c.type = Command::LIMITS;
    readLimit(doc, "hard_temp_max_c", c.limits.has_temp, c.limits.temp_max_c);
    readLimit(doc, "max_duty", c.limits.has_duty, c.limits.max_duty);
    readLimitMs(doc, "max_heater_on_ms", c.limits.has_on_ms, c.limits.max_heater_on_ms);
    readLimitMs(doc, "heartbeat_timeout_ms", c.limits.has_heartbeat,
                c.limits.heartbeat_timeout_ms);
    readLimitMs(doc, "sensor_loss_timeout_ms", c.limits.has_sensor_loss,
                c.limits.sensor_loss_timeout_ms);
    readLimitMs(doc, "supply_warmup_ms", c.limits.has_warmup, c.limits.supply_warmup_ms);
    readLimitMs(doc, "relay_min_off_ms", c.limits.has_min_off, c.limits.relay_min_off_ms);
    readLimitMs(doc, "relay_holdoff_ms", c.limits.has_holdoff, c.limits.relay_holdoff_ms);
  } else if (topic.endsWith("/cmd/stop")) {
    c.type = Command::STOP;
  } else if (topic.endsWith("/cmd/ota")) {
    c.type = Command::OTA;
    c.ota_url = String(doc["url"] | "");
    c.ota_md5 = String(doc["md5"] | "");
    c.ota_version = String(doc["version"] | "");
    c.ota_size = doc["size"] | 0;
  }
  return c;
}

void romHex(const uint8_t rom[8], char out[17]) {
  static const char* hexd = "0123456789abcdef";
  for (int i = 0; i < 8; ++i) {
    out[i * 2] = hexd[rom[i] >> 4];
    out[i * 2 + 1] = hexd[rom[i] & 0x0f];
  }
  out[16] = '\0';
}
}  // namespace

void MqttClient::begin(CommandHandler on_command) {
  g_self = this;
  on_command_ = std::move(on_command);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setBufferSize(768);
  mqtt.setCallback([](char* topic, uint8_t* payload, unsigned int len) {
    if (!g_self) return;
    JsonDocument doc;
    if (deserializeJson(doc, payload, len)) return;
    Command c = decode(String(topic), doc);
    if (c.type != Command::NONE && g_self->on_command_) g_self->on_command_(c);
  });
}

void MqttClient::reconnect_() {
  if (WiFi.status() != WL_CONNECTED) return;
  if (mqtt.connect(MODULE_ID)) subscribe_();
}

void MqttClient::subscribe_() {
  String t = base() + "/cmd/+";
  mqtt.subscribe(t.c_str(), 1);
  mqtt.subscribe("chamber/all/cmd/+", 1);
}

void MqttClient::loop() {
  if (!mqtt.connected()) {
    static uint32_t last_try = 0;
    if (millis() - last_try > 2000) {
      last_try = millis();
      reconnect_();
    }
  }
  mqtt.loop();
}

bool MqttClient::connected() const { return mqtt.connected(); }

// One object on chamber/m{N}/temps, not a topic per ROM. The array length is
// the number of sensors that returned a reading. It is not padded.
void MqttClient::publishTemps(const SensorReadings& r, uint32_t ts) {
  JsonDocument doc;
  JsonArray sensors = doc["sensors"].to<JsonArray>();
  for (int i = 0; i < r.count; ++i) {
    if (!r.sample[i].ok) continue;
    JsonObject o = sensors.add<JsonObject>();
    char rom[17];
    romHex(r.sample[i].rom, rom);
    o["rom"] = rom;
    o["c"] = r.sample[i].c;
  }
  doc["ts"] = ts;
  char buf[512];
  size_t n = serializeJson(doc, buf, sizeof(buf));
  String t = base() + "/temps";
  mqtt.publish(t.c_str(), reinterpret_cast<uint8_t*>(buf), n, false);
}

void MqttClient::publishState(const StatusReport& s) {
  JsonDocument doc;
  doc["state"] = s.state;
  doc["duty"] = s.duty;
  doc["pwm"] = s.duty;
  doc["pending_duty"] = s.pending_duty;
  doc["relay4"] = s.relay4 ? s.relay4 : "off";
  doc["relay4_closures"] = s.relay4_closures;
  doc["relay4_wait_min_off"] = s.relay4_wait_min_off;
  // Logical true: the coil is on, so the active-low GPIO is driven to GND.
  // Key names match the GUI parser: spare, inlet, outlet, heater.
  JsonObject relays = doc["relays"].to<JsonObject>();
  relays["spare"] = s.relay_spare;
  relays["inlet"] = s.fan_in;
  relays["outlet"] = s.fan_out;
  relays["heater"] = s.relay_heater;
  doc["fan_in"] = s.fan_in;
  doc["fan_out"] = s.fan_out;
  doc["relay_spare"] = s.relay_spare;
  doc["relay_heater"] = s.relay_heater;
  JsonArray faults = doc["faults"].to<JsonArray>();
  const uint32_t bits[] = {FAULT_OVERTEMP, FAULT_HEARTBEAT, FAULT_SENSOR_LOSS, FAULT_ON_TIME};
  for (uint32_t bit : bits) {
    if (s.faults & bit) faults.add(faultBitName(bit));
  }
  doc["uptime_s"] = s.uptime_s;
  doc["rssi"] = s.rssi;
  doc["fw"] = CHAMBER_FW_VERSION;
  doc["limits_clamped"] = s.limits_clamped;
  char buf[768];
  size_t n = serializeJson(doc, buf, sizeof(buf));
  String t = base() + "/state";
  mqtt.publish(t.c_str(), reinterpret_cast<uint8_t*>(buf), n, true);
}

void MqttClient::publishFault(const char* code, float value, uint32_t ts) {
  JsonDocument doc;
  doc["code"] = code;
  doc["value"] = value;
  doc["ts"] = ts;
  char buf[128];
  size_t n = serializeJson(doc, buf, sizeof(buf));
  String t = base() + "/fault";
  mqtt.publish(t.c_str(), reinterpret_cast<uint8_t*>(buf), n, false);
}

void MqttClient::publishOta(const char* phase, int progress, const char* err,
                            const char* version) {
  JsonDocument doc;
  doc["phase"] = phase;
  doc["progress"] = progress;
  doc["version"] = version;
  if (err && err[0]) doc["error"] = err;
  char buf[192];
  size_t n = serializeJson(doc, buf, sizeof(buf));
  String t = base() + "/ota";
  mqtt.publish(t.c_str(), reinterpret_cast<uint8_t*>(buf), n, false);
  mqtt.loop();
}
