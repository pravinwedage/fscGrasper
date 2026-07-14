# Architecture

## Overview

```
 PyQt6 GUI  <--ROS2 topics/service-->  grasper_bridge (C++)  <--TCP/JSON over WiFi-->  ESP32 firmware  --PWM-->  servo
(grasper_gui)                          (rclcpp node)                                  (Arduino framework)
```

- **grasper_msgs** — `ServoCommand`, `ServoState`, `Calibrate.srv` shared by the bridge and the GUI.
- **grasper_bridge** — a C++ rclcpp node that is the only thing that speaks the ESP32's wire protocol. Everything else on the ROS2 side only ever sees `/grasper/servo_command`, `/grasper/servo_state`, and `/grasper/calibrate`.
- **grasper_gui** — a PyQt6 window that is itself an rclpy node (`grasper_gui/ros_interface.py`).
- **grasper_bringup** — launch file starting bridge + GUI together.
- **firmware/esp32_servo_node** — PlatformIO/Arduino firmware; TCP server + PWM servo driver.

A custom TCP+JSON protocol was chosen over micro-ROS deliberately: for a 1-DOF actuator, a small hand-rolled protocol is easier to debug (plain text, inspectable with `nc`/Wireshark) and keeps the firmware simpler than embedding a micro-ROS client, at the cost of not being a "native" ROS2 node on the ESP32 end.

## Wire protocol

ESP32 runs a `WiFiServer` TCP server on port 5001 (`TCP_PORT` in `firmware/esp32_servo_node/include/config.h`); `grasper_bridge` is the TCP *client*, since the ROS2 host is better equipped to run a reconnect-with-backoff loop than the microcontroller. Messages are newline-delimited JSON, one object per line, in both directions.

Bridge → ESP32:
```json
{"cmd":"grasp"}
{"cmd":"release"}
{"cmd":"set_pulse","us":1500}
{"cmd":"calibrate","grasp_us":1000,"release_us":2000,"min_us":500,"max_us":2500}
```

ESP32 → Bridge (periodic status, every `STATUS_INTERVAL_MS`, and immediately on connect):
```json
{"pulse_us":1500,"state":"idle","grasp_us":1000,"release_us":2000,"min_us":500,"max_us":2500,"calibration_valid":true,"uptime_ms":12345}
```

ESP32 → Bridge (ack, only for `calibrate`):
```json
{"ack":"calibrate","ok":true}
```

Only `calibrate` gets an ack. If other commands also emitted `{"ack": ...}` lines, they could spuriously satisfy a bridge that's mid-wait on a calibrate response — `esp32_bridge_node` resolves its pending calibrate wait on *any* line containing an `"ack"` key, so the firmware is written to only ever send that key for calibrate.

TCP framing note: a single `recv()` can return a partial line or several lines concatenated — `grasper_bridge/src/tcp_client.cpp` accumulates into a buffer and splits on `\n`, which is the standard fix for this class of bug.

## Two-tier safety limits

- **Tier 1 — absolute hardware bounds** (default 500–2500us): a `#define` in `firmware/esp32_servo_node/include/config.h` (`ABSOLUTE_MIN_US`/`ABSOLUTE_MAX_US`) *and* independently a ROS2 parameter on the bridge (`bridge_min_us`/`bridge_max_us` in `grasper_bridge/config/bridge_params.yaml`). Never overridable via calibration — both ends refuse to move or persist a calibration outside this range regardless of what's requested.
- **Tier 2 — calibrated usable envelope** (`grasp_us`/`release_us`/`min_us`/`max_us`): the user-adjustable range set from the Calibration tab, persisted in ESP32 NVS. Always validated as a subset of Tier 1 by both the bridge (`Esp32BridgeNode::onCalibrate`) and the firmware (`validateCalibration()` in `main.cpp`) before being accepted.

See `docs/calibration.md` for the calibration workflow.

## Calibration source of truth

ESP32 NVS (`Preferences`) is authoritative — nothing else persists calibration. The calibration fields ride along on every status message (and are sent immediately on connect), so the bridge always has a fresh copy without a separate request/response round trip. The bridge caches the last-known values in memory only (never a second persistent copy) and republishes them with `calibration_valid=false` while disconnected, so the GUI can distinguish "confirmed by hardware" from "stale."

## Angle vs. pulse

Only `grasper_bridge` converts `angle_deg ↔ pulse_us` (linear interpolation between the cached `min_us`/`max_us`, `0° == min_us`, `180° == max_us`). The wire protocol to the ESP32 only ever carries pulse widths (`set_pulse`) plus the named `grasp`/`release` commands, which the firmware resolves against its own NVS-stored `grasp_us`/`release_us` — this way grasp/release still work correctly even if the bridge's cached calibration happens to be momentarily stale.

## GUI threading model

No second thread. `grasper_gui/main.py` runs a `QTimer` (20ms) on the Qt main thread that calls `rclpy.spin_once(timeout_sec=0)` directly, so ROS subscription callbacks and Qt widget updates share one thread — callbacks can update widgets directly, no signal/slot marshaling needed. The one rule this buys us in exchange: `GrasperRosInterface.calibrate_async()` must stay non-blocking (`call_async` + `add_done_callback`), never a synchronous service call, and fails fast if the bridge is disconnected rather than blocking the GUI on a timeout.

If message rates ever grow substantially beyond the current ~4Hz status / ~50Hz jog scale, migrate to a `QThread`-hosted executor with Qt signals for cross-thread updates — not needed at this scope.

## Boot safety

The firmware does not call `servo.attach()` at boot — on some ESP32Servo versions, `attach()` alone can start PWM output at a default duty cycle even before the first `writeMicroseconds()` call. The GPIO stays unattached until the first valid command arrives; `moveTo()` in `main.cpp` attaches and writes atomically.

## State enum sync

`grasper_msgs/msg/ServoState`'s `uint8 state` constants (`STATE_IDLE`, `STATE_MOVING`, ...) and the firmware's JSON `"state"` strings (`"idle"`, `"moving"`, ...) are two independently maintained representations — there's no shared codegen between a ROS2 workspace and an Arduino sketch. The only translation point is `stateStringToEnum()` in `grasper_bridge/src/esp32_bridge_node.cpp`; if you add a new state, update the `.msg` constants, the firmware's `state` string, and that function together.
