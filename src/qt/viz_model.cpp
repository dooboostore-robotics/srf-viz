#include "srf_viz/qt/viz_model.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <utility>

#include "srf_engine/math.hpp"
#include "srf_engine/msgs/rcl_interfaces.hpp"
#include "srf_engine/parameter_rpc.hpp"
#include "srf_engine/msgs/controller_manager_msgs.hpp"
#include "srf_engine/net/net_peer.hpp"
#include "srf_engine/net/topic_codec.hpp"
#include "srf_viz/core/drive_channel.hpp"
#include "srf_viz/core/models/apps/app_card.hpp"
#include "srf_viz/core/robots.hpp"
#include "srf_viz/qt/robot_model.hpp"
#include "qt_dispatcher.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::qt {

namespace {
constexpr const char* kRosoutTopic = "rosout";
}

VizModel::VizModel(srf_engine::Context& context)
    : context_(context), node_(context, "Viz"), dispatcher_(std::make_unique<QtDispatcher>()), robots_(std::make_unique<core::Robots>(context, *dispatcher_)),
      drive_(std::make_unique<core::DriveChannel>(node_, *robots_)), robot_model_(std::make_unique<RobotModel>(*this)) {
  robots_changed_ = robots_->changed.connect([this] { follow_robots(); });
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
    mark_seen();  // 고르지 않은 App 은 이것만 보낸다
    robots_->receives(card->app, card->receives);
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
  mark_seen();
  std::lock_guard<std::mutex> lock(mutex_);
  if (reception_.muted(kRosoutTopic)) {
    return;
  }
  logs_.push_back(log);
  while (logs_.size() > 50) {
    logs_.pop_front();
  }
}

void VizModel::store_diagnostics(const srf_engine::msgs::DiagnosticArray& message) {
  mark_seen();
  std::lock_guard<std::mutex> lock(mutex_);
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

std::shared_ptr<const srf_engine::msgs::LaserScan> VizModel::scan() const { return value("scan", scan_); }
std::shared_ptr<const srf_engine::msgs::Imu> VizModel::imu() const { return value("imu", imu_); }
std::shared_ptr<const srf_engine::msgs::Odometry> VizModel::odom() const { return value("odom", odom_); }
std::shared_ptr<const srf_engine::msgs::Odometry> VizModel::filtered() const { return value("odometry/filtered", filtered_); }
std::shared_ptr<const srf_engine::msgs::OccupancyGrid> VizModel::map() const { return value("map", map_); }
std::shared_ptr<const srf_engine::msgs::PointCloud2> VizModel::global_costmap_voxels() const { return value("global_costmap/costmap_voxels", global_costmap_voxels_); }
std::shared_ptr<const srf_engine::msgs::PointCloud2> VizModel::local_costmap_voxels() const { return value("local_costmap/costmap_voxels", local_costmap_voxels_); }
std::shared_ptr<const srf_engine::msgs::OccupancyGrid> VizModel::global_costmap() const { return value("global_costmap/costmap", global_costmap_); }
std::shared_ptr<const srf_engine::msgs::OccupancyGrid> VizModel::local_costmap() const { return value("local_costmap/costmap", local_costmap_); }
std::shared_ptr<const srf_engine::msgs::Path> VizModel::plan() const { return value("plan", plan_); }
std::shared_ptr<const srf_engine::msgs::Path> VizModel::local_plan() const { return value("local_plan", local_plan_); }
std::shared_ptr<const srf_engine::msgs::DiagnosticArray> VizModel::diagnostics() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return diagnostics_;
}
std::shared_ptr<const srf_engine::msgs::String> VizModel::robot_description() const { return value(srf_engine::ROBOT_DESCRIPTION_TOPIC_NAME, robot_description_); }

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

