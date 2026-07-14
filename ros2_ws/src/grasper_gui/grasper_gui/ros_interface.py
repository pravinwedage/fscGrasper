"""rclpy node backing the GUI.

No background thread is used here: main.py drives a QTimer on the Qt main
thread that calls rclpy.spin_once() directly, so subscription callbacks run
on the GUI thread and may update `latest_state` without any cross-thread
signal marshaling. The one rule this buys us in exchange: service calls
below must stay async (call_async + add_done_callback), never blocking.
"""

from dataclasses import dataclass, field
import time

from grasper_msgs.msg import ServoCommand, ServoState
from grasper_msgs.srv import Calibrate
from rclpy.node import Node


@dataclass
class LatestState:
    """Mirrors grasper_msgs/ServoState, plus local staleness bookkeeping."""

    pulse_us: int = 0
    angle_deg: float = 0.0
    state: int = ServoState.STATE_DISCONNECTED
    connected: bool = False
    calibration_valid: bool = False
    grasp_us: int = 1000
    release_us: int = 2000
    min_us: int = 500
    max_us: int = 2500
    last_received_monotonic: float = field(default_factory=lambda: 0.0)

    def is_stale(self, timeout_s: float = 2.0) -> bool:
        if self.last_received_monotonic == 0.0:
            return True
        return (time.monotonic() - self.last_received_monotonic) > timeout_s


STATE_NAMES = {
    ServoState.STATE_IDLE: "IDLE",
    ServoState.STATE_MOVING: "MOVING",
    ServoState.STATE_GRASPED: "GRASPED",
    ServoState.STATE_RELEASED: "RELEASED",
    ServoState.STATE_ERROR: "ERROR",
    ServoState.STATE_DISCONNECTED: "DISCONNECTED",
}


class GrasperRosInterface(Node):

    def __init__(self):
        super().__init__("grasper_gui")
        self.latest_state = LatestState()

        self._command_pub = self.create_publisher(ServoCommand, "grasper/servo_command", 10)
        self._state_sub = self.create_subscription(
            ServoState, "grasper/servo_state", self._on_servo_state, 10
        )
        self._calibrate_client = self.create_client(Calibrate, "grasper/calibrate")

    def _on_servo_state(self, msg: ServoState) -> None:
        s = self.latest_state
        s.pulse_us = msg.pulse_us
        s.angle_deg = msg.angle_deg
        s.state = msg.state
        s.connected = msg.connected
        s.calibration_valid = msg.calibration_valid
        s.grasp_us = msg.grasp_us
        s.release_us = msg.release_us
        s.min_us = msg.min_us
        s.max_us = msg.max_us
        s.last_received_monotonic = time.monotonic()

    def send_grasp(self) -> None:
        self._publish_command(ServoCommand.MODE_GRASP)

    def send_release(self) -> None:
        self._publish_command(ServoCommand.MODE_RELEASE)

    def send_manual_pulse(self, pulse_us: int) -> None:
        self._publish_command(ServoCommand.MODE_MANUAL_PULSE, pulse_us=pulse_us)

    def _publish_command(self, mode: int, pulse_us: int = 0, angle_deg: float = 0.0) -> None:
        msg = ServoCommand()
        msg.mode = mode
        msg.pulse_us = pulse_us
        msg.angle_deg = angle_deg
        self._command_pub.publish(msg)

    def calibrate_async(self, grasp_us: int, release_us: int, min_us: int, max_us: int, done_cb):
        """Fires the Calibrate service call asynchronously.

        done_cb is called with (success: bool, message: str) once the
        response arrives, or immediately with a failure if the service
        isn't available -- never blocks the caller.
        """
        if not self._calibrate_client.service_is_ready():
            done_cb(False, "Bridge node / calibrate service not available")
            return

        request = Calibrate.Request()
        request.grasp_pulse_us = grasp_us
        request.release_pulse_us = release_us
        request.min_pulse_us = min_us
        request.max_pulse_us = max_us

        future = self._calibrate_client.call_async(request)

        def _on_done(fut):
            try:
                response = fut.result()
            except Exception as exc:  # noqa: BLE001 - surface any RPC failure to the GUI
                done_cb(False, f"Calibrate call failed: {exc}")
                return
            done_cb(response.success, response.message)

        future.add_done_callback(_on_done)
