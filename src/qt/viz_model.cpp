#include "srf_viz/qt/viz_model.hpp"

#include <algorithm>
#include <cstdio>
#include <chrono>
#include <utility>

#include "srf_engine/math.hpp"
#include "srf_engine/msgs/rcl_interfaces.hpp"
#include "srf_engine/parameter_rpc.hpp"
#include "srf_engine/msgs/controller_manager_msgs.hpp"
#include "srf_engine/net/net_peer.hpp"
#include "srf_engine/net/topic_codec.hpp"
#include "srf_viz/core/models/apps/app_card.hpp"
#include "srf_viz/core/robots.hpp"
#include "srf_viz/qt/robot_model.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::qt {

namespace {
constexpr const char* kRosoutTopic = "rosout";
}

VizModel::VizModel(srf_engine::Context& context)
    : context_(context), node_(context, "Viz"), robot_model_(std::make_unique<RobotModel>(*this)) {
  // srf_tf::TransformListener 대신 직접 받는다 — 보는 로봇의 TF 만 넣으려고 (로봇마다 odom → base_link 가 있다)
  node_.subscribe<srf_engine::msgs::TFMessage>(
      srf_tf::TF_TOPIC_NAME, [this](const srf_engine::msgs::TFMessage& message) { store_tf(message, false); },
      srf_engine::QOS_TF, srf_engine::CallbackGroup::Reentrant);
  node_.subscribe<srf_engine::msgs::TFMessage>(
      srf_tf::TF_STATIC_TOPIC_NAME, [this](const srf_engine::msgs::TFMessage& message) { store_tf(message, true); },
      srf_engine::QOS_TF_STATIC, srf_engine::CallbackGroup::Reentrant);
  subscribe_latest<srf_engine::msgs::LaserScan>("scan", scan_, srf_engine::QOS_SENSOR_DATA);
  subscribe_latest<srf_engine::msgs::Imu>("imu", imu_, srf_engine::QOS_SENSOR_DATA);
  subscribe_latest<srf_engine::msgs::Odometry>("odom", odom_, srf_engine::QOS_SENSOR_DATA);
  subscribe_latest<srf_engine::msgs::Odometry>("odometry/filtered", filtered_, srf_engine::QOS_SENSOR_DATA);
  subscribe_latest<srf_engine::msgs::OccupancyGrid>("map", map_, srf_engine::QOS_LATCHED);
  subscribe_latest<srf_engine::msgs::OccupancyGrid>("global_costmap/costmap", global_costmap_, srf_engine::QOS_LATCHED);
  subscribe_latest<srf_engine::msgs::OccupancyGrid>("local_costmap/costmap", local_costmap_, srf_engine::QOS_LATCHED);
  subscribe_latest<srf_engine::msgs::PointCloud2>("global_costmap/costmap_voxels", global_costmap_voxels_, srf_engine::QOS_LATCHED);
  subscribe_latest<srf_engine::msgs::PointCloud2>("local_costmap/costmap_voxels", local_costmap_voxels_, srf_engine::QOS_LATCHED);
  subscribe_latest<srf_engine::msgs::Path>("plan", plan_, srf_engine::QOS_LATCHED);
  subscribe_latest<srf_engine::msgs::Path>("local_plan", local_plan_, srf_engine::QOS_SENSOR_DATA);
  {
    std::lock_guard<std::mutex> lock(mutex_);
    stats_["diagnostics"] =
        Stat{std::string(srf_engine::msgs::message_type_name<srf_engine::msgs::DiagnosticArray>()), 0, 0.0, 0.0};
  }
  node_.subscribe<srf_engine::msgs::DiagnosticArray>(
      "diagnostics", [this](const srf_engine::msgs::DiagnosticArray& message) { store_diagnostics(message); },
      srf_engine::QOS_DIAGNOSTICS);
  subscribe_latest<srf_engine::msgs::String>(srf_engine::ROBOT_DESCRIPTION_TOPIC_NAME, robot_description_, srf_engine::QOS_LATCHED);
  subscribe_latest<srf_engine::msgs::String>("map_list", map_list_, srf_engine::QOS_LATCHED);
  subscribe_latest<srf_engine::msgs::String>("map_status", map_status_, srf_engine::QOS_LATCHED);
  subscribe_latest<srf_engine::msgs::String>("goal_status", goal_status_, srf_engine::QOS_LATCHED);
  subscribe_latest<srf_engine::msgs::String>("collision_status", collision_status_, srf_engine::QOS_LATCHED);
  subscribe_latest<srf_engine::msgs::String>("arm_status", arm_status_, srf_engine::QOS_DEFAULT);
  subscribe_latest<srf_engine::msgs::String>("rl_nav_status", rl_nav_status_, srf_engine::QOS_DEFAULT);
  subscribe_latest<srf_engine::msgs::String>("moveit_status", moveit_status_, srf_engine::QOS_DEFAULT);
  subscribe_latest<srf_engine::msgs::String>("moveit_state", moveit_state_, srf_engine::QOS_DEFAULT);
  subscribe_latest<srf_engine::msgs::PoseStamped>("moveit_target_pose", moveit_target_pose_, srf_engine::QOS_DEFAULT);
  subscribe_latest<srf_engine::msgs::Path>("moveit_arm", moveit_arm_, srf_engine::QOS_DEFAULT);
  subscribe_latest<srf_engine::msgs::Path>("moveit_path", moveit_path_, srf_engine::QOS_DEFAULT);
  subscribe_latest<srf_engine::msgs::JointState>("joint_states", joint_states_, srf_engine::QOS_DEFAULT);
  subscribe_latest<srf_engine::msgs::String>("slam_status", slam_status_, srf_engine::QOS_LATCHED);
  subscribe_stats_only(srf_tf::TF_TOPIC_NAME, "tf2_msgs/TFMessage", srf_engine::QOS_TF);
  subscribe_stats_only(srf_tf::TF_STATIC_TOPIC_NAME, "tf2_msgs/TFMessage", srf_engine::QOS_TF_STATIC);
  subscribe_stats_only(kRosoutTopic, "rcl_interfaces/Log", srf_engine::QOS_DEFAULT);
  node_.subscribe<srf_engine::msgs::Log>(kRosoutTopic, [this](const srf_engine::msgs::Log& log) { store_log(log); }, srf_engine::QOS_DEFAULT);
  node_.subscribe<srf_engine::msgs::String>("srf/apps", [this](const srf_engine::msgs::String& message) {
    const auto card = srf_viz::core::AppCard::parse(message.data);
    if (!card) return;
    std::lock_guard<std::mutex> lock(mutex_);
    mark_seen();  // 고르지 않은 App 은 이것만 보낸다
    if (card->receives) silent_.erase(card->app);
    else silent_.insert(card->app);
  }, srf_engine::QOS_DEFAULT);
  reception_.from_all("srf/apps");
}

