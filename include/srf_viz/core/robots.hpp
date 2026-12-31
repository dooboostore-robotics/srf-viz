#pragma once
// 이 viz 에 붙은 App 들 · "대상" (명령을 같이 받는 App 들) · "기준 ★" (focus — 화면 · 따라가기 · 한 App 에게만 가는 명령이 그 App).
// 이름 = 그 App 의 Context::name() (보통 호스트 이름). App 이 있으면 대상은 1 개 이상이고 기준은 늘 대상 안에 있다.
//   Store 의 latest() 는 기준 로봇 것 · services 의 것은 기준에게만 · 이름이 _to_targets 로 끝나는 것은 대상 모두에게.
//   다른 App 이 하나도 없으면 (이 App 안) 기준 "" = 모두.
// App 사이에 구분이 없다 (로봇 · viz · probe · tui 모두 같다) — 붙었거나 메시지를 보낸 App 은 모두 목록에 든다. 끊겨도 남는다: 다시 붙은 App 은 새 App 이 아니라 고름이 그대로다
//   (클래스 이름 Robots 는 예전 이름 그대로 — 뜻은 "붙은 App 들")
#include <chrono>
#include <map>
#include <optional>
#include <mutex>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "srf_engine/context.hpp"
#include "srf_viz/core/app_label.hpp"
#include "srf_viz/core/dispatcher.hpp"
#include "srf_viz/core/lifetime.hpp"
#include "srf_viz/core/signal.hpp"

namespace srf_viz::core {

class Robots {
 public:
  Robots(srf_engine::Context& context, Dispatcher& dispatcher);
  Robots(const Robots&) = delete;
  Robots& operator=(const Robots&) = delete;

  // 이름순 · 같은 이름은 하나 (붙었거나 메시지를 보낸 App 모두)
  [[nodiscard]] std::vector<std::string> names() const;
  // 메시지를 보낸 App 을 알린다 (어느 스레드든). 처음 보는 App 이면 changed
  void seen(const std::string& name);
  void seen(const srf_engine::net::MessageOrigin& from);  // 이름과 id 를 함께
  // 그 이름의 App id (srf/apps · peer hello). 다시 켠 App 은 새 id 로 바뀐다 (어느 스레드든)
  void identify(const std::string& name, const std::string& id);
  // 그 App 이 받는 것 (구독 · 서비스) 이 있나 (srf/apps). 없으면 (중계만 하는 router) 저절로 대상이 되지 않고 모두 선택에도 안 든다 (어느 스레드든)
  void receives(const std::string& name, bool any);
  // 그 로봇에게서 마지막으로 들은 뒤 [s] (못 들었으면 nullopt) · 지금 peer 로 붙어 있나 (화면 스레드)
  [[nodiscard]] std::optional<double> last_seen_sec(const std::string& name, std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now()) const;
  [[nodiscard]] bool connected(const std::string& name) const { return peers_.count(name) != 0; }
  // 연결된 peer 목록을 다시 본다 (화면 스레드의 tick 에서). 처음 보는 App 이면 seen 과 같이 목록에 든다. 바뀌었으면 changed
  void refresh();
  // 다른 App 이 하나도 없다 (지금 붙어 있는 것까지 본다. 어느 스레드든): 이때만 명령이 모두에게 가도 된다
  [[nodiscard]] bool alone() const;

