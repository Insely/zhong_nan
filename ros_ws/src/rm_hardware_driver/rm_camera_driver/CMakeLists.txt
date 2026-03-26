cmake_minimum_required(VERSION 3.8)
project(rm_camera_driver)

## Use C++17
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

## By adding -Wall and -Werror, the compiler does not ignore warnings anymore,
## enforcing cleaner code.
add_definitions(-Wall -Werror -O3)

## Export compile commands for clangd
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(ament_cmake_auto REQUIRED)
ament_auto_find_build_dependencies()

find_package(OpenCV REQUIRED)

# ============ 海康机器人相机驱动 ============
ament_auto_add_library(${PROJECT_NAME} SHARED
  src/hik_camera.cpp
  src/recorder.cpp
  src/video_player.cpp
)

target_include_directories(${PROJECT_NAME} PUBLIC include ${OpenCV_INCLUDE_DIRS})

if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64")
  target_link_directories(${PROJECT_NAME} PUBLIC lib/x86_64)
  install(
    DIRECTORY lib/x86_64
    DESTINATION lib
  )
else()
  message(FATAL_ERROR "Unsupport host system architecture: ${CMAKE_HOST_SYSTEM_PROCESSOR}!")
endif()

target_link_libraries(${PROJECT_NAME}
  FormatConversion   
  MediaProcess       
  MvCameraControl    
  MVRender          
  MvUsb3vTL         
)

rclcpp_components_register_node(${PROJECT_NAME}
  PLUGIN fyt::camera_driver::HikCameraNode
  EXECUTABLE ${PROJECT_NAME}_node
)

rclcpp_components_register_node(${PROJECT_NAME}
  PLUGIN fyt::camera_driver::VideoPlayerNode
  EXECUTABLE video_player_node
)

# ============ 迈德威视相机驱动 ============
# 查找迈德威视 SDK（需先安装 MVSDK，头文件在 /usr/include，库在 /usr/lib）
find_library(MVSDK_LIB MVSDK PATHS /usr/lib /lib)

if(MVSDK_LIB)
  message(STATUS "Found MindVision SDK: ${MVSDK_LIB}")

  ament_auto_add_library(mv_camera_driver SHARED
    src/mv_camera.cpp
    src/recorder.cpp
  )

  target_include_directories(mv_camera_driver PUBLIC include ${OpenCV_INCLUDE_DIRS})
  target_link_libraries(mv_camera_driver ${MVSDK_LIB})

  rclcpp_components_register_node(mv_camera_driver
    PLUGIN fyt::camera_driver::MvCameraNode
    EXECUTABLE mv_camera_driver_node
  )
else()
  message(WARNING "MindVision SDK (libMVSDK.so) not found, skipping mv_camera_driver build. "
    "Install the MindVision SDK to enable MindVision camera support.")
endif()

if(BUILD_TESTING)
  find_package(ament_lint_auto REQUIRED)
  list(APPEND AMENT_LINT_AUTO_EXCLUDE
    ament_cmake_copyright
    ament_cmake_cpplint
    ament_cmake_uncrustify
  )
  ament_lint_auto_find_test_dependencies()
endif()

ament_auto_package(
  INSTALL_TO_SHARE
)
