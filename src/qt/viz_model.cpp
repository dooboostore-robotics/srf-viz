#include "srf_viz/qt/viz_model.hpp"

#include <algorithm>
#include <utility>

#include "srf_engine/math.hpp"
#include "srf_engine/msgs/rcl_interfaces.hpp"
#include "srf_engine/parameter_rpc.hpp"
#include "srf_engine/msgs/controller_manager_msgs.hpp"
#include "srf_engine/net/net_peer.hpp"
#include "srf_tf/tf_topics.hpp"
#include "srf_viz/core/models/apps/app_card.hpp"
#include "srf_viz/qt/robot_model.hpp"
#include "app_frames.hpp"
#include "app_topics/topic_table.hpp"
#include "merged_diagnostics.hpp"
#include "qt_dispatcher.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::qt {

VizModel::VizModel(srf_engine::Context& context)
    : context_(context), dispatcher_(std::make_unique<QtDispatcher>()), robots_(context, *dispatcher_), store_(context, *dispatcher_, robots_, "Viz"),
      drive_(node(), robots_), frames_(std::make_unique<AppFrames>(store_)), diagnostics_(std::make_unique<MergedDiagnostics>(store_)),
      topics_(std::make_unique<TopicTable>(context, store_)), robot_model_(std::make_unique<RobotModel>(*this)) {
  robots_changed_ = robots_.changed.connect([this] { follow_robots(); });
  // subscribed now, not when somebody looks first
  (void)scan(), (void)imu(), (void)odom(), (void)filtered(), (void)map(), (void)global_costmap(), (void)local_costmap(), (void)global_costmap_voxels();
  (void)local_costmap_voxels(), (void)plan(), (void)local_plan(), (void)robot_description(), (void)map_list(), (void)map_status(), (void)goal_status();
  (void)collision_status(), (void)arm_status(), (void)rl_nav_status(), (void)moveit_status(), (void)moveit_state(), (void)moveit_target_pose();
  (void)moveit_arm(), (void)moveit_path(), (void)joint_states(), (void)slam_status();
  (void)store_.topic<srf_engine::msgs::TFMessage>(srf_tf::TF_TOPIC_NAME, srf_engine::QOS_TF);  // for the table of topics: AppFrames has its own, where no latched one is lost
  (void)store_.topic<srf_engine::msgs::TFMessage>(srf_tf::TF_STATIC_TOPIC_NAME, srf_engine::QOS_TF_STATIC);
  node().subscribe<srf_engine::msgs::String>("srf/apps", [this](const srf_engine::msgs::String& message) {
    const auto card = srf_viz::core::AppCard::parse(message.data);
    if (!card) return;
    robots_.seen(srf_engine::net::message_origin());  // 고르지 않은 App 은 이것만 보낸다
    robots_.receives(card->app, card->receives);
  }, srf_engine::QOS_DEFAULT);
}

VizModel::~VizModel() { node().shutdown(); }

void VizModel::set_topic_subscribed(const std::string& topic, bool on) { topics_->switch_topic(topic, on); }

std::map<std::string, std::string> VizModel::remote_topics() { return topics_->remote(); }

std::vector<TopicRow> VizModel::topic_rows() const { return topics_->rows(focus_robot()); }

std::vector<AppTopicRows> VizModel::app_topic_rows() { return topics_->app_rows(focus_robot()); }

void VizModel::set_fixed_frame(std::string frame) { frames_->set_fixed_frame(std::move(frame)); }

std::string VizModel::fixed_frame() const { return frames_->fixed_frame(); }

std::shared_ptr<const srf_engine::msgs::DiagnosticArray> VizModel::diagnostics() const { return diagnostics_->latest(); }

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
  const auto [reference, names] = robots_.choice();
  {
    std::lock_guard<std::mutex> lock(mutex_);
    reference_ = reference, targets_ = names;
  }
  // shortcut: thread_local 대상을 화면 스레드에 걸어 둔다 — 화면 스레드에서 내는 발행 · 서비스 호출이 모두 이 로봇에게 간다
  srf_engine::net::detail::publish_target() = reference.empty() ? srf_engine::net::AppFilter{} : srf_engine::net::app_named(reference);
  store_.reception().pick(names);
}

void VizModel::clear_app_data() {
  store_.clear();
  frames_->clear();
}

const srf_tf::Buffer& VizModel::tf_buffer() const { return frames_->buffer(drawn_app()); }

std::vector<std::string> VizModel::drawn_apps() const {
  auto names = targets();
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

std::vector<std::string> VizModel::targets() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return targets_;
}

bool VizModel::targeted(const std::string& name) const {
  std::lock_guard<std::mutex> lock(mutex_);
  return std::find(targets_.begin(), targets_.end(), name) != targets_.end();
}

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

std::vector<srf_engine::net::AppFilter> VizModel::target_filters() const { return core::Robots::filters(targets()); }

std::string VizModel::targets_text() const { return robots_.focus().empty() ? "" : robots_.targets_text(); }

}  // namespace srf_viz::qt
