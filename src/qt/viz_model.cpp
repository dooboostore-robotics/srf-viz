#include "srf_viz/qt/viz_model.hpp"

#include <algorithm>
#include <chrono>
#include <utility>

#include "srf_engine/math.hpp"
#include "srf_engine/msgs/rcl_interfaces.hpp"
#include "srf_engine/parameter_rpc.hpp"
#include "srf_engine/msgs/controller_manager_msgs.hpp"
#include "srf_engine/net/net_peer.hpp"
#include "srf_engine/net/topic_codec.hpp"
#include "srf_tf/tf_topics.hpp"
#include "srf_viz/core/models/apps/app_card.hpp"
#include "srf_viz/qt/robot_model.hpp"
#include "app_frames.hpp"
#include "qt_dispatcher.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::qt {

namespace {
constexpr const char* kRosoutTopic = "rosout";
}

VizModel::VizModel(srf_engine::Context& context)
    : context_(context), dispatcher_(std::make_unique<QtDispatcher>()), robots_(context, *dispatcher_), store_(context, *dispatcher_, robots_, "Viz"),
      drive_(node(), robots_), frames_(std::make_unique<AppFrames>(store_)), robot_model_(std::make_unique<RobotModel>(*this)) {
  robots_changed_ = robots_.changed.connect([this] { follow_robots(); });
  // subscribed now, not when somebody looks first
  (void)scan(), (void)imu(), (void)odom(), (void)filtered(), (void)map(), (void)global_costmap(), (void)local_costmap(), (void)global_costmap_voxels();
  (void)local_costmap_voxels(), (void)plan(), (void)local_plan(), (void)robot_description(), (void)map_list(), (void)map_status(), (void)goal_status();
  (void)collision_status(), (void)arm_status(), (void)rl_nav_status(), (void)moveit_status(), (void)moveit_state(), (void)moveit_target_pose();
  (void)moveit_arm(), (void)moveit_path(), (void)joint_states(), (void)slam_status();
  {
    std::lock_guard<std::mutex> lock(mutex_);
    stats_["diagnostics"] = Stat{std::string(srf_engine::msgs::message_type_name<srf_engine::msgs::DiagnosticArray>())};
  }
  node().subscribe<srf_engine::msgs::DiagnosticArray>(
      "diagnostics", [this](const srf_engine::msgs::DiagnosticArray& message) { store_diagnostics(message); },
      srf_engine::QOS_DIAGNOSTICS);
  subscribe_stats_only(srf_tf::TF_TOPIC_NAME, "tf2_msgs/TFMessage", srf_engine::QOS_TF);
  subscribe_stats_only(srf_tf::TF_STATIC_TOPIC_NAME, "tf2_msgs/TFMessage", srf_engine::QOS_TF_STATIC);
  subscribe_stats_only(kRosoutTopic, "rcl_interfaces/Log", srf_engine::QOS_DEFAULT);
  node().subscribe<srf_engine::msgs::Log>(kRosoutTopic, [this](const srf_engine::msgs::Log& log) { store_log(log); }, srf_engine::QOS_DEFAULT);
  node().subscribe<srf_engine::msgs::String>("srf/apps", [this](const srf_engine::msgs::String& message) {
    const auto card = srf_viz::core::AppCard::parse(message.data);
    if (!card) return;
    robots_.seen(srf_engine::net::message_origin());  // 고르지 않은 App 은 이것만 보낸다
    robots_.receives(card->app, card->receives);
  }, srf_engine::QOS_DEFAULT);
}

VizModel::~VizModel() {
  for (const auto* all : {&extra_subscriptions_, &counters_})
    for (const auto& [topic, subscription] : *all) subscription->cancel_and_wait();
  node().shutdown();
}

void VizModel::count_message(const std::string& topic) {
  if (store_.reception().muted(topic)) {
    return;
  }
  auto& stat = stats_[topic];
  if (const auto from = srf_engine::net::message_origin(); from.remote()) stat.apps[from.name].tick();
  stat.all.tick();
}

void VizModel::set_topic_subscribed(const std::string& topic, bool on) {
  if (!on) {
    const auto found = extra_subscriptions_.find(topic);
    if (found == extra_subscriptions_.end()) return store_.reception().mute(topic, true);  // 코어 · 플러그인의 구독은 두고 받지만 않는다
    found->second->cancel_and_wait();
    extra_subscriptions_.erase(found);
    std::lock_guard<std::mutex> lock(mutex_);
    stats_.erase(topic);
    return;
  }
  store_.reception().mute(topic, false);
  if (counted(topic)) return;
  const auto type = remote_topics_.find(topic);
  if (type == remote_topics_.end()) return;
  if (auto subscription = count_only(topic, type->second)) extra_subscriptions_.emplace(topic, std::move(subscription));
}

