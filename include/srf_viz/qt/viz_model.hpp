#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/node.hpp"
#include "srf_engine/qos.hpp"
#include "srf_tf/buffer.hpp"
#include "srf_tf/tf_topics.hpp"
#include "srf_viz/core/connection.hpp"
#include "srf_viz/core/models/topics/app_topics.hpp"
#include "srf_viz/core/rate.hpp"
#include "srf_viz/core/reception.hpp"
#include "srf_viz/qt/app_scope.hpp"
#include "srf_viz/qt/floor_map.hpp"

namespace srf_viz::core {
class DriveChannel;
class Robots;  // core/robots.hpp (core 의 emit 이 Qt 의 것과 부딪힌다)
}  // namespace srf_viz::core

namespace srf_viz::qt {

class QtDispatcher;
class RobotModel;  // qt/robot_model.hpp (Qt 를 끌어오지 않게 — core 의 emit 과 부딪힌다)

// viz가 구독하는 최신 값과 토픽 통계. 구독 콜백(시뮬레이션/실행 스레드)과 화면(Qt 스레드)이
// 락 안에서 shared_ptr만 맞바꾸므로 그리는 쪽은 복사 없이 읽는다.
class VizModel {
 public:
  struct TopicRow {
    std::string topic;
    std::string type;
    std::uint64_t count = 0;
    double hz = 0.0;
    bool recent = false;
    bool subscribed = true;  // 이 viz 가 받는 중 (끄면 받은 것을 버린다 — 웹 Topics 체크박스)
    bool core = true;        // 코어가 늘 받는 토픽 (아니면 붙은 App 이 알린 토픽 — 켜면 주기만 센다)
    bool latched = false;
    srf_engine::SubscriptionStats stats{};  // 이 viz 의 구독들이 센 것 (받음 · 버림 · 나이 · deadline)
  };
  // 헤더에서 고른 App 하나가 내는 토픽들. 주기 · recent 는 그 App 이 보낸 것만
  struct AppTopicRows {
    std::string app;  // "" = 붙은 App 이 없다: 이 App 안의 것
    std::vector<TopicRow> rows;
  };

  explicit VizModel(srf_engine::Context& context);
  ~VizModel();

  VizModel(const VizModel&) = delete;
  VizModel& operator=(const VizModel&) = delete;

  [[nodiscard]] srf_engine::Node& node() { return node_; }
  [[nodiscard]] core::Reception& reception() { return reception_; }  // 플러그인: 대상이 아닌 App 에게서도 받을 토픽 (from_all)
  // URDF package:// 메시를 푸는 표 (viz App 의 Context::Options::packages)
  [[nodiscard]] const std::map<std::string, std::string>& packages() const { return context_.packages(); }
  [[nodiscard]] const srf_tf::Buffer& tf_buffer() const;
  // 로봇의 겉모습 (URDF · 메시): 2D · 3D · MoveIt 화면이 같이 쓴다. 화면 스레드에서만
  [[nodiscard]] RobotModel& robot_model() { return *robot_model_; }

  void set_fixed_frame(std::string frame);

