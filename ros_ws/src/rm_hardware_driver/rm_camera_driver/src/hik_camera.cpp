// #include "rm_camera_driver/hik_camera.hpp"

// #include <rclcpp/logging.hpp>
// #include <rclcpp/utilities.hpp>
// #include <chrono>
// #include <thread>
// #include <vector>

// #include "rm_utils/logger/log.hpp"

// namespace fyt::camera_driver {

// HikCameraNode::HikCameraNode(const rclcpp::NodeOptions &options)
// : Node("hik_camera_node", options)
// {
//   FYT_REGISTER_LOGGER("HikCameraNode", "/tmp/hik_camera.log", INFO);
//   FYT_INFO("HikCameraNode", "Starting HikCameraNode!");

//   MV_CC_DEVICE_INFO_LIST device_list;
//   nRet_ = MV_CC_EnumDevices(MV_USB_DEVICE, &device_list);
//   FYT_INFO("HikCameraNode", "Found camera count = {}", device_list.nDeviceNum);

//   while (device_list.nDeviceNum == 0 && rclcpp::ok()) {
//     FYT_ERROR("HikCameraNode", "No camera found!");
//     FYT_INFO("HikCameraNode", "Enum state: {}", nRet_);
//     std::this_thread::sleep_for(std::chrono::seconds(1));
//     nRet_ = MV_CC_EnumDevices(MV_USB_DEVICE, &device_list);
//   }

//   MV_CC_CreateHandle(&camera_handle_, device_list.pDeviceInfo[0]);
//   MV_CC_OpenDevice(camera_handle_);

//   MV_CC_GetImageInfo(camera_handle_, &img_info_);

//   // 初始化两个buffer
//   raw_rgb_buffer_.resize(img_info_.nWidthValue * img_info_.nHeightValue * 3);
//   rotated_buffer_.resize(img_info_.nWidthValue * img_info_.nHeightValue * 3);

//   convert_param_.nWidth = img_info_.nWidthValue;
//   convert_param_.nHeight = img_info_.nHeightValue;
//   convert_param_.enDstPixelType = PixelType_Gvsp_RGB8_Packed;

//   bool use_sensor_data_qos = this->declare_parameter("use_sensor_data_qos", true);
//   auto qos = use_sensor_data_qos ? rmw_qos_profile_sensor_data : rmw_qos_profile_default;
//   camera_pub_ = image_transport::create_camera_publisher(this, "image_raw", qos);

//   declareParameters();

//   MV_CC_StartGrabbing(camera_handle_);

//   camera_name_ = this->declare_parameter("camera_name", "hik");
//   camera_info_manager_ = std::make_unique<camera_info_manager::CameraInfoManager>(this, camera_name_);
//   auto camera_info_url = this->declare_parameter("camera_info_url", "package://hik_camera/config/camera_info.yaml");

//   if (camera_info_manager_->validateURL(camera_info_url)) {
//     camera_info_manager_->loadCameraInfo(camera_info_url);
//     camera_info_msg_ = camera_info_manager_->getCameraInfo();
//   } else {
//     FYT_WARN("HikCameraNode", "Invalid camera info URL: {}", camera_info_url.c_str());
//   }

//   on_set_parameters_callback_handle_ = this->add_on_set_parameters_callback(
//     std::bind(&HikCameraNode::onSetParameters, this, std::placeholders::_1));

//   // 采集线程
//   capture_thread_ = std::thread{[this]() {
//     MV_FRAME_OUT out_frame;

//     FYT_INFO("HikCameraNode", "Publishing image!");

//     image_msg_.header.frame_id = "camera_optical_frame";
//     image_msg_.encoding = "rgb8";

//     while (rclcpp::ok()) {
//       nRet_ = MV_CC_GetImageBuffer(camera_handle_, &out_frame, 1000);
//       if (MV_OK == nRet_) {
//         // --- 像素格式转换 ---
//         convert_param_.pSrcData = out_frame.pBufAddr;
//         convert_param_.nSrcDataLen = out_frame.stFrameInfo.nFrameLen;
//         convert_param_.enSrcPixelType = out_frame.stFrameInfo.enPixelType;
//         convert_param_.pDstBuffer = raw_rgb_buffer_.data();
//         convert_param_.nDstBufferSize = static_cast<unsigned int>(raw_rgb_buffer_.size());

