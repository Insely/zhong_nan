#!/bin/bash
source /home/insel/Code/zhongnan_rm_vision/install/setup.bash
ros2 launch foxglove_bridge foxglove_bridge_launch.xml port:=8765
