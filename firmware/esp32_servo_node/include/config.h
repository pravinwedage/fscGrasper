#ifndef GRASPER_CONFIG_H
#define GRASPER_CONFIG_H

// GPIO 18: LEDC-PWM capable, not a strapping pin (0/2/5/12/15), not
// input-only (34-39), not UART0 (1/3). See docs/wiring.md.
#define SERVO_PIN 18

#define TCP_PORT 5001

// Tier-1 absolute hardware safety bounds -- must match bridge_min_us /
// bridge_max_us in ros2_ws/src/grasper_bridge/config/bridge_params.yaml.
// Calibration (Tier 2) is always validated as a subset of this range.
#define ABSOLUTE_MIN_US 500
#define ABSOLUTE_MAX_US 2500

#define STATUS_INTERVAL_MS 250

// NVS (Preferences) namespace used to persist the Tier-2 calibration
// envelope across reboots.
#define NVS_NAMESPACE "grasper"

#endif  // GRASPER_CONFIG_H
