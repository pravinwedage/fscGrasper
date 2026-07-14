from PyQt6.QtGui import QFont
from PyQt6.QtWidgets import QHBoxLayout, QMainWindow, QPushButton, QTabWidget, QVBoxLayout, QWidget

from grasper_gui.calibration_tab import CalibrationTab
from grasper_gui.manual_tab import ManualTab
from grasper_gui.ros_interface import GrasperRosInterface
from grasper_gui.status_panel import StatusPanel


class MainWindow(QMainWindow):

    def __init__(self, ros_interface: GrasperRosInterface):
        super().__init__()
        self._ros = ros_interface
        self.setWindowTitle("fscGrasper - Servo Gripper Control")

        grasp_btn = QPushButton("GRASP")
        grasp_btn.setMinimumHeight(60)
        grasp_btn.setFont(QFont("", 14, QFont.Weight.Bold))
        grasp_btn.setStyleSheet("background-color: #2e7d32; color: white;")
        grasp_btn.clicked.connect(self._ros.send_grasp)

        release_btn = QPushButton("RELEASE")
        release_btn.setMinimumHeight(60)
        release_btn.setFont(QFont("", 14, QFont.Weight.Bold))
        release_btn.setStyleSheet("background-color: #c62828; color: white;")
        release_btn.clicked.connect(self._ros.send_release)

        button_row = QHBoxLayout()
        button_row.addWidget(grasp_btn)
        button_row.addWidget(release_btn)

        self._manual_tab = ManualTab(ros_interface)
        self._calibration_tab = CalibrationTab(ros_interface)
        tabs = QTabWidget()
        tabs.addTab(self._manual_tab, "Manual control")
        tabs.addTab(self._calibration_tab, "Calibration")

        self._status_panel = StatusPanel()

        layout = QVBoxLayout()
        layout.addLayout(button_row)
        layout.addWidget(tabs)
        layout.addWidget(self._status_panel)

        central = QWidget()
        central.setLayout(layout)
        self.setCentralWidget(central)

    def tick(self) -> None:
        """Called from main.py's shared timer, once per spin_once()."""
        state = self._ros.latest_state
        self._status_panel.refresh(state)
        self._manual_tab.set_range(state.min_us, state.max_us)
        self._manual_tab.tick()
        if state.calibration_valid and not state.is_stale():
            self._calibration_tab.sync_from_hardware(
                state.grasp_us, state.release_us, state.min_us, state.max_us
            )
