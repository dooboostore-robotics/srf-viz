#pragma once
// Apps 모델 (화면 셋 공용 · ViewModel): 각 App 이 2 초마다 내는 srf/apps 를 App id 별로 모아 카드로.
// 다시 켠 App 의 옛 id 는 새 id 로 합친다 · kStale 넘게 안 들리면 멈춤 (흐려짐) · kForget 넘으면 잊는다 · 연결 추이 (LinkHistory). 상세는 detail() → Task (작업 스레드에서 서비스).
// 이름은 겹칠 수 있어 열쇠는 JSON 의 id — 보고 하나도 놓치지 않게 TopicInbox 로 받는다.
#include <atomic>
#include <chrono>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "srf_engine/msgs.hpp"
#include "srf_engine/net/net_peer.hpp"
#include "srf_viz/core/models/apps/app_card.hpp"
#include "srf_viz/core/models/apps/app_detail.hpp"
#include "srf_viz/core/models/apps/connect_to_me.hpp"
#include "srf_viz/core/models/apps/link_history.hpp"
#include "srf_viz/core/signal.hpp"
#include "srf_viz/core/task.hpp"
#include "srf_viz/core/topic_inbox.hpp"

namespace srf_engine {
class Context;
}

namespace srf_viz::core {

class Dispatcher;
class Store;
class Worker;
class Robots;

class AppsModel {
 public:
  using Clock = std::chrono::steady_clock;
  static constexpr double kStaleSec = 5.0;
  static constexpr double kForgetSec = 60.0;
  static constexpr const char* kTopic = "srf/apps";
  static constexpr const char* kDetailService = "srf/apps/";  // + id

  AppsModel(Store& store, Worker& worker);
  ~AppsModel();  // wakes a question that still waits for an answer: the worker goes after it
  AppsModel(const AppsModel&) = delete;
  AppsModel& operator=(const AppsModel&) = delete;

  // 화면 스레드에서. label 순. kForget 넘게 안 들린 App 은 여기서 잊는다.
  //   다시 켠 App (같은 이름의 새 id 가 들린다) 의 옛 id 는 멈추는 즉시 새 것으로 합친다 — 흐린 옛 줄이 남지 않게. app = Robots 규칙
  [[nodiscard]] std::vector<AppCard> cards(Clock::time_point now = Clock::now());
  // 보이는 App 모두의 srf/apps/<id> 를 작업 스레드에서 부르고 겹침을 센다 (겹침을 가리려고 모두 받는다)
  [[nodiscard]] Task<AppDetail> detail(const std::string& id);
  // 로봇 찾기: 같은 네트워크의 비콘 (작업 스레드에서 1.5 초, 이 App 자신은 뺀다) · 그중 지금 안 들리는 App 들
  [[nodiscard]] Task<std::vector<srf_engine::net::DiscoveredPeer>> discover();
  [[nodiscard]] std::vector<srf_engine::net::DiscoveredPeer> unheard(std::vector<srf_engine::net::DiscoveredPeer> found);
  // "나에게 붙여줘" (ConnectToMe) 를 작업 스레드에서: 부탁할 수 있는 App (1.5 초) · 부탁하고 알려 준 주소
  [[nodiscard]] const ConnectToMe& connect_to_me() const { return connect_to_me_; }
  [[nodiscard]] Task<std::vector<ConnectToMe::Target>> find_to_ask();
  [[nodiscard]] Task<std::string> ask_to_connect(srf_engine::net::PeerServer app);

  // 새 보고가 왔다 (화면 스레드)
  Signal<> changed;

 private:
  void collect();

  struct Heard {
    AppCard card;
    Clock::time_point at;
  };
  srf_engine::Context& context_;
  Robots& attached_;
  Dispatcher& dispatcher_;
  Worker& worker_;
  ConnectToMe connect_to_me_;
  TopicInbox<srf_engine::msgs::String> inbox_;
  std::map<std::string, Heard> apps_;  // id →
  LinkHistory history_;
  std::shared_ptr<std::atomic<bool>> closing_ = std::make_shared<std::atomic<bool>>(false);
  Connection inbox_changed_;
};

}  // namespace srf_viz::core
