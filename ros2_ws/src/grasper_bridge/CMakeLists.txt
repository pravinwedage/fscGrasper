cmake_minimum_required(VERSION 3.8)
project(grasper_bridge)

if(NOT CMAKE_CXX_STANDARD)
  set(CMAKE_CXX_STANDARD 17)
endif()
if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(grasper_msgs REQUIRED)
find_package(nlohmann_json REQUIRED)

add_library(esp32_bridge_lib
  src/tcp_client.cpp
  src/esp32_bridge_node.cpp
)
target_include_directories(esp32_bridge_lib PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>
)
ament_target_dependencies(esp32_bridge_lib rclcpp grasper_msgs)
target_link_libraries(esp32_bridge_lib nlohmann_json::nlohmann_json)

add_executable(esp32_bridge_node src/main.cpp)
target_link_libraries(esp32_bridge_node esp32_bridge_lib)
ament_target_dependencies(esp32_bridge_node rclcpp grasper_msgs)

install(TARGETS esp32_bridge_node
  DESTINATION lib/${PROJECT_NAME}
)
install(DIRECTORY config
  DESTINATION share/${PROJECT_NAME}
)

if(BUILD_TESTING)
  find_package(ament_lint_auto REQUIRED)
  ament_lint_auto_find_test_dependencies()
endif()

ament_package()