  // 아래는 화면 스레드에서
  // 기준 ★ (보는 로봇). 로봇이 있으면 늘 하나 (처음 로봇이 붙을 때 저절로 — prefer 한 이름이 있으면 그것. 먼저 저절로 뽑힌 App 은 prefer 한 App 이 붙으면 물러난다 — 사람이 이미 썼으면 (commanded) 남는다)
  [[nodiscard]] std::string focus() const;
  // 화면에 그릴 로봇: 대상, "모두 보기" 면 첫 로봇 (이름순 — 웹의 처음 켜 둔 App 과 같다). 로봇마다 지도 · map→odom 이 달라
  //   여럿을 한 버퍼에 섞으면 지도가 로봇마다 번갈아 바뀌고 TF 가 뒤섞였다. 명령 대상은 그대로 target() (모두)
  [[nodiscard]] std::string shown() const;
  // 기준을 바꾼다. 대상이 아니던 로봇이면 대상에도 넣는다 ("" = 기준 없음 — 로봇이 없을 때만 뜻이 있다)
  void set_focus(const std::string& name);
  // 대상 (이름순) · 그 로봇이 대상인가
  [[nodiscard]] std::vector<std::string> targets() const;
  // 같은 순간의 기준과 대상 (따로 물으면 그 사이에 바뀔 수 있다)
  [[nodiscard]] std::pair<std::string, std::vector<std::string>> choice() const;
  [[nodiscard]] bool targeted(const std::string& name) const;
  // 대상에 넣기 · 빼기. 마지막 대상은 못 뺀다 (1 대 이상). 기준을 빼면 남은 첫 대상이 기준
  void set_targeted(const std::string& name, bool on);
  // 모두 선택 (붙은 로봇 모두) · 모두 해제 (기준만 남긴다)
  void select_all();
  void select_none();
  // 저장해 둔 고름 (이름 — 웹 localStorage · Qt QSettings · TUI 세션). 그 이름의 로봇이 붙으면 대상 · 기준이 된다
  void prefer(std::vector<std::string> targets, const std::string& reference);
  // 지금 대상을 사람이 골랐나 (아니면 저절로 뽑혔거나 prefer 한 것). 고른 것만 저장한다 (어느 스레드든)
  [[nodiscard]] bool chosen() const;
  // 사람이 화면으로 로봇을 부리고 있다: 저절로 뽑힌 App 이 이제 물러나지 않고, prefer 한 것은 끝난다. 목표를 받은 로봇이 대상에서 빠지면 취소 · 정지가 다른 로봇에게 간다.
  //   명령마다 부르지 않는다 (새 플러그인이 빠뜨린다): Qt 는 보기 · 패널을 누를 때 (CommandWatch), 터미널은 키를 누를 때, 그리고 DriveChannel 과 TopicService 의 발행 (어느 스레드든)
  void commanded();
  // 보이는 꼴 "이름#id" (app_label · id 를 모르면 이름, 이름이 비면 "이 App")
  [[nodiscard]] std::string label(const std::string& name) const;
  // 기준에게만 보낼 필터 (기준이 없으면 모두)
  [[nodiscard]] srf_engine::net::AppFilter target() const;
  // 대상마다 하나씩: 서비스는 답이 하나라 App 마다 부른다 (대상이 없으면 {모두} 하나). 토픽은 TopicService::publish_to_targets 가 목록 하나로 한 번 낸다
  [[nodiscard]] std::vector<srf_engine::net::AppFilter> target_filters() const { return filters(targets()); }
  [[nodiscard]] static std::vector<srf_engine::net::AppFilter> filters(const std::vector<std::string>& names);
  // 대상 고르기 (웹 팝업 · Qt 팝업 · TUI 창) 의 줄: 로봇마다 ☑ 대상 · ★ 기준 · ● 살아 있음 · "이름#id" · 마지막 수신
  struct Row {
    std::string name;
    std::string label;
    bool targeted = false;
    bool reference = false;
    bool live = false;               // peer 로 붙어 있거나 kLiveSec 안에 들었다
    std::optional<double> age_sec;   // 마지막 수신 뒤 (못 들었으면 없음)
  };
  static constexpr double kLiveSec = 5.0;
  [[nodiscard]] std::vector<Row> rows(std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now()) const;
  // 헤더 · 패널의 한 줄: "★ pak#00f7d6 +1" (로봇이 없으면 "")
  [[nodiscard]] std::string targets_text() const;

  Signal<> changed;

 private:
  void notify();
  void choose();  // 사람이 골랐다 (mutex_ 를 잡고 부른다)
  void join(const std::string& name);  // 처음 보는 App: 고른 적 있으면 대상 · 기준으로 (mutex_ 를 잡고 부른다)
  // 저절로 뽑힌 대상이 받는 것 없는 App 이고 받는 App 이 있으면 그 App 을 대상으로 (mutex_ 를 잡고 부른다). 바뀌었으면 true.
  //   사람이 고르거나 부린 로봇 · prefer 한 로봇은 떠나지 않는다: 켜지는 동안 받는 것이 잠깐 없는데, 그때 누른 것이 다른 로봇에게 간다
  bool leave_silent_targets();

  srf_engine::Context& context_;
  Dispatcher& dispatcher_;
  mutable std::mutex mutex_;
  std::map<std::string, std::optional<std::chrono::steady_clock::time_point>> seen_;  // mutex_ · 이름 → 마지막으로 들은 때 (붙기만 했으면 없음)
  std::set<std::string> peers_;  // 화면 스레드
  std::string focus_;            // mutex_ (구독 콜백이 읽는다) · 기준 ★
  std::set<std::string> targets_;  // mutex_ · 대상 (기준 포함)
  std::set<std::string> wanted_;   // mutex_ · prefer 한 대상 이름 (아직 안 붙은 것도)
  std::string wanted_focus_;       // mutex_
  std::string stand_in_;           // mutex_ · 아무도 고르지 않았는데 대상이 된 App ("" = 없다 · 사람이 골랐다 · 부렸다)
  bool chosen_ = false;            // mutex_
  std::set<std::string> silent_;   // mutex_ · 받는 것이 없는 App
  std::map<std::string, std::string> ids_;  // mutex_ · 이름 → 지금 id
  Lifetime lifetime_;
};

}  // namespace srf_viz::core
