# Command sent from ROS2 (bridge subscriber) toward the ESP32-actuated servo.
uint8 MODE_GRASP=0
uint8 MODE_RELEASE=1
uint8 MODE_MANUAL_PULSE=2
uint8 MODE_MANUAL_ANGLE=3

uint8 mode

# Used when mode == MODE_MANUAL_PULSE
uint16 pulse_us

# Used when mode == MODE_MANUAL_ANGLE. Linear across the calibrated
# [min_us, max_us] envelope; 0 deg == min_us, 180 deg == max_us.
float32 angle_deg