  // 로봇 여럿 (각 App 이 이 viz 에 붙은 것): 기준 ★ 로봇만 지도 · 3D · TF 를 받고, 화면 스레드에서 보내는 것
  // (initialpose · 목표 · 서비스 호출) 도 그 로봇에게 간다. "" = 모두 (로봇이 없을 때). 화면 스레드에서 부른다.
  //   기준을 바꾸면 대상에도 넣는다 (core::Robots 와 같은 규칙)
  void set_focus_robot(const std::string& name);
  // 대상 (명령을 같이 받는 로봇들 — 헤더 대상 고르기 하나) — core::Robots 와 같은 규칙: 로봇이 있으면 1 대 이상 · 기준은 대상 안.
  //   텔레옵 (publish_cmd_vel) · 정지 · 내비 취소 · SLAM 시작/정지 · 지도 load/unload · 충돌 토글은 target_filters() 로 대상 모두에게.
  //   화면 스레드에서 부른다
  [[nodiscard]] std::vector<std::string> targets() const;
  [[nodiscard]] bool targeted(const std::string& name) const;
  void set_targeted(const std::string& name, bool on);  // 마지막 대상은 못 뺀다 · 기준을 빼면 남은 첫 대상이 기준
  void select_all_targets();
  void select_no_targets();  // 기준만 남긴다
  // 저장한 고름 (QSettings — 이름). 그 이름의 로봇이 붙으면 대상 · 기준이 된다
  void prefer_targets(std::vector<std::string> names, const std::string& reference);
  [[nodiscard]] bool targets_chosen() const;  // by a person: only these are kept for the next start
  // 붙은 App 을 다시 본다 (창의 1 초 타이머): 첫 App = 대상 + 기준 · 저장한 고름 적용
  void ensure_targets();
  // 대상마다 하나씩: 서비스는 답이 하나라 App 마다 부른다 (대상이 없으면 {모두} 하나) — PublishTargetScope 로 하나씩 걸고 부른다
  [[nodiscard]] std::vector<srf_engine::net::AppFilter> target_filters() const;
  // "★ pak#00f7d6 +1" (로봇이 없으면 "")
  [[nodiscard]] std::string targets_text() const;
  // 헤더 대상 고르기의 rtt 칸 (Apps 플러그인이 srf/apps 링크에서 넣는다 · 음수 = 모름)
  void set_app_rtt(const std::string& name, double ms);
  [[nodiscard]] double app_rtt(const std::string& name) const;
  // 마지막으로 받은 뒤 초 (받은 적 없으면 음수)
  [[nodiscard]] double app_age(const std::string& name) const;
  // 기준 ★. 화면 스레드가 내는 발행 · 서비스 호출이 가는 그 App: 저절로 바뀐 ★ 은 화면 스레드가 받아 적을 때 값 · TF · 명령에 함께 미친다
  [[nodiscard]] std::string focus_robot() const;
  // 사람이 보기나 패널을 눌렀다 (core::Robots::commanded). 화면 스레드
  void commanded();
  // 지금 붙어 있는 App 이름 (이름순, 같은 이름은 하나)
  [[nodiscard]] std::vector<std::string> robots() const;
  // 붙은 App 들 (구분 없음 — 대상 고르기 · Apps 탭): 붙은 App · 대상, online = 5 초 안에 무엇이든 받았다 (tf · diagnostics · rosout)
  struct AppRow {
    std::string name;
    bool online = false;
    bool connected = false;  // 지금 peer 로 붙어 있다
  };
  [[nodiscard]] std::vector<AppRow> robot_rows() const;
  // 보이는 꼴 "이름#id" (core::app_label — 보낸 App 의 id 를 메시지에서 안다. 모르면 이름만)
  [[nodiscard]] std::string app_label(const std::string& name) const;
  // The Apps to draw: the chosen ones that sent something, the reference last (it lies on top). {""} without any. Draw each inside an AppScope
  [[nodiscard]] std::vector<std::string> drawn_apps() const;
  [[nodiscard]] std::string drawn_app() const;  // that of the AppScope, else the reference
  // The map on the floor of the views. nullopt = every App draws its own. Screen thread only
  void set_floor_map(std::optional<FloorMap> map) { floor_map_ = std::move(map); }
  [[nodiscard]] const std::optional<FloorMap>& floor_map() const { return floor_map_; }
  // 로봇 연결이 끊겼을 때 (웹 clearRobotData): 지도 · 경로 · 센서 값 · TF 를 지운다 — 옛 화면이 살아 있는 것처럼 보이지 않게
  void clear_app_data();
  // 구독 콜백 안에서: 이 메시지를 보는 로봇이 보냈는가 (보는 로봇이 없으면 늘 true) — 장치 패널 (OpenCR · LDS · RealSense) 이 거른다
  [[nodiscard]] bool from_focus() const;
  [[nodiscard]] std::string fixed_frame() const { return fixed_frame_; }