//         int conv_ret = MV_CC_ConvertPixelType(camera_handle_, &convert_param_);
//         if (conv_ret != MV_OK) {
//           FYT_ERROR("HikCameraNode", "ConvertPixelType failed: {}", conv_ret);
//           MV_CC_FreeImageBuffer(camera_handle_, &out_frame);
//           continue;
//         }

//         // --- 旋转180度 ---
//         MV_CC_ROTATE_IMAGE_PARAM rotate_param{};
//         rotate_param.enPixelType = convert_param_.enDstPixelType;
//         rotate_param.nWidth = img_info_.nWidthValue;
//         rotate_param.nHeight = img_info_.nHeightValue;
//         rotate_param.pSrcData = raw_rgb_buffer_.data();
//         rotate_param.nSrcDataLen = static_cast<unsigned int>(raw_rgb_buffer_.size());
//         rotate_param.pDstBuf = rotated_buffer_.data();
//         rotate_param.nDstBufLen = static_cast<unsigned int>(rotated_buffer_.size());
//         rotate_param.nDstBufSize = static_cast<unsigned int>(rotated_buffer_.size());
//         rotate_param.enRotationAngle = MV_IMAGE_ROTATE_180;

//         int rot_ret = MV_CC_RotateImage(camera_handle_, &rotate_param);
//         if (rot_ret != MV_OK) {
//           FYT_ERROR("HikCameraNode", "RotateImage failed: {}", rot_ret);
//           MV_CC_FreeImageBuffer(camera_handle_, &out_frame);
//           continue;
//         }

//         // --- 填充ROS消息 ---
//         image_msg_.header.stamp = this->now();
//         image_msg_.height = img_info_.nHeightValue;
//         image_msg_.width = img_info_.nWidthValue;
//         image_msg_.step = img_info_.nWidthValue * 3;
//         image_msg_.data = rotated_buffer_;

//         camera_info_msg_.header = image_msg_.header;
//         camera_pub_.publish(image_msg_, camera_info_msg_);

//         MV_CC_FreeImageBuffer(camera_handle_, &out_frame);
//         fail_count_ = 0;
//       } else {
//         FYT_WARN("HikCameraNode", "Get buffer failed! nRet_: {}", nRet_);
//         MV_CC_StopGrabbing(camera_handle_);
//         MV_CC_StartGrabbing(camera_handle_);
//         fail_count_++;
//       }

//       if (fail_count_ > 5) {
//         FYT_FATAL("HikCameraNode", "Camera failed!");
//         rclcpp::shutdown();
//       }
//     }
//   }};
// }

// HikCameraNode::~HikCameraNode() {
//   if (capture_thread_.joinable()) {
//     capture_thread_.join();
//   }
//   if (camera_handle_) {
//     MV_CC_StopGrabbing(camera_handle_);
//     MV_CC_CloseDevice(camera_handle_);
//     MV_CC_DestroyHandle(&camera_handle_);
//   }
//   FYT_INFO("HikCameraNode", "HikCameraNode destroyed!");
// }

// void HikCameraNode::declareParameters() {
//   rcl_interfaces::msg::ParameterDescriptor param_desc;
//   MVCC_FLOATVALUE f_value;
//   param_desc.integer_range.resize(1);
//   param_desc.integer_range[0].step = 1;

//   param_desc.description = "Exposure time in microseconds";
//   MV_CC_GetFloatValue(camera_handle_, "ExposureTime", &f_value);
//   param_desc.integer_range[0].from_value = f_value.fMin;
//   param_desc.integer_range[0].to_value = f_value.fMax;
//   double exposure_time = this->declare_parameter("exposure_time", 5000, param_desc);
//   MV_CC_SetFloatValue(camera_handle_, "ExposureTime", exposure_time);
//   FYT_INFO("HikCameraNode", "Exposure time: {}", exposure_time);

//   param_desc.description = "Gain";
//   MV_CC_GetFloatValue(camera_handle_, "Gain", &f_value);
//   param_desc.integer_range[0].from_value = f_value.fMin;
//   param_desc.integer_range[0].to_value = f_value.fMax;
//   double gain = this->declare_parameter("gain", f_value.fCurValue, param_desc);
//   MV_CC_SetFloatValue(camera_handle_, "Gain", gain);
//   FYT_INFO("HikCameraNode", "Gain: {}", gain);
// }

