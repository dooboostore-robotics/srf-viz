#include "web/channel/topic_rules.hpp"

namespace srf_viz::web::topic_rules {

std::string base_topic(const std::string& wire) { return wire.substr(0, wire.find('\0')); }

namespace {

// 표시용 고주기 토픽: 브라우저 큐에 같은 토픽이 이미 있으면 최신 프레임으로 교체한다.
// (이벤트/명령 토픽은 절대 합치지 않는다.)
bool latest_only(const std::string& wire) {
  const std::string topic = base_topic(wire);
  // tf · tf_static 은 노드마다 별도 프레임으로 오므로 합치거나 솎으면 안 된다
  // (관절 · map→odom · URDF 고정 관절이 서로 다른 메시지다). tf 는 로봇 하나에 100 KB/s 가 안 된다.
  return topic == "joint_states" || topic == "odom" ||
         topic == "odometry/filtered" || topic == "scan" || topic == "scan_raw" || topic == "imu" ||
         topic == "diagnostics_agg" || topic == "diagnostics_toplevel_state" || topic == "local_plan" || topic == "moveit_state" ||
         topic == "moveit_status" || topic == "arm_status" || topic == "slam_status" ||
         topic == "goal_status" || topic == "collision_status" || topic == "rl_nav_status" ||
         topic == "camera/color/image_raw" || topic == "camera/depth/image_rect_raw";
}

// 큐가 밀려도 절대 먼저 버리면 안 되는 프레임(지도/모델/이벤트). 고주기 표시 토픽을 먼저 버린다.
bool keep_frame(const std::string& wire) {
  const std::string topic = base_topic(wire);
  return topic == "map" || topic == "global_costmap/costmap" ||
         topic == "local_costmap/costmap" || topic == "robot_description" ||
         topic == "tf_static" || topic == "map_list" || topic == "moveit_path" ||
         topic == "moveit_arm";
}

}  // namespace

int throttle_period_ms(const std::string& wire) {
  const std::string topic = base_topic(wire);
  if (topic == "joint_states") return 33;                          // 30Hz
  if (topic == "odom" || topic == "odometry/filtered") return 50;  // 20Hz
  if (topic == "local_plan") return 100;                           // 10Hz
  return 0;
}

bool cacheable(const std::string& wire) {
  const std::string topic = base_topic(wire);
  return topic == "map" || topic == "global_costmap/costmap" || topic == "local_costmap/costmap" ||
         topic == "map_list" || topic == "map_status" || topic == "map_name" || topic == "map_markers" ||
         topic == "slam_status" ||
         topic == "goal_status" || topic == "collision_status" || topic == "robot_description" ||
         topic == "rl_nav_model_list" || topic == "rl_nav_status" || topic == "moveit_status" ||
         topic == "moveit_state" || topic == "moveit_target_pose" || topic == "moveit_arm" ||
         topic == "moveit_path" || topic == "arm_status" || topic == "tf_static";
}

WebSocketSession::Delivery delivery(const std::string& wire, bool keep, bool newest) {
  return {.key = wire, .keep = keep || newest || keep_frame(wire), .newest = newest, .replaces_waiting = latest_only(wire)};
}

}  // namespace srf_viz::web::topic_rules