  [[nodiscard]] std::shared_ptr<const srf_engine::msgs::LaserScan> scan() const;
  [[nodiscard]] std::shared_ptr<const srf_engine::msgs::Imu> imu() const;
  [[nodiscard]] std::shared_ptr<const srf_engine::msgs::Odometry> odom() const;
  [[nodiscard]] std::shared_ptr<const srf_engine::msgs::Odometry> filtered() const;
  [[nodiscard]] std::shared_ptr<const srf_engine::msgs::OccupancyGrid> map() const;
  [[nodiscard]] std::shared_ptr<const srf_engine::msgs::OccupancyGrid> global_costmap() const;
  [[nodiscard]] std::shared_ptr<const srf_engine::msgs::OccupancyGrid> local_costmap() const;
  // 높이 층 costmap (voxel_layer 가 있을 때만 온다): 비용 있는 칸마다 색 점
  [[nodiscard]] std::shared_ptr<const srf_engine::msgs::PointCloud2> global_costmap_voxels() const;
  [[nodiscard]] std::shared_ptr<const srf_engine::msgs::PointCloud2> local_costmap_voxels() const;
  [[nodiscard]] std::shared_ptr<const srf_engine::msgs::Path> plan() const;
  [[nodiscard]] std::shared_ptr<const srf_engine::msgs::Path> local_plan() const;
  [[nodiscard]] std::shared_ptr<const srf_engine::msgs::DiagnosticArray> diagnostics() const;
  [[nodiscard]] std::shared_ptr<const srf_engine::msgs::String> robot_description() const;
  [[nodiscard]] std::shared_ptr<const srf_engine::msgs::String> map_list() const;
  [[nodiscard]] std::shared_ptr<const srf_engine::msgs::String> map_status() const;
  [[nodiscard]] std::shared_ptr<const srf_engine::msgs::String> goal_status() const;
  [[nodiscard]] std::shared_ptr<const srf_engine::msgs::String> collision_status() const;
  [[nodiscard]] std::shared_ptr<const srf_engine::msgs::String> arm_status() const;
  [[nodiscard]] std::shared_ptr<const srf_engine::msgs::String> rl_nav_status() const;
  [[nodiscard]] std::shared_ptr<const srf_engine::msgs::String> moveit_status() const;
  [[nodiscard]] std::shared_ptr<const srf_engine::msgs::String> moveit_state() const;
  [[nodiscard]] std::shared_ptr<const srf_engine::msgs::PoseStamped> moveit_target_pose() const;
  [[nodiscard]] std::shared_ptr<const srf_engine::msgs::Path> moveit_arm() const;
  [[nodiscard]] std::shared_ptr<const srf_engine::msgs::Path> moveit_path() const;
  [[nodiscard]] std::shared_ptr<const srf_engine::msgs::JointState> joint_states() const;
  [[nodiscard]] std::shared_ptr<const srf_engine::msgs::String> slam_status() const;
  [[nodiscard]] std::vector<srf_engine::msgs::Log> logs() const;

  [[nodiscard]] std::vector<TopicRow> topic_rows() const;
  // 왼쪽 표: 고른 App (대상) 마다 한 묶음 (화면 스레드에서 자주. App 에게 무엇을 내는지 묻는다)
  [[nodiscard]] std::vector<AppTopicRows> app_topic_rows();
  // 토픽 구독 켜기 · 끄기 (웹 Topics 체크박스 · topic/subscribe). 코어나 플러그인이 구독한 토픽은 끄면 더 받지 않고 화면이 그 값을 더 안 바꾼다.
  // 아무도 구독하지 않은 토픽 (붙은 App 이 알린 것) 은 켜면 타입 codec 으로 받아 주기 · 수만 센다. 화면 스레드에서 부른다
  void set_topic_subscribed(const std::string& topic, bool on);
  // 붙은 App 들이 알린 토픽 → 타입 이름. 2 초마다 다시 묻는다 (peer 가 없으면 빈 것). 화면 스레드에서 부른다
  [[nodiscard]] std::map<std::string, std::string> remote_topics();

  // frame의 점을 fixed_frame에서 본 자세/변환. TF가 아직 없으면 nullopt.
  [[nodiscard]] std::optional<srf_engine::msgs::PoseStamped> pose_in_fixed(
      const std::string& frame, std::optional<double> stamp = std::nullopt) const;
  [[nodiscard]] std::optional<srf_engine::msgs::TransformStamped> transform_in_fixed(const std::string& frame) const;

  // lateral (linear.y) · vertical (linear.z) 는 드론 텔레옵만 쓴다
  void publish_cmd_vel(double linear, double angular, double lateral = 0.0, double vertical = 0.0);