// rcl_interfaces::msg::SetParametersResult HikCameraNode::onSetParameters(
//   const std::vector<rclcpp::Parameter> & parameters)
// {
//   rcl_interfaces::msg::SetParametersResult result;
//   result.successful = true;

//   for (const auto & param : parameters) {
//     if (param.get_name() == "exposure_time") {
//       int status = MV_CC_SetFloatValue(camera_handle_, "ExposureTime", param.as_int());
//       if (MV_OK != status) {
//         result.successful = false;
//         result.reason = "Failed to set exposure time, status = " + std::to_string(status);
//       }
//     } else if (param.get_name() == "gain") {
//       int status = MV_CC_SetFloatValue(camera_handle_, "Gain", param.as_double());
//       if (MV_OK != status) {
//         result.successful = false;
//         result.reason = "Failed to set gain, status = " + std::to_string(status);
//       }
//     } else {
//       result.successful = false;
//       result.reason = "Unknown parameter: " + param.get_name();
//     }
//   }
//   return result;
// }

// }  // namespace fyt::camera_driver

// #include "rclcpp_components/register_node_macro.hpp"
// RCLCPP_COMPONENTS_REGISTER_NODE(fyt::camera_driver::HikCameraNode)

//正装
#include "rm_camera_driver/hik_camera.hpp"

#include <rclcpp/logging.hpp>
#include <rclcpp/utilities.hpp>
#include <chrono>
#include <thread>
// project
#include "rm_utils/logger/log.hpp"