VizModel::~VizModel() {
  for (const auto* all : {&extra_subscriptions_, &counters_})
    for (const auto& [topic, subscription] : *all) subscription->cancel();
  node_.shutdown();
}

void VizModel::count_message(const std::string& topic) {
  if (reception_.muted(topic)) {
    return;
  }
  const double now = monotonic_now();
  auto& stat = stats_[topic];
  if (const auto from = srf_engine::net::message_origin(); from.remote()) stat.apps[from.name].tick();
  ++stat.count;
  if (stat.count == 1) {
    stat.first = now;
  }
  stat.last = now;
}

void VizModel::set_topic_subscribed(const std::string& topic, bool on) {
  if (!on) {
    const auto found = extra_subscriptions_.find(topic);
    if (found == extra_subscriptions_.end()) return reception_.mute(topic, true);  // 코어 · 플러그인의 구독은 두고 받지만 않는다
    found->second->cancel();
    extra_subscriptions_.erase(found);
    std::lock_guard<std::mutex> lock(mutex_);
    stats_.erase(topic);
    return;
  }
  reception_.mute(topic, false);
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (stats_.count(topic) != 0) return;
  }
  const auto type = remote_topics_.find(topic);
  if (type == remote_topics_.end()) return;
  if (auto subscription = count_only(topic, type->second)) extra_subscriptions_.emplace(topic, std::move(subscription));
}

std::shared_ptr<srf_engine::detail::SubscriptionBase> VizModel::count_only(const std::string& topic, const std::string& type) {
  const auto* codec = srf_engine::net::find_topic_type(type);
  if (codec == nullptr) return nullptr;  // 이 viz 가 풀 수 없는 타입 (register_topic_type 이 없다)
  {
    std::lock_guard<std::mutex> lock(mutex_);
    stats_[topic] = Stat{type, 0, 0.0, 0.0, false};
  }
  return codec->subscribe(
      context_.topics(), topic,
      [this, topic](const void*) {
        std::lock_guard<std::mutex> lock(mutex_);
        count_message(topic);
      },
      srf_engine::QOS_DEFAULT, node_.name());
}

