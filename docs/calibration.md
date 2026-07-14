# Calibration

## Two tiers, not one

It's easy to conflate "safety clamp" with "calibration range" — they're deliberately two separate layers here:

- **Tier 1 — absolute hardware bounds.** Fixed at 500–2500us by default: `ABSOLUTE_MIN_US`/`ABSOLUTE_MAX_US` in `firmware/esp32_servo_node/include/config.h`, mirrored as `bridge_min_us`/`bridge_max_us` in `ros2_ws/src/grasper_bridge/config/bridge_params.yaml`. This is the electrical/mechanical envelope your specific servo can safely take — check its datasheet before changing these. Nothing in the GUI or the `/grasper/calibrate` service can move this boundary; it's a code/config change on both the bridge and the firmware.
- **Tier 2 — calibrated usable envelope.** The `grasp_us`, `release_us`, `min_us`, `max_us` values you set from the GUI's Calibration tab — the actual positions meaningful for *your* gripper mechanism. Persisted to the ESP32's NVS flash, so it survives reboots of both the ESP32 and the ROS2 side independently. Always validated as a subset of Tier 1, by both the bridge and the firmware independently (defense in depth — either one refusing is enough to reject a bad request).

## Workflow

1. Launch the framework (`ros2 launch grasper_bringup grasper.launch.py`) with the ESP32 powered and connected to WiFi.
2. Open the **Manual control** tab and jog the slider to find the pulse width that fully closes the gripper on your target object, and the one that fully opens it. The slider's range is seeded from the bridge's Tier-1 defaults until the ESP32's first status message arrives, then snaps to the confirmed Tier-2 range.
3. Switch to the **Calibration** tab. Its "Test: jog to grasp/release position" buttons let you preview a candidate value without saving it.
4. Once you're happy with the grasp/release positions (and, if needed, a tighter min/max envelope than the Tier-1 default), click **Save calibration to ESP32**. This calls `/grasper/calibrate`, which the bridge validates against Tier 1 before forwarding to the ESP32; the ESP32 re-validates against its own Tier 1 bounds before writing to NVS and acking.
5. The **Grasp**/**Release** buttons on the main window always use the currently-saved `grasp_us`/`release_us` from NVS — recalibrating updates their behavior immediately, no restart needed.

## Why NVS, not a host-side file

Keeping calibration in exactly one place (ESP32 NVS) avoids a dual-source-of-truth bug where a bridge-side YAML file and the ESP32's flash could silently disagree after, say, reflashing one but not the other. The tradeoff: the bridge has no calibration data at all until the ESP32 sends its first status message after connecting — the GUI shows this as an "unconfirmed / stale" calibration label (see `docs/architecture.md`) until that first message arrives.
