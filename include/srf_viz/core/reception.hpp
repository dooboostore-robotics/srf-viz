#pragma once
// 화면이 누구 것을 받나: 고른 App 의 토픽만. 나머지 App 은 보내지도 않는다 (Context::topics().receive_from). 웹 게이트웨이 · Qt · 터미널이 같이 쓴다.
//   늘 모두에게서 받는 토픽 (App 목록 · 지도 고르개의 지도) 과, 사람이 끈 토픽이 따로 있다. 이 노드 이름으로 만든 구독에만 미친다
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace srf_engine {
class Context;
}

namespace srf_viz::core {

class Reception {
 public:
  Reception(srf_engine::Context& context, std::string node) : context_(context), node_(std::move(node)) {}
  Reception(const Reception&) = delete;
  Reception& operator=(const Reception&) = delete;

  // 아래는 어느 스레드든. 구독 콜백이 읽는 잠금을 쥔 채로 부르지 않는다 (남은 latched 값이 바로 올 수 있다)
  void pick(const std::vector<std::string>& apps);  // 비면 모두
  void from_all(const std::string& topic);
  void mute(const std::string& topic, bool muted);                          // 어느 App 의 것도
  void mute(const std::string& topic, const std::string& app, bool muted);  // 그 App 의 것만. 이름으로 기억한다 (다시 켜 id 가 바뀌어도)

  [[nodiscard]] bool muted(const std::string& topic, const std::string& app = {}) const;
  [[nodiscard]] std::vector<std::string> muted_apps(const std::string& topic) const;
  [[nodiscard]] const std::string& node() const { return node_; }

 private:
  void apply();

  srf_engine::Context& context_;
  const std::string node_;
  std::mutex apply_mutex_;  // 바꾼 차례대로 알린다. mutex_ 보다 먼저
  mutable std::mutex mutex_;
  std::set<std::string> picked_, all_, off_;  // mutex_ · 고른 App · 모두에게서 받는 토픽 · 끈 토픽
  std::map<std::string, std::set<std::string>> muted_;  // mutex_ · 토픽 → 끈 App
};

}  // namespace srf_viz::core