  // RPC 편의 함수. 실패하면 error/message에 이유를 채운다.
  // 읽기 전용인가 (ROS 2 describe_parameters). 물어볼 수 없으면 false
  bool parameter_read_only(const std::string& node_name, const std::string& name);
  bool set_parameters(const std::string& node_name,
                      const std::map<std::string, srf_engine::ParamValue>& values, std::string& error);
  [[nodiscard]] std::optional<srf_engine::ParamValue> get_parameter(const std::string& node_name,
                                                        const std::string& name);
  bool switch_controller(const std::vector<std::string>& start,
                         const std::vector<std::string>& stop, int strictness, std::string& error);
  bool trigger(const std::string& service, std::string& message);

 private:
  struct Stat {
    std::string type;
    std::uint64_t count = 0;
    double first = 0.0;
    double last = 0.0;
    bool latched = false;
    std::map<std::string, core::Rate> apps{};  // 보낸 App 마다
  };
  void count_message(const std::string& topic);  // mutex_ 안에서

  template <class T>
  void subscribe_latest(const std::string& topic, std::shared_ptr<const T>& target, srf_engine::QoS qos) {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      stats_[topic] = Stat{std::string(srf_engine::msgs::message_type_name<T>()), 0, 0.0, 0.0, qos.latched()};
    }
    // 보는 로봇을 바꾸면 그 로봇이 낸 마지막 값으로 되살린다 (latched 지도 · 경로가 다음 발행까지 비지 않게)
    restorers_.push_back([topic, &target](const OriginData* data) {
      target = nullptr;
      if (data == nullptr) return;
      if (const auto found = data->latest.find(topic); found != data->latest.end()) {
        target = std::static_pointer_cast<const T>(found->second);
      }
    });
    node_.subscribe<T>(
        topic,
        [this, topic, &target](const T& message) {
          auto value = std::make_shared<const T>(message);
          const auto origin = srf_engine::net::message_origin();
          const bool focused = from_focus();
          const double now = monotonic_now();
          std::lock_guard<std::mutex> lock(mutex_);
          if (origin.remote()) {
            origins_[origin.name].latest[topic] = value;
            if (!reception_.muted(topic)) stats_[topic].apps[origin.name].tick();
          }
          if (!focused || reception_.muted(topic)) {
            return;
          }
          target = std::move(value);
          auto& stat = stats_[topic];
          ++stat.count;
          if (stat.count == 1) {
            stat.first = now;
          }
          stat.last = now;
        },
        qos);
  }

  std::shared_ptr<srf_engine::detail::SubscriptionBase> count_only(const std::string& topic, const std::string& type);  // 풀 수 없는 형식이면 nullptr
  void show_robot(const std::string& name);  // 기준을 바꾸고 그 로봇의 마지막 값으로 채운다
  void follow_plugins();  // counters_ 를 플러그인의 구독에 맞춘다
  void subscribe_stats_only(const std::string& topic, const std::string& type, srf_engine::QoS qos);
  void store_log(const srf_engine::msgs::Log& log);
  // 여러 노드가 각자 diagnostics를 내므로 이름 기준으로 합친다 (diagnostic_aggregator 흉내).
  void store_diagnostics(const srf_engine::msgs::DiagnosticArray& message);
  [[nodiscard]] static double monotonic_now();

  void store_tf(const srf_engine::msgs::TFMessage& message, bool is_static);
  void mark_seen();         // 보낸 App 이 방금 들렸다. mutex_ 밖에서
  void follow_robots();     // 대상 · 기준이 바뀌었다: 받을 App · 보일 값. 화면 스레드
  void reset_app_values();  // mutex_ 안에서

