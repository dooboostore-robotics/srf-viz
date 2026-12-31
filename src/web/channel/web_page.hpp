#pragma once

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "srf_viz/web/web_rpc.hpp"

namespace srf_viz::web {

class WebSocketSession;

// 열린 화면 하나: 소켓 셋을 묶고, 셋으로 나뉘어 온 것의 차례를 지킨다.
//   화면은 부를 때마다 그때까지 소켓마다 보낸 수를 적는다. 보통 부르기는 그것이 다 온 뒤에, 서비스와 액션이 한 줄로 돈다 (소켓이 하나인 것처럼)
//   멈추는 부르기는 아직 오는 중인 것을 기다리지 않는다. 그보다 먼저 보냈는데 아직 안 한 것 (늦게 온 것 · 여기나 WebRpc 의 줄에 선 것) 은, 움직이는 토픽이면 버리고 부르기면 거절한다
//   셋 가운데 하나가 끊기면 화면이 떠난 것이다. 나머지로 이미 보낸 것은 잠깐 더 읽되 멈춤과 움직이지 않는 토픽만 한다
class WebPage {
 public:
  enum class Line : std::size_t { Topic, Service, Action };
  static constexpr std::size_t kLines = 3;
  using Counts = std::array<std::uint64_t, kLines>;
  struct Call {
    WebRpc::Turn turn = WebRpc::Turn::InOrder;
    Counts sent{};  // 화면이 이것을 보내기 전에 소켓마다 보낸 수
    // 바로 돌아온다. still: 제 차례가 왔을 때 아직 해도 되나 (줄에 선 사이 멈춤이 앞질렀나)
    std::function<void(WebRpc::Still still)> run;
    std::function<void(const char* why)> refuse;  // why: 글의 키
    std::string what = {};  // WebRpc::what: 멈춤만 적는다
  };

  WebPage() = default;
  WebPage(const WebPage&) = delete;
  WebPage& operator=(const WebPage&) = delete;

  // false = 그 자리가 이미 찼거나 화면이 떠났다
  bool take(Line line);
  void attach(Line line, const std::shared_ptr<WebSocketSession>& session);
  // 그 소켓이 끊겼다. 처음 떠나는 것이 나머지를 잠깐 기다렸다가 끊는다 (탭이 닫힐 때 셋은 차례 없이 끊긴다)
  void leave(Line line);

  // 토픽 소켓으로 하나 왔다. moves: 보낸 쪽이 로봇을 움직이는 것이라고 적었다
  void topic(bool moves, const std::function<void()>& pass);
  // 서비스나 액션 소켓으로 하나 왔다
  void call(Line line, Call call);
  // 부르기가 아닌 것 (읽지 못한 글)
  void skip(Line line);

 private:
  struct Held {
    Line line;
    std::uint64_t number;
    Call call;
  };
  static std::size_t at(Line line) { return static_cast<std::size_t>(line); }
  bool begin_publish();
  void end_topic();
  [[nodiscard]] WebRpc::Still still(const Held& held) const;
  [[nodiscard]] bool ready(const Held& held) const;
  void run_ready();
  void refuse_before_stop();

  std::mutex mutex_;
  std::condition_variable left_;
  bool closed_ = false;
  std::array<bool, kLines> taken_{};  // 붙어 있는 (붙는 중인) 소켓
  std::array<std::weak_ptr<WebSocketSession>, kLines> sessions_;
  Counts arrived_{};
  // 마지막 멈춤보다 먼저 보낸 수. WebRpc 의 줄에 선 것이 화면보다 오래 산다
  const std::shared_ptr<std::array<std::atomic<std::uint64_t>, kLines>> stopped_ = std::make_shared<std::array<std::atomic<std::uint64_t>, kLines>>();
  std::deque<Held> held_;
  bool publishing_ = false;           // 움직이는 토픽이 나가는 중이다 (KEEP_ALL 이면 막혀 있을 수 있다)
  std::vector<Call> after_publish_;   // 그 뒤에 할 멈춤. E-STOP 은 여기 서지 않는다
};

}  // namespace srf_viz::web
