#include "rm_camera_driver/mv_camera.hpp"

#include <rclcpp/logging.hpp>
#include <rclcpp/utilities.hpp>
#include <chrono>
#include <thread>
// project
#include "rm_utils/logger/log.hpp"

namespace fyt::camera_driver {

MvCameraNode::MvCameraNode(const rclcpp::NodeOptions &options)
: Node("mv_camera_node", options)
{
  FYT_REGISTER_LOGGER("MvCameraNode", "/tmp/mv_camera.log", INFO);
  FYT_INFO("MvCameraNode", "Starting MvCameraNode!");

  // 初始化 SDK
  CameraSdkInit(1);

  // 枚举相机
  tSdkCameraDevInfo camera_list[10];
  int camera_count = 10;
  CameraStatus status = CameraEnumerateDevice(camera_list, &camera_count);
  FYT_INFO("MvCameraNode", "Found camera count = {}", camera_count);

  while (camera_count == 0 && rclcpp::ok()) {
    FYT_ERROR("MvCameraNode", "No MindVision camera found!");
    std::this_thread::sleep_for(std::chrono::seconds(1));
    camera_count = 10;
    status = CameraEnumerateDevice(camera_list, &camera_count);
  }

  // 初始化相机（-1 表示使用上次设置的参数，也可改为 PARAM_MODE_BY_MODEL）
  status = CameraInit(&camera_list[0], -1, -1, &camera_handle_);
  if (status != CAMERA_STATUS_SUCCESS) {
    FYT_FATAL("MvCameraNode", "CameraInit failed! status = {}", status);
    rclcpp::shutdown();
    return;
  }

  // 获取相机能力
  CameraGetCapability(camera_handle_, &capability_);

  // 设置 ISP 输出为 RGB8
  CameraSetIspOutFormat(camera_handle_, CAMERA_MEDIA_TYPE_RGB8);

  // 分配 RGB 缓存
  rgb_buffer_ = static_cast<unsigned char *>(
    malloc(capability_.sResolutionRange.iWidthMax *
           capability_.sResolutionRange.iHeightMax * 3));

  // 声明并应用参数
  declareParameters();

  // 开始采集
  CameraPlay(camera_handle_);

  // QoS
  bool use_sensor_data_qos = this->declare_parameter("use_sensor_data_qos", true);
  auto qos = use_sensor_data_qos ? rmw_qos_profile_sensor_data : rmw_qos_profile_default;
  camera_pub_ = image_transport::create_camera_publisher(this, "image_raw", qos);

  // 相机信息
  camera_name_ = this->declare_parameter("camera_name", "mindvision");
  camera_info_manager_ = std::make_unique<camera_info_manager::CameraInfoManager>(this, camera_name_);
  auto camera_info_url = this->declare_parameter(
    "camera_info_url", "package://rm_bringup/config/camera_info.yaml");

  if (camera_info_manager_->validateURL(camera_info_url)) {
    camera_info_manager_->loadCameraInfo(camera_info_url);
    camera_info_msg_ = camera_info_manager_->getCameraInfo();
  } else {
    FYT_WARN("MvCameraNode", "Invalid camera info URL: {}", camera_info_url.c_str());
  }

  // 动态参数回调
  on_set_parameters_callback_handle_ = this->add_on_set_parameters_callback(
    std::bind(&MvCameraNode::onSetParameters, this, std::placeholders::_1));

  // 采集线程
  capture_thread_ = std::thread{[this]() -> void {
    tSdkFrameHead frame_info;
    unsigned char *raw_buffer = nullptr;

    FYT_INFO("MvCameraNode", "Publishing image!");

    image_msg_.header.frame_id = "camera_optical_frame";
    image_msg_.encoding = "rgb8";

    while (rclcpp::ok()) {
      // 获取一帧原始数据
      CameraStatus ret = CameraGetImageBuffer(camera_handle_, &frame_info, &raw_buffer, 1000);
      if (ret == CAMERA_STATUS_SUCCESS) {
        // ISP 处理：将 Bayer/Raw 转为 RGB
        CameraImageProcess(camera_handle_, raw_buffer, rgb_buffer_, &frame_info);

        image_msg_.header.stamp = this->now();
        image_msg_.height = frame_info.iHeight;
        image_msg_.width = frame_info.iWidth;
        image_msg_.step = frame_info.iWidth * 3;
        image_msg_.data.resize(image_msg_.step * image_msg_.height);
        memcpy(image_msg_.data.data(), rgb_buffer_, image_msg_.data.size());

        camera_info_msg_.header = image_msg_.header;
        camera_pub_.publish(image_msg_, camera_info_msg_);

        // 释放原始数据缓存
        CameraReleaseImageBuffer(camera_handle_, raw_buffer);
        fail_count_ = 0;
      } else {
        FYT_WARN("MvCameraNode", "Get buffer failed! status: {}", ret);
        fail_count_++;
      }

      if (fail_count_ > 5) {
        FYT_FATAL("MvCameraNode", "Camera failed!");
        rclcpp::shutdown();
      }
    }
  }};
}

MvCameraNode::~MvCameraNode() {
  if (capture_thread_.joinable()) {
    capture_thread_.join();
  }
  if (camera_handle_ >= 0) {
    CameraStop(camera_handle_);
    CameraUnInit(camera_handle_);
  }
  if (rgb_buffer_) {
    free(rgb_buffer_);
    rgb_buffer_ = nullptr;
  }
  FYT_INFO("MvCameraNode", "MvCameraNode destroyed!");
}

void MvCameraNode::declareParameters() {
  // 分辨率
  int width = this->declare_parameter("resolution_width", 1280);
  int height = this->declare_parameter("resolution_height", 1024);
  int offsetX = this->declare_parameter("offsetX", 0);
  int offsetY = this->declare_parameter("offsetY", 0);

  tSdkImageResolution resolution;
  memset(&resolution, 0, sizeof(resolution));
  resolution.iIndex = 0xff;  // 自定义分辨率
  resolution.iWidth = width;
  resolution.iHeight = height;
  resolution.iWidthFOV = width;
  resolution.iHeightFOV = height;
  resolution.iHOffsetFOV = offsetX;
  resolution.iVOffsetFOV = offsetY;
  CameraSetImageResolution(camera_handle_, &resolution);
  FYT_INFO("MvCameraNode", "Resolution: {}x{}", width, height);

  // 关闭自动曝光，使用手动曝光
  CameraSetAeState(camera_handle_, FALSE);

  // 曝光时间（微秒）
  double exposure_time = this->declare_parameter("exposure_time", 3000);
  CameraSetExposureTime(camera_handle_, exposure_time);
  FYT_INFO("MvCameraNode", "Exposure time: {}", exposure_time);

  // 模拟增益
  double gain = this->declare_parameter("gain", 1.0);
  // MindVision SDK 增益是整数倍
  int analog_gain = static_cast<int>(gain);
  if (analog_gain < 1) analog_gain = 1;
  CameraSetAnalogGain(camera_handle_, analog_gain);
  FYT_INFO("MvCameraNode", "Analog gain: {}", analog_gain);
}

rcl_interfaces::msg::SetParametersResult MvCameraNode::onSetParameters(
  const std::vector<rclcpp::Parameter> & parameters)
{
  rcl_interfaces::msg::SetParametersResult result;
  result.successful = true;

  for (const auto & param : parameters) {
    if (param.get_name() == "exposure_time") {
      double val = (param.get_type() == rclcpp::ParameterType::PARAMETER_INTEGER)
                   ? static_cast<double>(param.as_int()) : param.as_double();
      CameraStatus status = CameraSetExposureTime(camera_handle_, val);
      if (status != CAMERA_STATUS_SUCCESS) {
        result.successful = false;
        result.reason = "Failed to set exposure time, status = " + std::to_string(status);
      }
    } else if (param.get_name() == "gain") {
      int analog_gain = static_cast<int>(param.as_double());
      if (analog_gain < 1) analog_gain = 1;
      CameraStatus status = CameraSetAnalogGain(camera_handle_, analog_gain);
      if (status != CAMERA_STATUS_SUCCESS) {
        result.successful = false;
        result.reason = "Failed to set gain, status = " + std::to_string(status);
      }
    } else {
      result.successful = false;
      result.reason = "Unknown parameter: " + param.get_name();
    }
  }
  return result;
}

}  // namespace fyt::camera_driver

#include "rclcpp_components/register_node_macro.hpp"
RCLCPP_COMPONENTS_REGISTER_NODE(fyt::camera_driver::MvCameraNode)
