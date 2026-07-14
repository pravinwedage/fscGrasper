from setuptools import find_packages, setup

package_name = "grasper_gui"

setup(
    name=package_name,
    version="0.1.0",
    packages=find_packages(exclude=["test"]),
    data_files=[
        ("share/ament_index/resource_index/packages", [f"resource/{package_name}"]),
        (f"share/{package_name}", ["package.xml"]),
    ],
    install_requires=["setuptools"],
    zip_safe=True,
    maintainer="Pravin Wedage",
    maintainer_email="pravin.wedage@flight.utias.utoronto.ca",
    description="PyQt6 GUI for grasp/release control, manual jogging, and servo calibration.",
    license="Apache-2.0",
    tests_require=["pytest"],
    entry_points={
        "console_scripts": [
            "grasper_gui = grasper_gui.main:main",
        ],
    },
)
