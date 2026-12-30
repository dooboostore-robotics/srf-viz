#pragma once

#include <chrono>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace srf_viz::web {

using HttpHeaders = std::map<std::string, std::string>;  // 이름은 소문자

[[nodiscard]] std::string pc_name();  // 이 컴퓨터의 이름 (소문자)
[[nodiscard]] bool is_ip(const std::string& name);  // IPv4 · IPv6 주소 (괄호 없이)

// 브라우저로 연 다른 사이트가 시킨 요청이 아닌가. Host 는 IP · localhost · 이 PC 의 이름 (그대로 또는 .local) 만 받는다 — 남의 도메인을
// 이 서버의 IP 로 돌려놓는 DNS 리바인딩을 막는다. Origin 이 있으면 (WebSocket 은 늘 있다) 이 서버의 방식 (secure = https) 과 Host 까지 같아야 한다.
[[nodiscard]] bool own_page_request(const HttpHeaders& headers, bool secure);

// 이 PC 에서 바로 연 것인가 (PIN 을 묻지 않는다). 프록시가 넘긴 것은 상대가 loopback 이어도 아니다.
[[nodiscard]] bool from_this_pc(const std::string& peer, const HttpHeaders& headers);

// 켤 때마다 새로 정하는 숫자 6 자리 PIN 과 그것으로 연 세션. 모두 메모리에만 있다 (다시 켜면 무효).
class PinLogin {
 public:
  using Clock = std::chrono::steady_clock;
  struct Result {
    std::string session;   // 맞았을 때만 (128 비트 16진)
    bool checked = false;  // false = 기다리는 중이라 PIN 을 보지도 않았다
    int wait_s = 0;        // 다음에 해 볼 수 있을 때까지
  };

  PinLogin();
  [[nodiscard]] const std::string& pin() const { return pin_; }
  [[nodiscard]] Result login(const std::string& peer, const std::string& pin, Clock::time_point now = Clock::now());
  [[nodiscard]] bool has_session(const std::string& id) const;

 private:
  struct Failures {
    int count = 0;
    Clock::time_point last{};
  };
  // 거저 틀려도 되는 횟수를 넘으면 1 · 2 · 4 … 초, 길어도 longest
  struct Limit {
    int free;
    std::chrono::seconds longest;
  };
  static int wait_s(const Failures& failures, const Limit& limit, Clock::time_point now);
  static void fail(Failures& failures, Clock::time_point now);
  [[nodiscard]] int wait_s(const std::string& peer, Clock::time_point now) const;

  std::string pin_;
  mutable std::mutex mutex_;
  std::vector<std::string> sessions_;
  std::map<std::string, Failures> by_peer_;
  Failures all_;  // 주소를 여럿 써서 나눠 넣는 것까지
};

}  // namespace srf_viz::web