void VizModel::follow_plugins() {
  std::map<std::string, std::pair<std::string, int>> subscribed;  // 토픽 → 형식, 이 노드의 구독 수 (counters_ 의 것까지)
  for (const auto& endpoint : context_.topics().endpoints())
    if (!endpoint.publisher && endpoint.node == node_.name()) subscribed.try_emplace(endpoint.topic, endpoint.type, 0).first->second.second++;
  std::erase_if(counters_, [&](const auto& counter) {
    const auto found = subscribed.find(counter.first);
    if (found != subscribed.end() && found->second.second > 1) return false;
    if (found != subscribed.end()) subscribed.erase(found);
    counter.second->cancel();  // 세는 것만 남았다: 이것 때문에 계속 받지 않게
    std::lock_guard<std::mutex> lock(mutex_);
    stats_.erase(counter.first);
    return true;
  });
  for (const auto& [topic, entry] : subscribed) {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (stats_.count(topic) != 0) continue;
    }
    if (auto counter = count_only(topic, entry.first)) counters_.emplace(topic, std::move(counter));
  }
}

std::map<std::string, std::string> VizModel::remote_topics() {
  auto* network = context_.peer_network();
  if (network == nullptr) {
    return {};
  }
  if (const double now = monotonic_now(); now - remote_requested_ > 2.0) {
    network->request_remote_topics();
    remote_requested_ = now;
  }
  remote_topics_ = network->remote_topics();
  return remote_topics_;
}

void VizModel::subscribe_stats_only(const std::string& topic, const std::string& type, srf_engine::QoS qos) {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    stats_[topic] = Stat{type, 0, 0.0, 0.0, qos.latched()};
  }
  if (topic == srf_tf::TF_TOPIC_NAME) {
    node_.subscribe<srf_engine::msgs::TFMessage>(
        topic,
        [this, topic](const srf_engine::msgs::TFMessage&) {
          std::lock_guard<std::mutex> lock(mutex_);
          count_message(topic);
        },
        qos);
  } else if (topic == srf_tf::TF_STATIC_TOPIC_NAME) {
    node_.subscribe<srf_engine::msgs::TFMessage>(
        topic,
        [this, topic](const srf_engine::msgs::TFMessage&) {
          std::lock_guard<std::mutex> lock(mutex_);
          count_message(topic);
        },
        qos);
  } else if (topic == kRosoutTopic) {
    node_.subscribe<srf_engine::msgs::Log>(
        topic,
        [this, topic](const srf_engine::msgs::Log&) {
          std::lock_guard<std::mutex> lock(mutex_);
          count_message(topic);
        },
        qos);
  }
}

void VizModel::store_log(const srf_engine::msgs::Log& log) {
  std::lock_guard<std::mutex> lock(mutex_);
  mark_seen();
  if (reception_.muted(kRosoutTopic)) {
    return;
  }
  logs_.push_back(log);
  while (logs_.size() > 50) {
    logs_.pop_front();
  }
}

void VizModel::store_diagnostics(const srf_engine::msgs::DiagnosticArray& message) {
  std::lock_guard<std::mutex> lock(mutex_);
  mark_seen();
  if (reception_.muted("diagnostics")) {
    return;
  }
  auto merged = diagnostics_ ? std::make_shared<srf_engine::msgs::DiagnosticArray>(*diagnostics_)
                             : std::make_shared<srf_engine::msgs::DiagnosticArray>();
  merged->header = message.header;
  for (const auto& status : message.status) {
    bool replaced = false;
    for (auto& existing : merged->status) {
      if (existing.name == status.name) {
        existing = status;
        replaced = true;
        break;
      }
    }
    if (!replaced) {
      merged->status.push_back(status);
    }
  }
  diagnostics_ = std::move(merged);
  count_message("diagnostics");
}

double VizModel::monotonic_now() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void VizModel::set_fixed_frame(std::string frame) {
  fixed_frame_ = std::move(frame);
}

std::shared_ptr<const srf_engine::msgs::LaserScan> VizModel::scan() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return scan_;
}
std::shared_ptr<const srf_engine::msgs::Imu> VizModel::imu() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return imu_;
}
std::shared_ptr<const srf_engine::msgs::Odometry> VizModel::odom() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return odom_;
}
std::shared_ptr<const srf_engine::msgs::Odometry> VizModel::filtered() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return filtered_;
}
std::shared_ptr<const srf_engine::msgs::OccupancyGrid> VizModel::map() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return map_;
}
std::shared_ptr<const srf_engine::msgs::PointCloud2> VizModel::global_costmap_voxels() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return global_costmap_voxels_;
}
std::shared_ptr<const srf_engine::msgs::PointCloud2> VizModel::local_costmap_voxels() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return local_costmap_voxels_;
}
std::shared_ptr<const srf_engine::msgs::OccupancyGrid> VizModel::global_costmap() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return global_costmap_;
}
std::shared_ptr<const srf_engine::msgs::OccupancyGrid> VizModel::local_costmap() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return local_costmap_;
}
std::shared_ptr<const srf_engine::msgs::Path> VizModel::plan() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return plan_;
}
std::shared_ptr<const srf_engine::msgs::Path> VizModel::local_plan() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return local_plan_;
}
std::shared_ptr<const srf_engine::msgs::DiagnosticArray> VizModel::diagnostics() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return diagnostics_;
}
std::shared_ptr<const srf_engine::msgs::String> VizModel::robot_description() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return robot_description_;
}