namespace fyt::camera_driver {

HikCameraNode::HikCameraNode(const rclcpp::NodeOptions &options)
: Node("hik_camera_node", options)
{
  FYT_REGISTER_LOGGER("HikCameraNode", "/tmp/hik_camera.log", INFO);
  FYT_INFO("HikCameraNode", "Starting HikCameraNode!");

  MV_CC_DEVICE_INFO_LIST device_list;
  nRet_ = MV_CC_EnumDevices(MV_USB_DEVICE, &device_list);
  FYT_INFO("HikCameraNode", "Found camera count = {}", device_list.nDeviceNum);

  while (device_list.nDeviceNum == 0 && rclcpp::ok()) {
    FYT_ERROR("HikCameraNode", "No camera found!");
    FYT_INFO("HikCameraNode", "Enum state: {}", nRet_);
    std::this_thread::sleep_for(std::chrono::seconds(1));
    nRet_ = MV_CC_EnumDevices(MV_USB_DEVICE, &device_list);
  }

  MV_CC_CreateHandle(&camera_handle_, device_list.pDeviceInfo[0]);
  MV_CC_OpenDevice(camera_handle_);

  MV_CC_GetImageInfo(camera_handle_, &img_info_);
  image_msg_.data.reserve(img_info_.nHeightMax * img_info_.nWidthMax * 3);

  convert_param_.nWidth = img_info_.nWidthValue;
  convert_param_.nHeight = img_info_.nHeightValue;
  convert_param_.enDstPixelType = PixelType_Gvsp_RGB8_Packed;

  bool use_sensor_data_qos = this->declare_parameter("use_sensor_data_qos", true);
  auto qos = use_sensor_data_qos ? rmw_qos_profile_sensor_data : rmw_qos_profile_default;
  camera_pub_ = image_transport::create_camera_publisher(this, "image_raw", qos);

  declareParameters();

  MV_CC_StartGrabbing(camera_handle_);

  camera_name_ = this->declare_parameter("camera_name", "hik");
  camera_info_manager_ = std::make_unique<camera_info_manager::CameraInfoManager>(this, camera_name_);
  auto camera_info_url = this->declare_parameter("camera_info_url", "package://hik_camera/config/camera_info.yaml");

  if (camera_info_manager_->validateURL(camera_info_url)) {
    camera_info_manager_->loadCameraInfo(camera_info_url);
    camera_info_msg_ = camera_info_manager_->getCameraInfo();
  } else {
    FYT_WARN("HikCameraNode", "Invalid camera info URL: {}", camera_info_url.c_str());
  }

  on_set_parameters_callback_handle_ = this->add_on_set_parameters_callback(
    std::bind(&HikCameraNode::onSetParameters, this, std::placeholders::_1));

  capture_thread_ = std::thread{[this]() -> void {
    MV_FRAME_OUT out_frame;

    FYT_INFO("HikCameraNode", "Publishing image!");

    image_msg_.header.frame_id = "camera_optical_frame";
    image_msg_.encoding = "rgb8";

    while (rclcpp::ok()) {
      nRet_ = MV_CC_GetImageBuffer(camera_handle_, &out_frame, 1000);
      if (MV_OK == nRet_) {
        convert_param_.pDstBuffer = image_msg_.data.data();
        convert_param_.nDstBufferSize = image_msg_.data.size();
        convert_param_.pSrcData = out_frame.pBufAddr;
        convert_param_.nSrcDataLen = out_frame.stFrameInfo.nFrameLen;
        convert_param_.enSrcPixelType = out_frame.stFrameInfo.enPixelType;

        MV_CC_ConvertPixelType(camera_handle_, &convert_param_);

        image_msg_.header.stamp = this->now();
        image_msg_.height = out_frame.stFrameInfo.nHeight;
        image_msg_.width = out_frame.stFrameInfo.nWidth;
        image_msg_.step = out_frame.stFrameInfo.nWidth * 3;
        image_msg_.data.resize(image_msg_.width * image_msg_.height * 3);

        camera_info_msg_.header = image_msg_.header;
        camera_pub_.publish(image_msg_, camera_info_msg_);

        MV_CC_FreeImageBuffer(camera_handle_, &out_frame);
        fail_count_ = 0;
      } else {
        FYT_WARN("HikCameraNode", "Get buffer failed! nRet_: {}", nRet_);
        MV_CC_StopGrabbing(camera_handle_);
        MV_CC_StartGrabbing(camera_handle_);
        fail_count_++;
      }

      if (fail_count_ > 5) {
        FYT_FATAL("HikCameraNode", "Camera failed!");
        rclcpp::shutdown();
      }
    }
  }};
}

HikCameraNode::~HikCameraNode() {
  if (capture_thread_.joinable()) {
    capture_thread_.join();
  }
  if (camera_handle_) {
    MV_CC_StopGrabbing(camera_handle_);
    MV_CC_CloseDevice(camera_handle_);
    MV_CC_DestroyHandle(&camera_handle_);
  }
  FYT_INFO("HikCameraNode", "HikCameraNode destroyed!");
}

void HikCameraNode::declareParameters() {
  rcl_interfaces::msg::ParameterDescriptor param_desc;
  MVCC_FLOATVALUE f_value;
  param_desc.integer_range.resize(1);
  param_desc.integer_range[0].step = 1;

  param_desc.description = "Exposure time in microseconds";
  MV_CC_GetFloatValue(camera_handle_, "ExposureTime", &f_value);
  param_desc.integer_range[0].from_value = f_value.fMin;
  param_desc.integer_range[0].to_value = f_value.fMax;
  double exposure_time = this->declare_parameter("exposure_time", 5000, param_desc);
  MV_CC_SetFloatValue(camera_handle_, "ExposureTime", exposure_time);
  FYT_INFO("HikCameraNode", "Exposure time: {}", exposure_time);

  param_desc.description = "Gain";
  MV_CC_GetFloatValue(camera_handle_, "Gain", &f_value);
  param_desc.integer_range[0].from_value = f_value.fMin;
  param_desc.integer_range[0].to_value = f_value.fMax;
  double gain = this->declare_parameter("gain", f_value.fCurValue, param_desc);
  MV_CC_SetFloatValue(camera_handle_, "Gain", gain);
  FYT_INFO("HikCameraNode", "Gain: {}", gain);
}


rcl_interfaces::msg::SetParametersResult HikCameraNode::onSetParameters(
  const std::vector<rclcpp::Parameter> & parameters)
{
  rcl_interfaces::msg::SetParametersResult result;
  result.successful = true;

  for (const auto & param : parameters) {
    if (param.get_name() == "exposure_time") {
      int status = MV_CC_SetFloatValue(camera_handle_, "ExposureTime", param.as_int());
      if (MV_OK != status) {
        result.successful = false;
        result.reason = "Failed to set exposure time, status = " + std::to_string(status);
      }
    } else if (param.get_name() == "gain") {
      int status = MV_CC_SetFloatValue(camera_handle_, "Gain", param.as_double());
      if (MV_OK != status) {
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
RCLCPP_COMPONENTS_REGISTER_NODE(fyt::camera_driver::HikCameraNode)

