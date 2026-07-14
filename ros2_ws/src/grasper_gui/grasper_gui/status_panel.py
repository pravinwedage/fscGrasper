from PyQt6.QtWidgets import QFormLayout, QGroupBox, QLabel

from grasper_gui.ros_interface import STATE_NAMES, LatestState


class StatusPanel(QGroupBox):
    """Read-only display of the latest known servo state."""

    def __init__(self, parent=None):
        super().__init__("Status", parent)

        self._connected_label = QLabel("-")
        self._state_label = QLabel("-")
        self._pulse_label = QLabel("-")
        self._angle_label = QLabel("-")
        self._calibration_label = QLabel("-")

        layout = QFormLayout(self)
        layout.addRow("Connection:", self._connected_label)
        layout.addRow("Servo state:", self._state_label)
        layout.addRow("Pulse width:", self._pulse_label)
        layout.addRow("Angle:", self._angle_label)
        layout.addRow("Calibration:", self._calibration_label)

    def refresh(self, state: LatestState) -> None:
        stale = state.is_stale()

        if state.connected and not stale:
            self._connected_label.setText("Connected")
            self._connected_label.setStyleSheet("color: green; font-weight: bold;")
        else:
            reason = "Stale" if state.connected else "Disconnected"
            self._connected_label.setText(reason)
            self._connected_label.setStyleSheet("color: red; font-weight: bold;")

        self._state_label.setText(STATE_NAMES.get(state.state, "UNKNOWN"))
        self._pulse_label.setText(f"{state.pulse_us} us")
        self._angle_label.setText(f"{state.angle_deg:.1f} deg")

        if state.calibration_valid and not stale:
            self._calibration_label.setText(
                f"grasp={state.grasp_us}us release={state.release_us}us "
                f"range=[{state.min_us}, {state.max_us}]us (confirmed)"
            )
            self._calibration_label.setStyleSheet("color: green;")
        else:
            self._calibration_label.setText(
                f"grasp={state.grasp_us}us release={state.release_us}us "
                f"range=[{state.min_us}, {state.max_us}]us (stale / unconfirmed)"
            )
            self._calibration_label.setStyleSheet("color: orange;")