std::shared_ptr<const srf_engine::msgs::String> VizModel::map_list() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return map_list_;
}

std::shared_ptr<const srf_engine::msgs::String> VizModel::map_status() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return map_status_;
}

std::shared_ptr<const srf_engine::msgs::String> VizModel::goal_status() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return goal_status_;
}

std::shared_ptr<const srf_engine::msgs::String> VizModel::collision_status() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return collision_status_;
}

std::shared_ptr<const srf_engine::msgs::String> VizModel::arm_status() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return arm_status_;
}

std::shared_ptr<const srf_engine::msgs::String> VizModel::rl_nav_status() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return rl_nav_status_;
}

std::shared_ptr<const srf_engine::msgs::String> VizModel::moveit_status() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return moveit_status_;
}

std::shared_ptr<const srf_engine::msgs::String> VizModel::moveit_state() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return moveit_state_;
}

std::shared_ptr<const srf_engine::msgs::PoseStamped> VizModel::moveit_target_pose() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return moveit_target_pose_;
}

std::shared_ptr<const srf_engine::msgs::Path> VizModel::moveit_arm() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return moveit_arm_;
}

std::shared_ptr<const srf_engine::msgs::Path> VizModel::moveit_path() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return moveit_path_;
}

std::shared_ptr<const srf_engine::msgs::JointState> VizModel::joint_states() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return joint_states_;
}

std::shared_ptr<const srf_engine::msgs::String> VizModel::slam_status() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return slam_status_;
}


std::vector<srf_engine::msgs::Log> VizModel::logs() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return {logs_.begin(), logs_.end()};
}

std::vector<VizModel::TopicRow> VizModel::topic_rows() const {
  const double now = monotonic_now();
  std::map<std::string, srf_engine::SubscriptionStats> counted;
  for (const auto& info : context_.topics().topic_info()) counted[info.topic] = info.stats;
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<TopicRow> rows;
  rows.reserve(stats_.size());
  for (const auto& [topic, stat] : stats_) {
    const double span = stat.last - stat.first;
    const double hz = stat.count > 1 && span > 0.0 ? static_cast<double>(stat.count - 1) / span : 0.0;
    const bool extra = extra_subscriptions_.count(topic) != 0;
    rows.push_back(TopicRow{topic, stat.type, stat.count, hz, stat.count > 0 && now - stat.last < 2.0,
                            !reception_.muted(topic), !extra, stat.latched, counted[topic]});
  }
  for (const auto& [topic, type] : remote_topics_) {  // 코어가 안 받는 토픽 — 웹 카탈로그처럼 꺼진 채 보인다
    if (stats_.count(topic) == 0) {
      rows.push_back(TopicRow{topic, type, 0, 0.0, false, false, false, false, {}});
    }
  }
  std::sort(rows.begin(), rows.end(), [](const TopicRow& a, const TopicRow& b) { return a.topic < b.topic; });
  return rows;
}

std::vector<VizModel::AppTopicRows> VizModel::app_topic_rows() {
  const auto apps = targets();
  app_topics_.tick(apps);
  follow_plugins();
  const auto all = topic_rows();
  if (apps.empty()) return {{"", all}};
  core::AppTopics::Topics types;
  for (const auto& row : all) types.emplace(row.topic, row.type);
  std::vector<AppTopicRows> out;
  for (const auto& app : apps) {
    AppTopicRows group{app, {}};
    for (const auto& [topic, type] : app_topics_.of(app, types)) {
      const auto known = std::find_if(all.begin(), all.end(), [&name = topic](const auto& row) { return row.topic == name; });
      TopicRow row = known == all.end() ? TopicRow{topic, type, 0, 0.0, false, false, false, false, {}} : *known;
      std::lock_guard<std::mutex> lock(mutex_);
      core::Rate rate;  // 이 App 에게서 받은 것이 없으면 0
      if (const auto stat = stats_.find(topic); stat != stats_.end())
        if (const auto from = stat->second.apps.find(app); from != stat->second.apps.end()) rate = from->second;
      row.count = rate.count();
      row.hz = rate.hz();
      row.recent = rate.age().value_or(1e9) < 2.0;
      group.rows.push_back(std::move(row));
    }
    out.push_back(std::move(group));
  }
  return out;
}

