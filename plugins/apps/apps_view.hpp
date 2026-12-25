#pragma once

#include <chrono>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "srf_engine/msgs.hpp"
#include "srf_engine/net/net_peer.hpp"
#include "srf_engine/node.hpp"
#include "srf_viz/core/models/apps/app_card.hpp"
#include "srf_viz/core/models/apps/app_clock.hpp"

namespace srf_viz {

// 한 연결 (그 App 에서 본 것). dir "out" = 이 App 이 붙었다 (상대가 부모), "in" = 상대가 붙었다
struct AppLink {
  std::string app, id, endpoint, dir;
  double rtt_ms = -1.0, tx_rate = 0.0, rx_rate = 0.0, tx_bytes = 0.0, rx_bytes = 0.0;
  long long queued = 0, dropped = 0;
  double queued_bytes = 0.0;
  std::vector<double> rtt_history, rate_history;  // 최근 1 분 (붙인 쪽 기록 — 받은 쪽 카드도 같은 연결의 것)
  bool dropping = false;                           // 기록 동안 버림이 늘었다
};

// 카드 하나 = srf/apps 를 낸 App 하나
struct AppCard {
  std::string app, id;
  int protocol = 0, listen = 0;
  bool authenticated = false;
  std::string relay;     // core::relay_text
  std::vector<std::string> servers;
  std::vector<AppLink> links;
  double age_sec = 0.0;  // 마지막 수신부터
  bool stale = false;    // kStaleSec 넘게 안 들린다 (값은 마지막 그대로)
  double fade = 1.0;     // 1 → 0.25 (안 들린 뒤 흐려지다 kForgetSec 에 사라진다)
  core::AppClock clock;  // 이 viz 와의 시계 차이
};

// srf/apps/<id> (그 App 이 내는 토픽 · 구독 · 서비스). shared_*: 다른 App 도 같이 내는 것 → 그 App 들
struct AppDetail {
  std::string error;  // 비어 있지 않으면 못 받았다
  std::vector<std::string> publishes, subscribes, services;
  std::map<std::string, std::vector<std::string>> shared_topics, shared_services;
};

// Qt · TUI Apps 패널이 같이 쓰는 모델 (웹 Apps 탭과 같은 규칙).
class AppsView {
 public:
  static constexpr double kStaleSec = 5.0;
  static constexpr double kForgetSec = 60.0;
  static constexpr std::size_t kHistory = 30;  // 2 초 × 30 = 1 분

  explicit AppsView(srf_engine::Node& node);

  // 이름순. kForgetSec 넘게 안 들린 App · 다시 켠 App 의 옛 id (같은 이름이 새 id 로 들린다) 는 여기서 잊는다
  [[nodiscard]] std::vector<AppCard> snapshot(std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now());
  // 보이는 App 모두의 srf/apps/<id> 를 부른다 (막는다 — 화면 스레드 밖에서). 겹침 (!) 을 가리려고 모두 받는다
  [[nodiscard]] AppDetail detail(const std::string& id);
  // 로봇 찾기: 같은 네트워크의 비콘 (1.5 초 막는다 — 화면 스레드 밖에서) 중 지금 안 들리는 App (self = 이 viz 이름은 뺀다)
  [[nodiscard]] std::vector<srf_engine::net::DiscoveredPeer> discover_missing(const std::string& self);

 private:
  using Clock = std::chrono::steady_clock;
  struct Heard {
    std::string json;
    Clock::time_point at;
  };
  struct Sample {
    double rtt, rate;
    long long dropped;
  };

  srf_engine::Node& node_;
  std::mutex mutex_;
  std::map<std::string, Heard> apps_;
  std::map<std::string, std::deque<Sample>> history_;  // "붙인 App id|받은 App id"
  srf_engine::Subscription<srf_engine::msgs::String> subscription_;
};

// "1.2M" · "340K" · "12B"
[[nodiscard]] std::string human_bytes(double bytes);
// "0.4ms" · "12ms" · "rtt -"
[[nodiscard]] std::string rtt_text(double rtt_ms);
// 값들의 작은 막대 그래프 "▁▂▅▇" (음수는 건너뛴다)
[[nodiscard]] std::string spark(const std::vector<double>& values);
using core::app_label;

}  // namespace srf_viz
