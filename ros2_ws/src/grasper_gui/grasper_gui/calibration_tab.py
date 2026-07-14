from PyQt6.QtWidgets import (
    QFormLayout,
    QGroupBox,
    QHBoxLayout,
    QLabel,
    QPushButton,
    QSpinBox,
    QVBoxLayout,
    QWidget,
)

from grasper_gui.ros_interface import GrasperRosInterface

# Tier-1 absolute hardware bounds shown as the spinbox range here. These are
# a UI-side mirror of bridge_min_us/bridge_max_us in
# ros2_ws/src/grasper_bridge/config/bridge_params.yaml -- the bridge (and
# the ESP32) re-validate independently, this just keeps the GUI from
# offering values that would be rejected outright.
ABSOLUTE_MIN_US = 500
ABSOLUTE_MAX_US = 2500


def _pulse_spinbox() -> QSpinBox:
    box = QSpinBox()
    box.setRange(ABSOLUTE_MIN_US, ABSOLUTE_MAX_US)
    box.setSuffix(" us")
    box.setSingleStep(10)
    return box


class CalibrationTab(QWidget):
    """Set grasp/release pulse widths and the usable envelope, then persist."""

    def __init__(self, ros_interface: GrasperRosInterface, parent=None):
        super().__init__(parent)
        self._ros = ros_interface
        self._synced_from_hardware = False

        self._grasp_box = _pulse_spinbox()
        self._grasp_box.setValue(1000)
        self._release_box = _pulse_spinbox()
        self._release_box.setValue(2000)
        self._min_box = _pulse_spinbox()
        self._min_box.setValue(ABSOLUTE_MIN_US)
        self._max_box = _pulse_spinbox()
        self._max_box.setValue(ABSOLUTE_MAX_US)

        envelope_group = QGroupBox("Calibration envelope")
        form = QFormLayout(envelope_group)
        form.addRow("Grasp position:", self._grasp_box)
        form.addRow("Release position:", self._release_box)
        form.addRow("Min safe pulse:", self._min_box)
        form.addRow("Max safe pulse:", self._max_box)

        test_grasp_btn = QPushButton("Test: jog to grasp position")
        test_grasp_btn.clicked.connect(
            lambda: self._ros.send_manual_pulse(self._grasp_box.value())
        )
        test_release_btn = QPushButton("Test: jog to release position")
        test_release_btn.clicked.connect(
            lambda: self._ros.send_manual_pulse(self._release_box.value())
        )
        test_row = QHBoxLayout()
        test_row.addWidget(test_grasp_btn)
        test_row.addWidget(test_release_btn)

        self._save_btn = QPushButton("Save calibration to ESP32")
        self._save_btn.clicked.connect(self._on_save_clicked)
        self._save_status_label = QLabel("")

        layout = QVBoxLayout(self)
        layout.addWidget(envelope_group)
        layout.addLayout(test_row)
        layout.addWidget(self._save_btn)
        layout.addWidget(self._save_status_label)
        layout.addStretch(1)

    def sync_from_hardware(
        self, grasp_us: int, release_us: int, min_us: int, max_us: int
    ) -> None:
        """Populate fields from the first confirmed hardware status, once.

        Only runs once so it doesn't fight with values the user is actively
        editing; after that the GUI is the source of edits and the ESP32's
        NVS remains the source of truth once "Save" is pressed.
        """
        if self._synced_from_hardware:
            return
        self._grasp_box.setValue(grasp_us)
        self._release_box.setValue(release_us)
        self._min_box.setValue(min_us)
        self._max_box.setValue(max_us)
        self._synced_from_hardware = True

    def _on_save_clicked(self) -> None:
        self._save_btn.setEnabled(False)
        self._save_status_label.setText("Saving...")
        self._save_status_label.setStyleSheet("color: orange;")

        def on_result(success: bool, message: str) -> None:
            self._save_btn.setEnabled(True)
            self._save_status_label.setText(message)
            self._save_status_label.setStyleSheet("color: green;" if success else "color: red;")

        self._ros.calibrate_async(
            self._grasp_box.value(),
            self._release_box.value(),
            self._min_box.value(),
            self._max_box.value(),
            on_result,
        )