std::shared_ptr<srf_engine::detail::SubscriptionBase> VizModel::count_only(const std::string& topic, const std::string& type) {
  const auto* codec = srf_engine::net::find_topic_type(type);
  if (codec == nullptr) return nullptr;  // 이 viz 가 풀 수 없는 타입 (register_topic_type 이 없다)
  {
    std::lock_guard<std::mutex> lock(mutex_);
    stats_[topic] = Stat{type};
  }
  return codec->subscribe(
      context_.topics(), topic,
      [this, topic](const void*) {
        std::lock_guard<std::mutex> lock(mutex_);
        count_message(topic);
      },
      srf_engine::QOS_DEFAULT, node().name());
}

void VizModel::follow_plugins() {
  std::map<std::string, std::pair<std::string, int>> subscribed;  // 토픽 → 형식, 이 노드의 구독 수 (counters_ 의 것까지)
  for (const auto& endpoint : context_.topics().endpoints())
    if (!endpoint.publisher && endpoint.node == node().name()) subscribed.try_emplace(endpoint.topic, endpoint.type, 0).first->second.second++;
  std::erase_if(counters_, [&](const auto& counter) {
    const auto found = subscribed.find(counter.first);
    if (found != subscribed.end() && found->second.second > 1) return false;
    if (found != subscribed.end()) subscribed.erase(found);
    counter.second->cancel_and_wait();  // 세는 것만 남았다: 이것 때문에 계속 받지 않게
    std::lock_guard<std::mutex> lock(mutex_);
    stats_.erase(counter.first);
    return true;
  });
  for (const auto& [topic, entry] : subscribed) {
    if (counted(topic)) continue;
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
    stats_[topic] = Stat{type, qos.latched()};
  }
  if (topic == srf_tf::TF_TOPIC_NAME) {
    node().subscribe<srf_engine::msgs::TFMessage>(
        topic,
        [this, topic](const srf_engine::msgs::TFMessage&) {
          std::lock_guard<std::mutex> lock(mutex_);
          count_message(topic);
        },
        qos);
  } else if (topic == srf_tf::TF_STATIC_TOPIC_NAME) {
    node().subscribe<srf_engine::msgs::TFMessage>(
        topic,
        [this, topic](const srf_engine::msgs::TFMessage&) {
          std::lock_guard<std::mutex> lock(mutex_);
          count_message(topic);
        },
        qos);
  } else if (topic == kRosoutTopic) {
    node().subscribe<srf_engine::msgs::Log>(
        topic,
        [this, topic](const srf_engine::msgs::Log&) {
          std::lock_guard<std::mutex> lock(mutex_);
          count_message(topic);
        },
        qos);
  }
}

void VizModel::store_log(const srf_engine::msgs::Log& log) {
  robots_.seen(srf_engine::net::message_origin());
  std::lock_guard<std::mutex> lock(mutex_);
  if (store_.reception().muted(kRosoutTopic)) {
    return;
  }
  logs_.push_back(log);
  while (logs_.size() > 50) {
    logs_.pop_front();
  }
}

void VizModel::store_diagnostics(const srf_engine::msgs::DiagnosticArray& message) {
  robots_.seen(srf_engine::net::message_origin());
  std::lock_guard<std::mutex> lock(mutex_);
  if (store_.reception().muted("diagnostics")) {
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

void VizModel::set_fixed_frame(std::string frame) { frames_->set_fixed_frame(std::move(frame)); }

std::string VizModel::fixed_frame() const { return frames_->fixed_frame(); }

std::shared_ptr<const srf_engine::msgs::DiagnosticArray> VizModel::diagnostics() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return diagnostics_;
}

std::vector<srf_engine::msgs::Log> VizModel::logs() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return {logs_.begin(), logs_.end()};
}

bool VizModel::counted(const std::string& topic) const {
  if (store_.find(topic) != nullptr) return true;
  std::lock_guard<std::mutex> lock(mutex_);
  return stats_.count(topic) != 0;
}

void VizModel::heard(TopicRow& row, const std::string& app) const {
  std::optional<double> age;
  if (const auto* slot = store_.find(row.topic)) {
    row.count = slot->count(app), row.hz = slot->hz(app), age = slot->age(app);
  } else {
    std::lock_guard<std::mutex> lock(mutex_);
    core::Rate rate;  // nothing came: 0
    if (const auto stat = stats_.find(row.topic); stat != stats_.end()) {
      const auto from = stat->second.apps.find(app);
      if (app.empty()) rate = stat->second.all;
      else if (from != stat->second.apps.end()) rate = from->second;
    }
    row.count = rate.count(), row.hz = rate.hz(), age = rate.age();
  }
  row.recent = age.value_or(1e9) < 2.0;
}

