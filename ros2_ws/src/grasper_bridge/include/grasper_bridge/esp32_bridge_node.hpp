#ifndef GRASPER_BRIDGE__ESP32_BRIDGE_NODE_HPP_
#define GRASPER_BRIDGE__ESP32_BRIDGE_NODE_HPP_

#include <memory>
#include <mutex>
#include <string>

#include "grasper_bridge/tcp_client.hpp"
#include "grasper_msgs/msg/servo_command.hpp"
#include "grasper_msgs/msg/servo_state.hpp"
#include "grasper_msgs/srv/calibrate.hpp"
#include "rclcpp/rclcpp.hpp"

namespace grasper_bridge
{

// Bridges the ESP32's newline-delimited-JSON-over-TCP protocol to ROS2:
//   - subscribes  /grasper/servo_command -> forwards as JSON commands
//   - publishes   /grasper/servo_state   <- built from JSON status lines
//   - serves      /grasper/calibrate     -> forwards a calibrate command,
//                                           waits (bounded) for an ack
//
// Calibration is authoritative on the ESP32's NVS; this node only ever
// caches the last-known values in memory (see docs/architecture.md).
class Esp32BridgeNode : public rclcpp::Node
{
public:
  Esp32BridgeNode();

private:
  void onServoCommand(const grasper_msgs::msg::ServoCommand::SharedPtr msg);
  void onCalibrate(
    const std::shared_ptr<grasper_msgs::srv::Calibrate::Request> request,
    std::shared_ptr<grasper_msgs::srv::Calibrate::Response> response);
  void onPublishTimer();
  void onTcpLine(const std::string & line);
  void onTcpConnectionChanged(bool connected);

  // Converts angle_deg to pulse_us using the currently cached calibration
  // envelope. This is the only place unit conversion happens; the wire
  // protocol to the ESP32 only ever carries pulse widths.
  uint16_t angleToPulseLocked(float angle_deg) const;

  int bridge_min_us_{500};
  int bridge_max_us_{2500};

  rclcpp::Subscription<grasper_msgs::msg::ServoCommand>::SharedPtr command_sub_;
  rclcpp::Publisher<grasper_msgs::msg::ServoState>::SharedPtr state_pub_;
  rclcpp::Service<grasper_msgs::srv::Calibrate>::SharedPtr calibrate_srv_;
  rclcpp::TimerBase::SharedPtr publish_timer_;

  std::unique_ptr<TcpClient> tcp_client_;

  mutable std::mutex state_mutex_;
  grasper_msgs::msg::ServoState last_state_;
};

}  // namespace grasper_bridge

#endif  // GRASPER_BRIDGE__ESP32_BRIDGE_NODE_HPP_