std::shared_ptr<const srf_engine::msgs::String> VizModel::slam_status() const { return value("slam_status", slam_status_); }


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
          tf_buffer().lookup_transform(target, frame, stamp));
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
    return tf_buffer().lookup_transform(fixed_frame_, frame, std::nullopt);
  } catch (const srf_tf::TransformException&) {
    if (fixed_frame_ == "map") {
      try {
        return tf_buffer().lookup_transform("odom", frame, std::nullopt);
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
  // cmd_vel로 직접 보내면 smoother/collision monitor 출력과 경쟁한다
  drive_->send(twist);
}

bool VizModel::from_focus() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return shown_.empty() || srf_engine::net::message_origin().name == shown_;
}

void VizModel::store_tf(const srf_engine::msgs::TFMessage& message, bool is_static) {
  mark_seen();
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (const auto origin = srf_engine::net::message_origin(); origin.remote()) {
      auto& app = origins_[origin.name];
      auto& table = is_static ? app.tf_static : app.tf;
      for (const auto& stamped : message.transforms) {
        table[stamped.child_frame_id] = stamped;
        try {
          app.buffer->set_transform(stamped, is_static);
        } catch (const std::exception&) {  // told below, for the reference
        }
      }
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
  robots_->set_focus(name);
  follow_robots();  // that App may be the ★ already, by itself: then nothing changed, and its news still waits in the event loop
}

void VizModel::follow_robots() {
  const auto reference = robots_->focus();
  bool other = false;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    other = reference != shown_;
  }
  if (other) show_robot(reference);
  reception_.pick(robots_->targets());
}

void VizModel::show_robot(const std::string& name) {
  std::vector<std::pair<srf_engine::msgs::TransformStamped, bool>> restored;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    shown_ = name;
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

bool VizModel::of_another_app() const {
  const auto* app = AppScope::app();
  return app != nullptr && !app->empty() && *app != shown_;
}

const srf_tf::Buffer& VizModel::tf_buffer() const {
  std::lock_guard<std::mutex> lock(mutex_);
  if (!of_another_app()) return buffer_;
  const auto app = origins_.find(*AppScope::app());
  return app == origins_.end() ? no_tf_ : *app->second.buffer;
}

std::vector<std::string> VizModel::drawn_apps() const {
  const auto targets = robots_->targets();
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<std::string> names;
  for (const auto& [name, data] : origins_)
    if (name != shown_ && (targets.empty() || std::binary_search(targets.begin(), targets.end(), name))) names.push_back(name);
  names.push_back(shown_);
  return names;
}

std::string VizModel::drawn_app() const {
  const auto* app = AppScope::app();
  return app != nullptr && !app->empty() ? *app : focus_robot();
}

void VizModel::mark_seen() {
  const auto from = srf_engine::net::message_origin();
  if (!from.remote()) return;
  robots_->seen(from.name);
  char id[17];
  std::snprintf(id, sizeof(id), "%016llx", static_cast<unsigned long long>(from.id));
  robots_->identify(from.name, id);
}

std::string VizModel::app_label(const std::string& name) const { return name.empty() ? std::string() : robots_->label(name); }

std::vector<VizModel::AppRow> VizModel::robot_rows() const {
  const auto connected = robots();
  std::vector<AppRow> rows;
  for (const auto& row : robots_->rows())
    rows.push_back(AppRow{row.name, row.age_sec && *row.age_sec < core::Robots::kLiveSec, std::binary_search(connected.begin(), connected.end(), row.name)});
  return rows;
}

std::string VizModel::focus_robot() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return shown_;
}

void VizModel::commanded() {
  robots_->commanded();
  follow_robots();  // a change of just now: what is pressed goes where the targets are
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

std::vector<std::string> VizModel::targets() const { return robots_->targets(); }

bool VizModel::targeted(const std::string& name) const { return robots_->targeted(name); }

void VizModel::set_targeted(const std::string& name, bool on) { robots_->set_targeted(name, on); }

void VizModel::select_all_targets() { robots_->select_all(); }

void VizModel::select_no_targets() { robots_->select_none(); }

bool VizModel::targets_chosen() const { return robots_->chosen(); }

void VizModel::prefer_targets(std::vector<std::string> names, const std::string& reference) { robots_->prefer(std::move(names), reference); }

void VizModel::ensure_targets() {
  robots_->refresh();
  drive_->follow();  // an App that was heard just now: its news still waits in the event loop
  follow_robots();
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

double VizModel::app_age(const std::string& name) const { return robots_->last_seen_sec(name).value_or(-1.0); }

std::vector<srf_engine::net::AppFilter> VizModel::target_filters() const { return robots_->target_filters(); }

std::string VizModel::targets_text() const { return robots_->focus().empty() ? "" : robots_->targets_text(); }

}  // namespace srf_viz::qt
