"""Brings up the ESP32 bridge node and the PyQt6 GUI together."""

import os

from ament_index_python.packages import get_package_share_directory
from launch import LaunchDescription
from launch_ros.actions import Node


def generate_launch_description():
    bridge_params = os.path.join(
        get_package_share_directory("grasper_bridge"), "config", "bridge_params.yaml"
    )

    return LaunchDescription(
        [
            Node(
                package="grasper_bridge",
                executable="esp32_bridge_node",
                name="esp32_bridge_node",
                output="screen",
                parameters=[bridge_params],
            ),
            Node(
                package="grasper_gui",
                executable="grasper_gui",
                name="grasper_gui",
                output="screen",
            ),
        ]
    )
