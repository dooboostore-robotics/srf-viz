#pragma once
// 명령 → 토픽 (cmd_vel_teleop). 대상 = Robots 의 대상 모두 (헤더의 대상 고르기 하나 — 텔레옵이 따로 고르지 않는다), 로봇이 없으면 모두.
// 대상이 바뀌면 빠지는 로봇에게 정지를 먼저 보낸다. 대상 계산은 화면 스레드, send 는 어느 스레드든.
#include <mutex>
#include <string>
#include <vector>

#include "srf_viz/core/models/teleop/teleop_command.hpp"
#include "srf_viz/core/signal.hpp"

namespace srf_viz::core {

class Bus;
class Robots;

class TeleopChannel {
 public:
  TeleopChannel(Bus& bus, Robots& robots, std::string topic = "cmd_vel_teleop");
  TeleopChannel(const TeleopChannel&) = delete;
  TeleopChannel& operator=(const TeleopChannel&) = delete;

  void send(const TeleopCommand& command);
  [[nodiscard]] std::string route_text() const;  // "→ pak#00f7d6, pa23#…" · "→ 이 App"
  [[nodiscard]] const std::string& topic() const { return topic_; }

 private:
  void refresh();

  Bus& bus_;
  Robots& robots_;
  std::string topic_;
  mutable std::mutex mutex_;
  std::vector<std::string> names_;  // mutex_ · 지금 대상 (비면 모두)
  std::string text_;                // mutex_
  Connection robots_changed_;
};

}  // namespace srf_viz::core