std::vector<VizModel::TopicRow> VizModel::topic_rows() const {
  std::map<std::string, TopicRow> known;
  for (const auto* slot : store_.all()) known[slot->name()] = TopicRow{.topic = slot->name(), .type = slot->type(), .latched = slot->latched()};
  {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& [topic, stat] : stats_)
      known.try_emplace(topic, TopicRow{.topic = topic, .type = stat.type, .core = extra_subscriptions_.count(topic) == 0, .latched = stat.latched});
  }
  const std::string reference = focus_robot();
  std::vector<TopicRow> rows;
  for (auto& [topic, row] : known) {
    heard(row, reference);
    row.subscribed = !store_.reception().muted(topic);
    rows.push_back(std::move(row));
  }
  for (const auto& info : context_.topics().topic_info())
    if (const auto row = std::find_if(rows.begin(), rows.end(), [&](const auto& it) { return it.topic == info.topic; }); row != rows.end()) row->stats = info.stats;
  for (const auto& [topic, type] : remote_topics_)  // 코어가 안 받는 토픽 — 웹 카탈로그처럼 꺼진 채 보인다
    if (known.count(topic) == 0) rows.push_back(TopicRow{.topic = topic, .type = type, .subscribed = false, .core = false});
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
      TopicRow row = known == all.end() ? TopicRow{.topic = topic, .type = type, .subscribed = false, .core = false} : *known;
      heard(row, app);
      group.rows.push_back(std::move(row));
    }
    out.push_back(std::move(group));
  }
  return out;
}

std::optional<srf_engine::msgs::PoseStamped> VizModel::pose_in_fixed(const std::string& frame, std::optional<double> stamp) const { return frames_->pose_in_fixed(drawn_app(), frame, stamp); }

std::optional<srf_engine::msgs::TransformStamped> VizModel::transform_in_fixed(const std::string& frame) const { return frames_->transform_in_fixed(drawn_app(), frame); }

bool VizModel::parameter_read_only(const std::string& node_name, const std::string& name) {
  using namespace srf_engine::msgs::rcl_interfaces;
  DescribeParametersRequest request;
  request.names = {name};
  try {
    const auto response = node().call_service<DescribeParametersRequest, DescribeParametersResponse>(node_name + "/describe_parameters", request);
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
        node().call_service<SetParametersRequest, SetParametersResponse>(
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
        node().call_service<GetParametersRequest, GetParametersResponse>(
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
        node().call_service<srf_engine::msgs::controller_manager_msgs::SwitchControllerRequest,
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
    const auto response = node().call_service<srf_engine::msgs::TriggerRequest, srf_engine::msgs::TriggerResponse>(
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
  drive_.send(twist);
}

bool VizModel::from_focus() const {
  const std::string reference = focus_robot();
  return reference.empty() || srf_engine::net::message_origin().name == reference;
}

void VizModel::set_focus_robot(const std::string& name) {
  robots_.set_focus(name);
  follow_robots();  // that App may be the ★ already, by itself: then nothing changed, and its news still waits in the event loop
}

void VizModel::follow_robots() {
  const std::string reference = robots_.focus();
  {
    std::lock_guard<std::mutex> lock(mutex_);
    reference_ = reference;
  }
  // shortcut: thread_local 대상을 화면 스레드에 걸어 둔다 — 화면 스레드에서 내는 발행 · 서비스 호출이 모두 이 로봇에게 간다
  srf_engine::net::detail::publish_target() = reference.empty() ? srf_engine::net::AppFilter{} : srf_engine::net::app_named(reference);
  store_.reception().pick(robots_.targets());
}

void VizModel::clear_app_data() {
  store_.clear();
  frames_->clear();
}

const srf_tf::Buffer& VizModel::tf_buffer() const { return frames_->buffer(drawn_app()); }

std::vector<std::string> VizModel::drawn_apps() const {
  auto names = robots_.targets();
  const std::string reference = focus_robot();
  std::erase(names, reference);
  names.push_back(reference);
  return names;
}

std::string VizModel::drawn_app() const {
  const auto* app = AppScope::app();
  return app != nullptr && !app->empty() ? *app : focus_robot();
}

std::string VizModel::app_label(const std::string& name) const { return name.empty() ? std::string() : robots_.label(name); }

std::vector<VizModel::AppRow> VizModel::robot_rows() const {
  const auto connected = robots();
  std::vector<AppRow> rows;
  for (const auto& row : robots_.rows())
    rows.push_back(AppRow{row.name, row.age_sec && *row.age_sec < core::Robots::kLiveSec, std::binary_search(connected.begin(), connected.end(), row.name)});
  return rows;
}

std::string VizModel::focus_robot() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return reference_;
}

void VizModel::commanded() {
  robots_.commanded();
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

std::vector<std::string> VizModel::targets() const { return robots_.targets(); }

bool VizModel::targeted(const std::string& name) const { return robots_.targeted(name); }

void VizModel::set_targeted(const std::string& name, bool on) { robots_.set_targeted(name, on); }

void VizModel::select_all_targets() { robots_.select_all(); }

void VizModel::select_no_targets() { robots_.select_none(); }

bool VizModel::targets_chosen() const { return robots_.chosen(); }

void VizModel::prefer_targets(std::vector<std::string> names, const std::string& reference) { robots_.prefer(std::move(names), reference); }

void VizModel::ensure_targets() {
  robots_.refresh();
  drive_.follow();  // an App that was heard just now: its news still waits in the event loop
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

double VizModel::app_age(const std::string& name) const { return robots_.last_seen_sec(name).value_or(-1.0); }

std::vector<srf_engine::net::AppFilter> VizModel::target_filters() const { return robots_.target_filters(); }

std::string VizModel::targets_text() const { return robots_.focus().empty() ? "" : robots_.targets_text(); }

}  // namespace srf_viz::qt
