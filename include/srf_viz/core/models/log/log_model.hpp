#pragma once
// 로그 화면 · 경고 칸의 모델: rosout 을 Store 에서 TopicInbox 로 받아 한 줄도 놓치지 않는다 (최신 값만 보는 latest() 와 달리).
// 엔진 스레드는 받은 줄을 우편함에 넣기만 하고, 화면 스레드가 changed (몰아서 한 번) 에 꺼내 LogBuffer 에 쌓는다 (docs §6).
// 거르기 = LogFilter + 보는 로봇 (Robots::focus). 아직 안 본 경고 · 오류 수는 로봇별로 센다.
#include <cstddef>
#include <map>
#include <string>
#include <vector>

#include "srf_engine/msgs.hpp"
#include "srf_viz/core/connection.hpp"
#include "srf_viz/core/models/log/log_buffer.hpp"
#include "srf_viz/core/models/log/log_filter.hpp"
#include "srf_viz/core/signal.hpp"
#include "srf_viz/core/topic_inbox.hpp"

namespace srf_viz::core {

class Robots;
class Store;

class LogModel {
 public:
  static constexpr std::size_t kCapacity = 1000;
  struct Tally {
    std::size_t warnings = 0;
    std::size_t errors = 0;  // ERROR · FATAL
  };

  explicit LogModel(Store& store, std::size_t capacity = kCapacity);
  LogModel(const LogModel&) = delete;
  LogModel& operator=(const LogModel&) = delete;

  [[nodiscard]] const LogBuffer& buffer() const { return buffer_; }
  [[nodiscard]] LogFilter& filter() { return filter_; }
  [[nodiscard]] const LogFilter& filter() const { return filter_; }
  // 거른 줄 (오래된 것부터) — 수준 + 보는 로봇
  [[nodiscard]] std::vector<const LogEntry*> visible() const;

  // 아직 안 본 경고 · 오류 (로봇별, "" = 이 App)
  [[nodiscard]] const std::map<std::string, Tally>& unseen() const { return unseen_; }
  [[nodiscard]] Tally unseen_total() const;
  // 로그를 봤다 (로그 화면이 보이는 동안)
  void mark_seen();

  // 새 줄이 쌓임 (몰아서) · 안 본 수가 바뀜
  Signal<> changed;

 private:
  void flush();

  Robots& apps_;
  LogBuffer buffer_;
  LogFilter filter_;
  std::map<std::string, Tally> unseen_;
  TopicInbox<srf_engine::msgs::Log> inbox_;  // 화면이 멈춰도 capacity 넘게 쌓지 않는다
  Connection arrived_;                       // 마지막에 — 먼저 끊긴다
};

}  // namespace srf_viz::core