std::optional<srf_engine::msgs::PoseStamped> VizModel::pose_in_fixed(const std::string& frame, std::optional<double> stamp) const {
  if (frame.empty() || frame == fixed_frame_) {
    srf_engine::msgs::PoseStamped pose;
    pose.header.frame_id = fixed_frame_;
    pose.pose.orientation.w = 1.0;
    return pose;
  }
  const auto lookup = [&](const std::string& target) {
    try {
      return std::optional<srf_engine::msgs::TransformStamped>(
          buffer_.lookup_transform(target, frame, stamp));
    } catch (const srf_tf::TransformException&) {
      return std::optional<srf_engine::msgs::TransformStamped>{};
    }
  };
  auto transform = lookup(fixed_frame_);
  // SLAM idle/지도 없음: map→odom이 없으면 odom 기준으로 표시한다.
  // (웹 viz의 frameTransform과 같은 fallback)
  if (!transform && fixed_frame_ == "map") {
    transform = lookup("odom");
  }
  if (!transform) {
    return std::nullopt;
  }
  srf_engine::msgs::PoseStamped pose;
  pose.header.stamp = transform->header.stamp;
  pose.header.frame_id = fixed_frame_;
  pose.pose.position = {transform->transform.translation.x, transform->transform.translation.y,
                        transform->transform.translation.z};
  pose.pose.orientation = transform->transform.rotation;
  return pose;
}

std::optional<srf_engine::msgs::TransformStamped> VizModel::transform_in_fixed(const std::string& frame) const {
  if (frame.empty()) {
    return std::nullopt;
  }
  try {
    return buffer_.lookup_transform(fixed_frame_, frame, std::nullopt);
  } catch (const srf_tf::TransformException&) {
    if (fixed_frame_ == "map") {
      try {
        return buffer_.lookup_transform("odom", frame, std::nullopt);
      } catch (const srf_tf::TransformException&) {
      }
    }
    return std::nullopt;
  }
}

bool VizModel::parameter_read_only(const std::string& node_name, const std::string& name) {
  using namespace srf_engine::msgs::rcl_interfaces;
  DescribeParametersRequest request;
  request.names = {name};
  try {
    const auto response = node_.call_service<DescribeParametersRequest, DescribeParametersResponse>(node_name + "/describe_parameters", request);
    return !response.descriptors.empty() && response.descriptors[0].read_only;
  } catch (const std::exception&) {
    return false;
  }
}

bool VizModel::set_parameters(const std::string& node_name,
                              const std::map<std::string, srf_engine::ParamValue>& values,
                              std::string& error) {
  using namespace srf_engine::msgs::rcl_interfaces;
  SetParametersRequest request;
  for (const auto& [name, value] : values) {
    srf_engine::msgs::rcl_interfaces::Parameter parameter;
    parameter.name = name;
    parameter.value = srf_engine::parameter_value_message(value);
    request.parameters.push_back(std::move(parameter));
  }
  try {
    const auto response =
        node_.call_service<SetParametersRequest, SetParametersResponse>(
            node_name + "/set_parameters", request);
    for (const auto& result : response.results) {
      if (!result.successful) {
        error = result.reason;
        return false;
      }
    }
    return true;
  } catch (const std::exception& exception) {
    error = srf_viz::i18n::local_message(exception);
    return false;
  }
}

std::optional<srf_engine::ParamValue> VizModel::get_parameter(const std::string& node_name,
                                                  const std::string& name) {
  using namespace srf_engine::msgs::rcl_interfaces;
  GetParametersRequest request;
  request.names = {name};
  try {
    const auto response =
        node_.call_service<GetParametersRequest, GetParametersResponse>(
            node_name + "/get_parameters", request);
    if (response.values.empty() ||
        response.values[0].type == static_cast<std::uint8_t>(ParameterType::NotSet)) {
      return std::nullopt;
    }
    return srf_engine::param_value_from_message(response.values[0]);
  } catch (const std::exception&) {
    return std::nullopt;
  }
}

bool VizModel::switch_controller(const std::vector<std::string>& start,
                                 const std::vector<std::string>& stop, int strictness,
                                 std::string& error) {
  srf_engine::msgs::controller_manager_msgs::SwitchControllerRequest request;
  request.start_controllers = start;
  request.stop_controllers = stop;
  request.strictness = strictness;
  try {
    const auto response =
        node_.call_service<srf_engine::msgs::controller_manager_msgs::SwitchControllerRequest,
                           srf_engine::msgs::controller_manager_msgs::SwitchControllerResponse>(
            "controller_manager/switch_controller", request);
    error = response.message;
    return response.ok;
  } catch (const std::exception& exception) {
    error = srf_viz::i18n::local_message(exception);
    return false;
  }
}

