# fscGrasper

Servo-based grasping arm actuation software package built for a GCS + ESP32 combo, connected over WiFi. ROS2 (C++) + PyQt6 on the host side, Arduino-framework firmware on the ESP32.

See `docs/architecture.md` for the full design, `docs/wiring.md` before connecting any hardware, and `docs/calibration.md` for the calibration workflow.

## Layout

- `ros2_ws/src/grasper_msgs` — shared ROS2 message/service definitions.
- `ros2_ws/src/grasper_bridge` — C++ node bridging the ESP32's TCP/JSON protocol to ROS2 topics/services.
- `ros2_ws/src/grasper_gui` — PyQt6 control GUI (grasp/release, manual jog, calibration).
- `ros2_ws/src/grasper_bringup` — launch file for bridge + GUI.
- `firmware/esp32_servo_node` — PlatformIO/Arduino firmware for the ESP32.

## Building

```bash
# System dependency for the bridge's JSON parsing:
sudo apt install nlohmann-json3-dev

# GUI dependency (no apt package for PyQt6 on Ubuntu 22.04):
pip install -r ros2_ws/src/grasper_gui/requirements.txt

cd ros2_ws
source /opt/ros/humble/setup.bash
colcon build
source install/setup.bash
```

## Running

```bash
# Edit ros2_ws/src/grasper_bridge/config/bridge_params.yaml with your ESP32's IP first.
ros2 launch grasper_bringup grasper.launch.py
```

## Firmware

```bash
cp firmware/esp32_servo_node/include/wifi_credentials.h.example firmware/esp32_servo_node/include/wifi_credentials.h
# edit wifi_credentials.h with your WiFi credentials
~/.platformio/penv/bin/pio run --project-dir firmware/esp32_servo_node            # compile
~/.platformio/penv/bin/pio run --project-dir firmware/esp32_servo_node --target upload  # flash (ESP32 connected via USB)
```
