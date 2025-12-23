#!/bin/bash
source /home/insel/Code/zhongnan_rm_vision/install/setup.bash
sudo chmod 777 /dev/ttyACM0
ros2 launch rm_bringup bringup.launch.py