bool VizModel::trigger(const std::string& service, std::string& message) {
  try {
    const auto response = node_.call_service<srf_engine::msgs::TriggerRequest, srf_engine::msgs::TriggerResponse>(
        service, srf_engine::msgs::TriggerRequest{});
    message = response.message;
    return response.success;
  } catch (const std::exception& exception) {
    message = srf_viz::i18n::local_message(exception);
    return false;
  }
}

void VizModel::publish_cmd_vel(double linear, double angular, double lateral, double vertical) {
  srf_engine::msgs::Twist twist;
  twist.linear.x = linear;
  twist.linear.y = lateral;
  twist.linear.z = vertical;
  twist.angular.z = angular;
  // twist_mux의 teleop priority(100)를 타도록 cmd_vel_teleop로 보낸다.
  // cmd_vel로 직접 보내면 smoother/collision monitor 출력과 경쟁한다. 대상 모두에게 (로봇이 없으면 모두)
  const auto names = targets();
  if (names.empty()) {
    if (!robots().empty()) return;  // 로봇이 붙었는데 대상이 아직 없다 (1 초 안): 모두에게 몰지 않는다
    const srf_engine::net::detail::PublishTargetScope all(srf_engine::net::AppFilter{});
    node_.publish("cmd_vel_teleop", twist, srf_engine::QOS_CMD_VEL);
    return;
  }
  node_.publish("cmd_vel_teleop", twist, srf_engine::QOS_CMD_VEL, srf_engine::net::apps_named(names));
}

bool VizModel::from_focus() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return focus_.empty() || srf_engine::net::message_origin().name == focus_;
}

void VizModel::store_tf(const srf_engine::msgs::TFMessage& message, bool is_static) {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    mark_seen();
    if (const auto origin = srf_engine::net::message_origin(); origin.remote()) {
      auto& table = is_static ? origins_[origin.name].tf_static : origins_[origin.name].tf;
      for (const auto& stamped : message.transforms) table[stamped.child_frame_id] = stamped;
    }
  }
  if (!from_focus()) {
    return;
  }
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (reception_.muted(is_static ? srf_tf::TF_STATIC_TOPIC_NAME : srf_tf::TF_TOPIC_NAME)) {
      return;
    }
  }
  for (const auto& stamped : message.transforms) {
    try {
      buffer_.set_transform(stamped, is_static);
    } catch (const std::exception& error) {  // 잘못된 변환 하나가 나머지를 막으면 안 된다
      node_.logger().warn("TF not stored (%s -> %s): %s", stamped.header.frame_id.c_str(),
                          stamped.child_frame_id.c_str(), error.what());
    }
  }
}

void VizModel::set_focus_robot(const std::string& name) {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!name.empty()) targets_.insert(name);  // ★ 은 늘 대상 안
    wanted_focus_.clear();                     // 이제 고른 것이 ★: 저장해 둔 로봇이 나중에 붙어도 바꾸지 않는다
  }
  if (name != focus_robot()) show_robot(name);
  reception_.pick(targets());
}

void VizModel::show_robot(const std::string& name) {
  std::vector<std::pair<srf_engine::msgs::TransformStamped, bool>> restored;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    focus_ = name;
    const auto found = origins_.find(name);
    if (name.empty()) {
      reset_app_values();
    } else {  // 그 로봇이 낸 마지막 값으로 되살린다 (아직 아무것도 안 냈으면 빈다)
      for (const auto& restore : restorers_) restore(found == origins_.end() ? nullptr : &found->second);
      if (found != origins_.end()) {
        for (const auto& [child, stamped] : found->second.tf_static) restored.push_back({stamped, true});
        for (const auto& [child, stamped] : found->second.tf) restored.push_back({stamped, false});
      }
    }
  }
  buffer_.clear();
  for (const auto& [stamped, is_static] : restored) {
    try {
      buffer_.set_transform(stamped, is_static);
    } catch (const std::exception&) {  // 잘못된 변환 하나는 건너뛴다
    }
  }
  // shortcut: thread_local 대상을 화면 스레드에 걸어 둔다 — 화면 스레드에서 내는 발행 · 서비스 호출이 모두 이 로봇에게 간다
  srf_engine::net::detail::publish_target() =
      name.empty() ? srf_engine::net::AppFilter{} : srf_engine::net::app_named(name);
}

void VizModel::reset_app_values() {
  scan_.reset(), imu_.reset(), odom_.reset(), filtered_.reset(), map_.reset(), global_costmap_.reset();
  local_costmap_.reset(), global_costmap_voxels_.reset(), local_costmap_voxels_.reset(), plan_.reset();
  local_plan_.reset(), robot_description_.reset();
}

