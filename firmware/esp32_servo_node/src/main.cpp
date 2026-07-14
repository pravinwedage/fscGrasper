// fscGrasper ESP32 servo-gripper firmware.
//
// Runs a TCP server (the ROS2-side bridge node is the client) speaking
// newline-delimited JSON. See docs/architecture.md for the protocol and
// docs/wiring.md before connecting any hardware.
//
// Boot safety: the servo is NOT attached until the first valid command
// arrives (attach()+write() happen atomically in moveTo()), because
// calling attach() alone can start PWM at a default duty cycle on some
// ESP32Servo versions -- see docs/architecture.md.

#include <ArduinoJson.h>
#include <ESP32Servo.h>
#include <Preferences.h>
#include <WiFi.h>

#include "config.h"
#include "wifi_credentials.h"

namespace {

WiFiServer server(TCP_PORT);
WiFiClient active_client;
Servo servo;
Preferences prefs;

bool servo_attached = false;
uint16_t current_pulse_us = 0;
String state = "idle";
String line_buffer;
unsigned long last_status_ms = 0;

uint16_t grasp_us;
uint16_t release_us;
uint16_t min_us;
uint16_t max_us;

void loadCalibration() {
  prefs.begin(NVS_NAMESPACE, /*readOnly=*/false);
  grasp_us = prefs.getUShort("grasp_us", 1000);
  release_us = prefs.getUShort("release_us", 2000);
  min_us = prefs.getUShort("min_us", ABSOLUTE_MIN_US);
  max_us = prefs.getUShort("max_us", ABSOLUTE_MAX_US);
}

void saveCalibration() {
  prefs.putUShort("grasp_us", grasp_us);
  prefs.putUShort("release_us", release_us);
  prefs.putUShort("min_us", min_us);
  prefs.putUShort("max_us", max_us);
}

// Tier 2 (requested envelope) must always be a subset of Tier 1 (this
// firmware's own absolute hardware bounds) -- defense in depth alongside
// the bridge's independent check. See docs/calibration.md.
bool validateCalibration(uint16_t g, uint16_t r, uint16_t mn, uint16_t mx) {
  if (mn < ABSOLUTE_MIN_US || mx > ABSOLUTE_MAX_US || mn >= mx) {
    return false;
  }
  if (g < mn || g > mx || r < mn || r > mx) {
    return false;
  }
  return true;
}

void moveTo(uint16_t pulse_us) {
  if (!servo_attached) {
    servo.setPeriodHertz(50);
    servo.attach(SERVO_PIN, ABSOLUTE_MIN_US, ABSOLUTE_MAX_US);
    servo_attached = true;
  }
  servo.writeMicroseconds(pulse_us);
  current_pulse_us = pulse_us;
}

void sendStatus() {
  if (!active_client || !active_client.connected()) {
    return;
  }
  JsonDocument doc;
  doc["pulse_us"] = current_pulse_us;
  doc["state"] = state;
  doc["grasp_us"] = grasp_us;
  doc["release_us"] = release_us;
  doc["min_us"] = min_us;
  doc["max_us"] = max_us;
  doc["calibration_valid"] = true;
  doc["uptime_ms"] = millis();

  String out;
  serializeJson(doc, out);
  active_client.println(out);
}

// Only "calibrate" acks -- other commands stay silent so they can never be
// mistaken for a pending calibrate ack on the bridge side (see
// Esp32BridgeNode::onTcpLine, which resolves the calibrate wait on any
// line containing an "ack" key).
void sendAck(const char * cmd_name, bool ok) {
  if (!active_client || !active_client.connected()) {
    return;
  }
  JsonDocument doc;
  doc["ack"] = cmd_name;
  doc["ok"] = ok;
  String out;
  serializeJson(doc, out);
  active_client.println(out);
}

void handleLine(const String & line) {
  JsonDocument doc;
  if (deserializeJson(doc, line) != DeserializationError::Ok) {
    return;
  }
  const String cmd = doc["cmd"] | "";

  if (cmd == "grasp") {
    moveTo(grasp_us);
    state = "grasped";
  } else if (cmd == "release") {
    moveTo(release_us);
    state = "released";
  } else if (cmd == "set_pulse") {
    uint16_t us = doc["us"] | current_pulse_us;
    us = constrain(us, ABSOLUTE_MIN_US, ABSOLUTE_MAX_US);
    moveTo(us);
    state = "moving";
  } else if (cmd == "calibrate") {
    const uint16_t req_grasp = doc["grasp_us"] | grasp_us;
    const uint16_t req_release = doc["release_us"] | release_us;
    const uint16_t req_min = doc["min_us"] | min_us;
    const uint16_t req_max = doc["max_us"] | max_us;
    const bool ok = validateCalibration(req_grasp, req_release, req_min, req_max);
    if (ok) {
      grasp_us = req_grasp;
      release_us = req_release;
      min_us = req_min;
      max_us = req_max;
      saveCalibration();
    }
    sendAck("calibrate", ok);
  }
  // "ping" and unknown commands are intentionally ignored; the periodic
  // status broadcast already serves as a connection heartbeat.
}

void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting to WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  Serial.print("WiFi connected, IP: ");
  Serial.println(WiFi.localIP());
}

void acceptClientIfAny() {
  if (!server.hasClient()) {
    return;
  }
  WiFiClient new_client = server.available();
  if (active_client && active_client.connected()) {
    // Single-controller policy: a new connection replaces the old one
    // rather than being queued/rejected, so a stuck GUI session can't
    // permanently lock out a fresh one.
    active_client.stop();
  }
  active_client = new_client;
  active_client.setNoDelay(true);
  line_buffer = "";
  sendStatus();  // immediate status on connect, ahead of the periodic tick
}

void serviceActiveClient() {
  if (!active_client || !active_client.connected()) {
    return;
  }
  while (active_client.available()) {
    const char c = static_cast<char>(active_client.read());
    if (c == '\n') {
      if (line_buffer.length() > 0) {
        handleLine(line_buffer);
      }
      line_buffer = "";
    } else if (c != '\r') {
      line_buffer += c;
    }
  }

  if (millis() - last_status_ms >= STATUS_INTERVAL_MS) {
    sendStatus();
    last_status_ms = millis();
  }
}

}  // namespace

void setup() {
  Serial.begin(115200);
  loadCalibration();
  connectWiFi();
  server.begin();
  Serial.printf("TCP server listening on port %d\n", TCP_PORT);
}

void loop() {
  acceptClientIfAny();
  serviceActiveClient();
}
