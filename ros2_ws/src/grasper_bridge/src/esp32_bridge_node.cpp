#include "grasper_bridge/esp32_bridge_node.hpp"

#include <algorithm>
#include <chrono>
#include <condition_variable>

#include <nlohmann/json.hpp>

using grasper_msgs::msg::ServoCommand;
using grasper_msgs::msg::ServoState;
using grasper_msgs::srv::Calibrate;
using nlohmann::json;

namespace grasper_bridge
{

namespace
{

// The ROS-side state enum and the firmware's JSON state strings are two
// independently-maintained representations (no shared codegen between a
// ROS2 workspace and an Arduino sketch) -- keep this the single place they
// are translated. See docs/architecture.md.
uint8_t stateStringToEnum(const std::string & s)
{
  if (s == "moving") {return ServoState::STATE_MOVING;}
  if (s == "grasped") {return ServoState::STATE_GRASPED;}
  if (s == "released") {return ServoState::STATE_RELEASED;}
  if (s == "error") {return ServoState::STATE_ERROR;}
  return ServoState::STATE_IDLE;
}

// Pending calibrate-ack handshake, shared between the service callback
// (rclcpp executor thread) and the TCP reader thread.
struct AckWaiter
{
  std::mutex mutex;
  std::condition_variable cv;
  bool received{false};
  bool ok{false};
};

AckWaiter g_ack_waiter;  // NOLINT(cert-err58-cpp) -- simple process-lifetime state

}  // namespace

Esp32BridgeNode::Esp32BridgeNode()
: Node("esp32_bridge_node")
{
  const std::string esp32_ip = declare_parameter<std::string>("esp32_ip", "192.168.1.50");
  const int esp32_port = declare_parameter<int>("esp32_port", 5001);
  const double state_publish_rate_hz = declare_parameter<double>("state_publish_rate_hz", 4.0);
  bridge_min_us_ = declare_parameter<int>("bridge_min_us", 500);
  bridge_max_us_ = declare_parameter<int>("bridge_max_us", 2500);
  const double backoff_initial_s = declare_parameter<double>("reconnect_backoff_initial_s", 1.0);
  const double backoff_max_s = declare_parameter<double>("reconnect_backoff_max_s", 10.0);

  {
    std::lock_guard<std::mutex> lock(state_mutex_);
    last_state_.state = ServoState::STATE_DISCONNECTED;
    last_state_.connected = false;
    last_state_.calibration_valid = false;
    // Seed slider ranges before any ESP32 contact has ever happened; these
    // are never treated as authoritative and are overwritten the instant a
    // real status message arrives.
    last_state_.min_us = static_cast<uint16_t>(bridge_min_us_);
    last_state_.max_us = static_cast<uint16_t>(bridge_max_us_);
    last_state_.grasp_us = static_cast<uint16_t>(bridge_min_us_);
    last_state_.release_us = static_cast<uint16_t>(bridge_max_us_);
  }

  command_sub_ = create_subscription<ServoCommand>(
    "grasper/servo_command", rclcpp::QoS(10),
    std::bind(&Esp32BridgeNode::onServoCommand, this, std::placeholders::_1));

  state_pub_ = create_publisher<ServoState>("grasper/servo_state", rclcpp::QoS(10));

  calibrate_srv_ = create_service<Calibrate>(
    "grasper/calibrate",
    std::bind(
      &Esp32BridgeNode::onCalibrate, this, std::placeholders::_1, std::placeholders::_2));

  const auto period = std::chrono::duration<double>(1.0 / state_publish_rate_hz);
  publish_timer_ = create_wall_timer(
    std::chrono::duration_cast<std::chrono::nanoseconds>(period),
    std::bind(&Esp32BridgeNode::onPublishTimer, this));

  tcp_client_ = std::make_unique<TcpClient>(
    esp32_ip, static_cast<uint16_t>(esp32_port), backoff_initial_s, backoff_max_s);
  tcp_client_->setLineCallback(
    std::bind(&Esp32BridgeNode::onTcpLine, this, std::placeholders::_1));
  tcp_client_->setConnectionCallback(
    std::bind(&Esp32BridgeNode::onTcpConnectionChanged, this, std::placeholders::_1));
  tcp_client_->start();

  RCLCPP_INFO(
    get_logger(), "esp32_bridge_node connecting to %s:%d", esp32_ip.c_str(), esp32_port);
}

uint16_t Esp32BridgeNode::angleToPulseLocked(float angle_deg) const
{
  const float clamped_deg = std::clamp(angle_deg, 0.0f, 180.0f);
  const float min_us = static_cast<float>(last_state_.min_us);
  const float max_us = static_cast<float>(last_state_.max_us);
  const float pulse = min_us + (clamped_deg / 180.0f) * (max_us - min_us);
  return static_cast<uint16_t>(std::clamp<int>(
    static_cast<int>(pulse), bridge_min_us_, bridge_max_us_));
}

void Esp32BridgeNode::onServoCommand(const ServoCommand::SharedPtr msg)
{
  json out;
  switch (msg->mode) {
    case ServoCommand::MODE_GRASP:
      out["cmd"] = "grasp";
      break;
    case ServoCommand::MODE_RELEASE:
      out["cmd"] = "release";
      break;
    case ServoCommand::MODE_MANUAL_PULSE: {
        const int clamped = std::clamp<int>(msg->pulse_us, bridge_min_us_, bridge_max_us_);
        out["cmd"] = "set_pulse";
        out["us"] = clamped;
        break;
      }
    case ServoCommand::MODE_MANUAL_ANGLE: {
        uint16_t pulse_us;
        {
          std::lock_guard<std::mutex> lock(state_mutex_);
          pulse_us = angleToPulseLocked(msg->angle_deg);
        }
        out["cmd"] = "set_pulse";
        out["us"] = pulse_us;
        break;
      }
    default:
      RCLCPP_WARN(get_logger(), "Unknown ServoCommand mode: %u", msg->mode);
      return;
  }

  if (!tcp_client_->sendLine(out.dump())) {
    RCLCPP_WARN(get_logger(), "Failed to send command to ESP32 (not connected)");
  }
}

void Esp32BridgeNode::onCalibrate(
  const std::shared_ptr<Calibrate::Request> request,
  std::shared_ptr<Calibrate::Response> response)
{
  // Tier 2 (calibrated envelope) must always be a subset of Tier 1
  // (absolute hardware bounds) -- see docs/calibration.md.
  if (request->min_pulse_us < bridge_min_us_ || request->max_pulse_us > bridge_max_us_ ||
    request->min_pulse_us >= request->max_pulse_us)
  {
    response->success = false;
    response->message = "Requested envelope falls outside bridge Tier-1 safety bounds [" +
      std::to_string(bridge_min_us_) + ", " + std::to_string(bridge_max_us_) + "]";
    return;
  }
  if (request->grasp_pulse_us < request->min_pulse_us ||
    request->grasp_pulse_us > request->max_pulse_us ||
    request->release_pulse_us < request->min_pulse_us ||
    request->release_pulse_us > request->max_pulse_us)
  {
    response->success = false;
    response->message = "grasp/release pulse must fall within [min_pulse_us, max_pulse_us]";
    return;
  }

  if (!tcp_client_->isConnected()) {
    response->success = false;
    response->message = "ESP32 not connected -- refusing to wait on an unreachable calibrate ack";
    return;
  }

  {
    std::lock_guard<std::mutex> lock(g_ack_waiter.mutex);
    g_ack_waiter.received = false;
  }

  json out;
  out["cmd"] = "calibrate";
  out["grasp_us"] = request->grasp_pulse_us;
  out["release_us"] = request->release_pulse_us;
  out["min_us"] = request->min_pulse_us;
  out["max_us"] = request->max_pulse_us;

  if (!tcp_client_->sendLine(out.dump())) {
    response->success = false;
    response->message = "Failed to send calibrate command (connection lost)";
    return;
  }

  std::unique_lock<std::mutex> lock(g_ack_waiter.mutex);
  const bool acked = g_ack_waiter.cv.wait_for(
    lock, std::chrono::seconds(2), [] {return g_ack_waiter.received;});

  if (!acked) {
    response->success = false;
    response->message = "Timed out waiting for ESP32 calibrate ack";
    return;
  }
  response->success = g_ack_waiter.ok;
  response->message = g_ack_waiter.ok ?
    "Calibration accepted and persisted to ESP32 NVS" :
    "ESP32 rejected calibration (outside its own Tier-1 bounds)";
}

void Esp32BridgeNode::onPublishTimer()
{
  ServoState msg;
  {
    std::lock_guard<std::mutex> lock(state_mutex_);
    msg = last_state_;
  }
  msg.stamp = get_clock()->now();
  state_pub_->publish(msg);
}

void Esp32BridgeNode::onTcpLine(const std::string & line)
{
  json parsed;
  try {
    parsed = json::parse(line);
  } catch (const json::parse_error & e) {
    RCLCPP_WARN(get_logger(), "Ignoring malformed line from ESP32: %s", e.what());
    return;
  }

  if (parsed.contains("ack")) {
    std::lock_guard<std::mutex> lock(g_ack_waiter.mutex);
    g_ack_waiter.received = true;
    g_ack_waiter.ok = parsed.value("ok", false);
    g_ack_waiter.cv.notify_all();
    return;
  }

  std::lock_guard<std::mutex> lock(state_mutex_);
  last_state_.connected = true;
  last_state_.pulse_us = parsed.value("pulse_us", last_state_.pulse_us);
  last_state_.state = stateStringToEnum(parsed.value("state", std::string("idle")));
  last_state_.grasp_us = parsed.value("grasp_us", last_state_.grasp_us);
  last_state_.release_us = parsed.value("release_us", last_state_.release_us);
  last_state_.min_us = parsed.value("min_us", last_state_.min_us);
  last_state_.max_us = parsed.value("max_us", last_state_.max_us);
  last_state_.calibration_valid = parsed.value("calibration_valid", true);

  const float span = static_cast<float>(last_state_.max_us) - static_cast<float>(last_state_.min_us);
  last_state_.angle_deg = span > 0.0f ?
    180.0f * (static_cast<float>(last_state_.pulse_us) -
    static_cast<float>(last_state_.min_us)) / span :
    0.0f;
}

void Esp32BridgeNode::onTcpConnectionChanged(bool connected)
{
  std::lock_guard<std::mutex> lock(state_mutex_);
  last_state_.connected = connected;
  if (!connected) {
    // Keep the last-known numeric fields (pulse/angle/calibration) so the
    // GUI can show them as stale rather than blanking out, but mark
    // calibration as unconfirmed and the motion state as unknown.
    last_state_.calibration_valid = false;
    last_state_.state = ServoState::STATE_DISCONNECTED;
    RCLCPP_WARN(get_logger(), "ESP32 disconnected, retrying with backoff");
  } else {
    RCLCPP_INFO(get_logger(), "ESP32 connected");
  }
}

}  // namespace grasper_bridge