void VizModel::clear_app_data() {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    reset_app_values();
    origins_.clear();
  }
  buffer_.clear();
}

namespace {
// 한 로봇의 변환들로 root → frame 을 잇는다 (부모를 따라 올라간다). 못 이으면 nullopt
std::optional<srf_engine::msgs::Transform> chain(const std::map<std::string, srf_engine::msgs::TransformStamped>& tf,
                                                 const std::map<std::string, srf_engine::msgs::TransformStamped>& tf_static,
                                                 const std::string& root, std::string frame) {
  srf_engine::msgs::Transform total;
  total.rotation.w = 1.0;
  for (int depth = 0; depth < 32 && frame != root; ++depth) {
    auto found = tf.find(frame);
    if (found == tf.end()) {
      found = tf_static.find(frame);
      if (found == tf_static.end()) return std::nullopt;
    }
    total = srf_engine::math::compose(found->second.transform, total);
    frame = found->second.header.frame_id;
  }
  if (frame != root) return std::nullopt;
  return total;
}
}  // namespace

std::vector<VizModel::AppSnapshot> VizModel::app_snapshots() const {
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<AppSnapshot> snapshots;
  for (const auto& [name, data] : origins_) {
    if (!targets_.empty() && targets_.count(name) == 0) continue;  // 헤더에서 고른 대상만 그린다
    AppSnapshot snapshot;
    snapshot.name = name;
    const auto latest = [&data = data](const std::string& topic) {
      const auto found = data.latest.find(topic);
      return found == data.latest.end() ? nullptr : found->second;
    };
    snapshot.scan = std::static_pointer_cast<const srf_engine::msgs::LaserScan>(latest("scan"));
    snapshot.plan = std::static_pointer_cast<const srf_engine::msgs::Path>(latest("plan"));
    snapshot.local_plan = std::static_pointer_cast<const srf_engine::msgs::Path>(latest("local_plan"));
    for (const char* root : {"map", "odom"}) {  // SLAM 이 없으면 odom 기준 (pose_in_fixed 와 같다)
      for (const char* base : {"base_footprint", "base_link"}) {
        if (!snapshot.base) snapshot.base = chain(data.tf, data.tf_static, root, base);
      }
      if (snapshot.base) {
        if (const auto body = chain(data.tf, data.tf_static, root, "base_link")) snapshot.base->translation.z = body->translation.z;  // 드론: base_footprint 는 바닥에 남는다
        if (snapshot.scan) snapshot.scan_frame = chain(data.tf, data.tf_static, root, snapshot.scan->header.frame_id);
        if (name != focus_)
          for (const auto* frames : {&data.tf, &data.tf_static})
            for (const auto& [frame, stamped] : *frames)
              if (const auto at = chain(data.tf, data.tf_static, root, frame)) snapshot.frames.push_back(*at);
        break;
      }
    }
    snapshots.push_back(std::move(snapshot));
  }
  return snapshots;
}

void VizModel::mark_seen() {
  if (const auto from = srf_engine::net::message_origin(); from.remote()) {
    seen_[from.name] = monotonic_now();
    char id[17];
    std::snprintf(id, sizeof(id), "%016llx", static_cast<unsigned long long>(from.id));
    ids_[from.name] = id;
  }
}

std::string VizModel::app_label(const std::string& name) const {
  std::lock_guard<std::mutex> lock(mutex_);
  const auto found = ids_.find(name);
  return srf_viz::core::app_label(name, found == ids_.end() ? std::string() : found->second);
}

std::vector<VizModel::AppRow> VizModel::robot_rows() const {
  const auto connected = robots();
  const double now = monotonic_now();
  std::lock_guard<std::mutex> lock(mutex_);
  std::set<std::string> names(connected.begin(), connected.end());
  if (!focus_.empty()) names.insert(focus_);
  for (const auto& [name, at] : seen_) {
    (void)at;
    names.insert(name);
  }
  std::vector<AppRow> rows;
  for (const auto& name : names) {
    const auto seen = seen_.find(name);
    rows.push_back(AppRow{name, seen != seen_.end() && now - seen->second < 5.0,
                            std::binary_search(connected.begin(), connected.end(), name)});
  }
  return rows;
}

std::string VizModel::focus_robot() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return focus_;
}

std::vector<std::string> VizModel::robots() const {
  std::vector<std::string> names;
  if (const auto* network = context_.peer_network(); network != nullptr) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& peer : network->peers()) {
      if (!peer.name.empty()) names.push_back(peer.name);  // 붙은 App 모두 (구분 없음)
    }
  }
  std::sort(names.begin(), names.end());
  names.erase(std::unique(names.begin(), names.end()), names.end());
  return names;
}

