#pragma once
// srf/apps 로 들은 App 하나의 자기 소개 (값 · 카드 한 장). 링크 추이는 LinkHistory, 나이 · 흐려짐은 AppsModel 이 채운다.
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "srf_engine/util/json.hpp"
#include "srf_viz/core/app_label.hpp"
#include "srf_viz/core/models/apps/app_clock.hpp"

namespace srf_viz::core {

// 그 App 이 붙은 App 들 사이를 잇는가: "중계 모두" · "중계 viz" (relay.filter) · "중계 안 함"
[[nodiscard]] std::string relay_text(const srf_engine::Json& intro);
// 그 App 이 붙어 가는 서버들 (net::server_text): 예비로 옮겼으면 어디로인지도
[[nodiscard]] std::vector<std::string> servers_text(const srf_engine::Json& intro);

// 한 연결 (그 App 에서 본 것). dir "out" = 이 App 이 붙었다, "in" = 상대가 붙었다
struct AppLink {
  std::string app, id, endpoint, dir;
  double rtt_ms = -1.0;  // -1 = 아직 모름
  double tx_rate = 0.0, rx_rate = 0.0, tx_bytes = 0.0, rx_bytes = 0.0;
  long long queued = 0, dropped = 0;
  double queued_bytes = 0.0;
  std::vector<double> rtt_history, rate_history;  // 최근 1 분 (붙인 쪽 기록 — 받은 쪽 카드도 같은 연결의 것)
  bool dropping = false;                           // 기록 동안 버림이 늘었다
};

struct AppCard {
  std::string app, id;
  int protocol = 0;
  int listen = 0;  // 0 = 받지 않음
  bool authenticated = false;
  bool receives = true;  // 구독 · 서비스가 하나라도 있다 (없으면 중계만 하는 App — 저절로 대상이 되지 않는다)
  std::string relay;     // relay_text
  std::vector<std::string> servers;
  std::vector<AppLink> links;
  double age_sec = 0.0;  // 마지막 수신부터
  bool stale = false;    // 안 들린다 (값은 마지막 그대로)
  double fade = 1.0;     // 1 → 0.25 (안 들린 뒤 흐려지다 잊힌다)
  AppClock clock;        // 이 viz 와의 시계 차이 (AppsModel 이 채운다)

  // "앱#id" (app_label — 이름은 겹칠 수 있어 id 를 붙인다)
  [[nodiscard]] std::string label() const { return app_label(app, id); }
  // srf/apps 의 JSON 하나 → 카드. id 가 없으면 nullopt
  [[nodiscard]] static std::optional<AppCard> parse(std::string_view json);
};

}  // namespace srf_viz::core
