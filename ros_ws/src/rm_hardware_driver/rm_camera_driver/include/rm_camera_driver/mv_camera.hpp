#ifndef RM_CAMERA_DRIVER_MV_CAMERA_NODE_HPP_
#define RM_CAMERA_DRIVER_MV_CAMERA_NODE_HPP_

#include <memory>
#include <thread>
#include <string>
#include <vector>

#include <rclcpp/rclcpp.hpp>
#include <rcl_interfaces/msg/set_parameters_result.hpp>
#include <camera_info_manager/camera_info_manager.hpp>
#include <image_transport/image_transport.hpp>
#include <sensor_msgs/msg/image.hpp>
#include <sensor_msgs/msg/camera_info.hpp>

#include "rm_utils/heartbeat.hpp"
#include "rm_camera_driver/recorder.hpp"

// 迈德威视 SDK
#include "CameraApi.h"

namespace fyt::camera_driver {

class MvCameraNode : public rclcpp::Node {
public:
  explicit MvCameraNode(const rclcpp::NodeOptions & options);
  ~MvCameraNode();

  void declareParameters();

private:
  // 动态参数回调
  rcl_interfaces::msg::SetParametersResult onSetParameters(
    const std::vector<rclcpp::Parameter> & parameters);
  rclcpp::Node::OnSetParametersCallbackHandle::SharedPtr on_set_parameters_callback_handle_;

  // 相机句柄
  CameraHandle camera_handle_ = -1;
  tSdkCameraCapbility capability_;

  // ISP 输出的 RGB 缓存
  unsigned char * rgb_buffer_ = nullptr;

  // 发布器
  image_transport::CameraPublisher camera_pub_;
  sensor_msgs::msg::Image image_msg_;
  std::unique_ptr<camera_info_manager::CameraInfoManager> camera_info_manager_;
  sensor_msgs::msg::CameraInfo camera_info_msg_;
  std::string camera_name_;

  // 心跳
  HeartBeatPublisher::SharedPtr heartbeat_;

  // 录像
  std::unique_ptr<Recorder> recorder_;

  // 采集线程
  std::thread capture_thread_;

  // 状态
  int fail_count_ = 0;
};

}  // namespace fyt::camera_driver

#endif  // RM_CAMERA_DRIVER_MV_CAMERA_NODE_HPP_