  struct OriginData {
    std::map<std::string, std::shared_ptr<const void>> latest;  // 토픽 → 마지막 메시지
    std::map<std::string, srf_engine::msgs::TransformStamped> tf;  // child → 마지막 변환
    std::map<std::string, srf_engine::msgs::TransformStamped> tf_static;
    std::shared_ptr<srf_tf::Buffer> buffer = std::make_shared<srf_tf::Buffer>();
  };
  [[nodiscard]] bool of_another_app() const;  // inside mutex_: an AppScope of an App that is not the reference
  template <class T>
  [[nodiscard]] std::shared_ptr<const T> value(const std::string& topic, const std::shared_ptr<const T>& of_reference) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!of_another_app()) return of_reference;
    const auto app = origins_.find(*AppScope::app());
    if (app == origins_.end()) return nullptr;
    const auto found = app->second.latest.find(topic);
    return found == app->second.latest.end() ? nullptr : std::static_pointer_cast<const T>(found->second);
  }
  std::map<std::string, OriginData> origins_;  // mutex_: 보낸 App 이름 → 그 로봇 값
  std::vector<std::function<void(const OriginData*)>> restorers_;  // 생성자에서만 채운다, mutex_ 안에서 부른다

  srf_engine::Context& context_;
  srf_engine::Node node_;
  std::unique_ptr<QtDispatcher> dispatcher_;
  std::unique_ptr<core::Robots> robots_;  // 붙은 App · 대상 · 기준의 규칙은 모두 여기 (터미널과 같은 것)
  std::unique_ptr<core::DriveChannel> drive_;
  core::Connection robots_changed_;
  core::Reception reception_{context_, node_.name()};  // 대상의 것만 받는다. mutex_ 를 쥔 채로 바꾸지 않는다
  srf_tf::Buffer buffer_;
  const srf_tf::Buffer no_tf_;            // of an App that sent none
  std::string shown_;                        // mutex_ · 아래 값 · buffer_ 의 주인: 기준 ★ (Robots::focus) 을 follow_robots 가 따라간다
  std::map<std::string, double> rtt_;        // mutex_
  mutable std::mutex mutex_;
  std::map<std::string, Stat> stats_;
  std::shared_ptr<const srf_engine::msgs::LaserScan> scan_;
  std::shared_ptr<const srf_engine::msgs::Imu> imu_;
  std::shared_ptr<const srf_engine::msgs::Odometry> odom_;
  std::shared_ptr<const srf_engine::msgs::Odometry> filtered_;
  std::shared_ptr<const srf_engine::msgs::OccupancyGrid> map_;
  std::shared_ptr<const srf_engine::msgs::OccupancyGrid> global_costmap_;
  std::shared_ptr<const srf_engine::msgs::OccupancyGrid> local_costmap_;
  std::shared_ptr<const srf_engine::msgs::PointCloud2> global_costmap_voxels_;
  std::shared_ptr<const srf_engine::msgs::PointCloud2> local_costmap_voxels_;
  std::shared_ptr<const srf_engine::msgs::Path> plan_;
  std::shared_ptr<const srf_engine::msgs::Path> local_plan_;
  std::shared_ptr<const srf_engine::msgs::DiagnosticArray> diagnostics_;
  std::shared_ptr<const srf_engine::msgs::String> robot_description_;
  std::shared_ptr<const srf_engine::msgs::String> map_list_;
  std::shared_ptr<const srf_engine::msgs::String> map_status_;
  std::shared_ptr<const srf_engine::msgs::String> goal_status_;
  std::shared_ptr<const srf_engine::msgs::String> collision_status_;
  std::shared_ptr<const srf_engine::msgs::String> arm_status_;
  std::shared_ptr<const srf_engine::msgs::String> rl_nav_status_;
  std::shared_ptr<const srf_engine::msgs::String> moveit_status_;
  std::shared_ptr<const srf_engine::msgs::String> moveit_state_;
  std::shared_ptr<const srf_engine::msgs::PoseStamped> moveit_target_pose_;
  std::shared_ptr<const srf_engine::msgs::Path> moveit_arm_;
  std::shared_ptr<const srf_engine::msgs::Path> moveit_path_;
  std::shared_ptr<const srf_engine::msgs::JointState> joint_states_;
  std::shared_ptr<const srf_engine::msgs::String> slam_status_;
  std::deque<srf_engine::msgs::Log> logs_;
  std::map<std::string, std::shared_ptr<srf_engine::detail::SubscriptionBase>> extra_subscriptions_;  // 켠 원격 토픽 (화면 스레드)
  std::map<std::string, std::shared_ptr<srf_engine::detail::SubscriptionBase>> counters_;  // 플러그인이 스스로 구독한 토픽: 주기 · 수만 센다 (화면 스레드)
  std::map<std::string, std::string> remote_topics_;
  double remote_requested_ = -1e9;
  core::AppTopics app_topics_{context_};  // 고른 App 이 내는 토픽
  std::string fixed_frame_ = "map";
  std::optional<FloorMap> floor_map_;
  std::unique_ptr<RobotModel> robot_model_;
};

}  // namespace srf_viz::qt