std::vector<std::string> VizModel::targets() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return {targets_.begin(), targets_.end()};
}

bool VizModel::targeted(const std::string& name) const {
  std::lock_guard<std::mutex> lock(mutex_);
  return targets_.count(name) != 0;
}

void VizModel::set_targeted(const std::string& name, bool on) {
  std::string next_focus;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (on) {
      targets_.insert(name);
      next_focus = focus_.empty() ? name : focus_;
    } else {
      if (targets_.count(name) == 0 || targets_.size() == 1) return;  // 마지막 대상은 남긴다
      targets_.erase(name);
      next_focus = focus_ == name ? *targets_.begin() : focus_;
    }
  }
  if (!on) {  // 빠지는 로봇은 세운다
    node_.publish("cmd_vel_teleop", srf_engine::msgs::Twist{}, srf_engine::QOS_CMD_VEL, srf_engine::net::app_named(name));
  }
  if (next_focus != focus_robot()) set_focus_robot(next_focus);
  reception_.pick(targets());
}

void VizModel::select_all_targets() {
  std::set<std::string> silent;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    silent = silent_;
  }
  for (const auto& row : robot_rows()) if (silent.count(row.name) == 0) set_targeted(row.name, true);
}

void VizModel::select_no_targets() {
  for (const auto& name : targets()) {
    if (name != focus_robot()) set_targeted(name, false);
  }
}

void VizModel::prefer_targets(std::vector<std::string> names, const std::string& reference) {
  std::lock_guard<std::mutex> lock(mutex_);
  wanted_ = {names.begin(), names.end()};
  wanted_focus_ = reference;
  if (!reference.empty()) wanted_.insert(reference);
}

bool VizModel::ensure_targets() {
  const auto rows = robot_rows();
  if (rows.empty()) return false;
  std::string want_focus, wanted;
  bool changed = false;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& row : rows) {
      if (!applied_.insert(row.name).second) continue;  // 붙을 때 한 번
      if (wanted_.count(row.name) != 0) changed |= targets_.insert(row.name).second;
      if (row.name == wanted_focus_) want_focus = row.name;
    }
    // 대상이 없거나 받는 것 없는 App (router) 뿐이면: 받는 App 중 첫째 (그런 App 이 없으면 아무 App — 대상이 비면 명령이 모두에게 간다)
    const auto silent = [this](const std::string& name) { return silent_.count(name) != 0; };
    if (std::all_of(targets_.begin(), targets_.end(), silent)) {
      const auto next = std::find_if(rows.begin(), rows.end(), [&](const AppRow& row) { return !silent(row.name); });
      if (next != rows.end()) targets_ = {next->name}, changed = true;
      else if (targets_.empty()) targets_.insert(rows.front().name), changed = true;
    }
    if (want_focus.empty() && (focus_.empty() || targets_.count(focus_) == 0)) want_focus = *targets_.begin();
    if (want_focus != wanted_focus_) wanted = wanted_focus_;
  }
  if (!want_focus.empty() && want_focus != focus_robot()) {
    set_focus_robot(want_focus);
    std::lock_guard<std::mutex> lock(mutex_);
    wanted_focus_ = wanted;  // 사람이 고른 것이 아니다: 저장해 둔 로봇을 계속 기다린다
    changed = true;
  }
  if (changed) reception_.pick(targets());
  return changed;
}

void VizModel::set_app_rtt(const std::string& name, double ms) {
  std::lock_guard<std::mutex> lock(mutex_);
  rtt_[name] = ms;
}

double VizModel::app_rtt(const std::string& name) const {
  std::lock_guard<std::mutex> lock(mutex_);
  const auto found = rtt_.find(name);
  return found == rtt_.end() ? -1.0 : found->second;
}

double VizModel::app_age(const std::string& name) const {
  std::lock_guard<std::mutex> lock(mutex_);
  const auto found = seen_.find(name);
  return found == seen_.end() ? -1.0 : monotonic_now() - found->second;
}

std::vector<srf_engine::net::AppFilter> VizModel::target_filters() const {
  std::vector<srf_engine::net::AppFilter> out;
  for (const auto& name : targets()) out.push_back(srf_engine::net::app_named(name));
  if (out.empty()) out.emplace_back();
  return out;
}

std::string VizModel::targets_text() const {
  const auto list = targets();
  const auto reference = focus_robot();
  if (reference.empty()) return "";
  std::string out = "★ " + app_label(reference);
  if (list.size() > 1) out += " +" + std::to_string(list.size() - 1);
  return out;
}

}  // namespace srf_viz::qt
