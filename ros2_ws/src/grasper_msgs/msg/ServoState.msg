# Periodic status of the gripper servo, published by the bridge node.
# Calibration fields ride along on every message; the ESP32's NVS is the
# source of truth for them (see docs/architecture.md). While disconnected,
# the bridge republishes its last-known values with calibration_valid=false
# so the GUI can distinguish "confirmed by hardware" from "stale".

uint8 STATE_IDLE=0
uint8 STATE_MOVING=1
uint8 STATE_GRASPED=2
uint8 STATE_RELEASED=3
uint8 STATE_ERROR=4
uint8 STATE_DISCONNECTED=5

uint16 pulse_us
float32 angle_deg
uint8 state
bool connected
bool calibration_valid

uint16 grasp_us
uint16 release_us
uint16 min_us
uint16 max_us

builtin_interfaces/Time stamp
