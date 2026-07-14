"""Entry point: ros2 run grasper_gui grasper_gui.

Single-threaded model -- no QThread. A QTimer on the Qt main thread drives
rclpy.spin_once(), so ROS callbacks and Qt widget updates all run on the
same thread with no cross-thread signal marshaling required. See
docs/architecture.md for the reasoning and the one exception (calibration
service calls must stay async).
"""

import sys

from PyQt6.QtCore import QTimer
from PyQt6.QtWidgets import QApplication
import rclpy

from grasper_gui.main_window import MainWindow
from grasper_gui.ros_interface import GrasperRosInterface

SPIN_TICK_MS = 20


def main() -> None:
    rclpy.init(args=sys.argv)
    ros_interface = GrasperRosInterface()

    app = QApplication(sys.argv)
    window = MainWindow(ros_interface)
    window.resize(480, 520)
    window.show()

    timer = QTimer()

    def on_tick() -> None:
        rclpy.spin_once(ros_interface, timeout_sec=0)
        window.tick()

    timer.timeout.connect(on_tick)
    timer.start(SPIN_TICK_MS)

    try:
        app.exec()
    finally:
        ros_interface.destroy_node()
        rclpy.shutdown()


if __name__ == "__main__":
    main()
