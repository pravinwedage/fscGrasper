from PyQt6.QtCore import Qt
from PyQt6.QtWidgets import QHBoxLayout, QLabel, QSlider, QVBoxLayout, QWidget

from grasper_gui.ros_interface import GrasperRosInterface


class ManualTab(QWidget):
    """Jog slider for direct pulse-width control.

    The slider's valueChanged signal only marks the value dirty; the actual
    publish happens on the shared GUI tick (see MainWindow.tick), coalescing
    fast slider drags into one publish per tick instead of one per pixel.
    """

    def __init__(self, ros_interface: GrasperRosInterface, parent=None):
        super().__init__(parent)
        self._ros = ros_interface
        self._dirty = False
        self._pending_pulse_us = 1500

        self._slider = QSlider(Qt.Orientation.Horizontal)
        self._slider.setMinimum(500)
        self._slider.setMaximum(2500)
        self._slider.setValue(1500)
        self._slider.valueChanged.connect(self._on_slider_changed)

        self._value_label = QLabel("1500 us")
        self._value_label.setMinimumWidth(80)

        row = QHBoxLayout()
        row.addWidget(self._slider)
        row.addWidget(self._value_label)

        layout = QVBoxLayout(self)
        layout.addWidget(QLabel("Manual pulse width (live jog):"))
        layout.addLayout(row)
        layout.addStretch(1)

    def set_range(self, min_us: int, max_us: int) -> None:
        """Called each tick from calibration data; a no-op while the user drags."""
        if self._slider.isSliderDown():
            return
        if self._slider.minimum() != min_us or self._slider.maximum() != max_us:
            self._slider.setMinimum(min_us)
            self._slider.setMaximum(max_us)

    def _on_slider_changed(self, value: int) -> None:
        self._pending_pulse_us = value
        self._value_label.setText(f"{value} us")
        self._dirty = True

    def tick(self) -> None:
        if self._dirty:
            self._ros.send_manual_pulse(self._pending_pulse_us)
            self._dirty = False
