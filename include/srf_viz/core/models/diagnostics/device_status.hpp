#pragma once
// 장치 하나의 진단 항목 (이름으로) 을 로봇별로 지켜본다: 보는 로봇 (없으면 가장 최근에 보낸 로봇) 의 최근 상태 · 값.
// 드라이버 화면 (OpenCR · LDS-03 · RealSense · 자원) 이 같이 쓴다. 노드마다 따로 내는 배열을 놓치지 않게 TopicInbox 로 받는다.
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "srf_engine/msgs.hpp"
#include "srf_engine/node.hpp"
#include "srf_viz/core/connection.hpp"
#include "srf_viz/core/robots.hpp"
#include "srf_viz/core/signal.hpp"
#include "srf_viz/core/store.hpp"
#include "srf_viz/core/topic_inbox.hpp"
#include "srf_viz/core/trail.hpp"

namespace srf_viz::core {

class DeviceStatus {
 public:
  using Clock = std::chrono::steady_clock;

  // fresh: 이보다 오래 소식이 없으면 current() 가 nullopt (끊김)
  DeviceStatus(Store& store, std::string name, Clock::duration fresh = std::chrono::seconds(3))
      : apps_(store.robots()),
        name_(std::move(name)),
        fresh_(fresh),
        inbox_(store.topic<srf_engine::msgs::DiagnosticArray>(srf_engine::DIAGNOSTICS_TOPIC_NAME, srf_engine::QOS_DIAGNOSTICS)),
        changed_(inbox_.slot().changed.connect([this] { collect(); })) {}
  DeviceStatus(const DeviceStatus&) = delete;
  DeviceStatus& operator=(const DeviceStatus&) = delete;

  [[nodiscard]] const std::string& name() const { return name_; }

  struct Seen {
    srf_engine::msgs::DiagnosticStatus status;
    Clock::duration age{};
  };

  // 화면 스레드에서. 보는 로봇 (없으면 가장 최근) 의 상태, fresh 안에 온 것만
  [[nodiscard]] std::optional<srf_engine::msgs::DiagnosticStatus> current(Clock::time_point now = Clock::now()) const {
    auto seen = last(now);
    if (!seen || seen->age > fresh_) return std::nullopt;
    return std::move(seen->status);
  }

  // 신선함과 상관없이 마지막으로 들은 것과 그 나이 (끊김 표시용)
  [[nodiscard]] std::optional<Seen> last(Clock::time_point now = Clock::now()) const {
    const Heard* pick = shown();
    if (pick == nullptr) return std::nullopt;
    return Seen{pick->status, now - pick->at};
  }

  // 값 하나 (없으면 fallback)
  [[nodiscard]] static std::string value(const srf_engine::msgs::DiagnosticStatus& status, const std::string& key,
                                         const std::string& fallback = "-") {
    for (const auto& entry : status.values) {
      if (entry.key == key) return entry.value;
    }
    return fallback;
  }

  // 숫자 값 하나의 최근 기록 (진단이 올 때마다 하나, Trail::kKeep 개) — 보는 로봇 것. 숫자가 아니거나 없으면 비어 있다
  [[nodiscard]] std::vector<double> history(const std::string& key) const {
    const Heard* heard = shown();
    if (heard == nullptr) return {};
    const auto found = heard->trails.find(key);
    return found == heard->trails.end() ? std::vector<double>{} : found->second.values();
  }

  // 이 항목이 새로 왔다 (화면 스레드, 보낸 App 이름 · 상태)
  Signal<const std::string&, const srf_engine::msgs::DiagnosticStatus&> updated;

 private:
  struct Heard {
    srf_engine::msgs::DiagnosticStatus status;
    Clock::time_point at;
    std::uint64_t sequence = 0;
    std::map<std::string, Trail> trails;  // 숫자 값마다
  };

  // 보는 로봇 (없으면 가장 최근에 보낸 로봇) 의 것
  [[nodiscard]] const Heard* shown() const {
    if (const std::string focus = apps_.focus(); !focus.empty()) {
      const auto found = by_app_.find(focus);
      return found == by_app_.end() ? nullptr : &found->second;
    }
    const Heard* pick = nullptr;
    for (const auto& [app, heard] : by_app_) {
      if (pick == nullptr || heard.sequence > pick->sequence) pick = &heard;
    }
    return pick;
  }

  void collect() {
    const auto now = Clock::now();
    for (const auto& letter : inbox_.drain()) {
      for (const auto& status : letter.message->status) {
        if (status.name != name_) continue;
        Heard& heard = by_app_[letter.origin];
        heard.status = status;
        heard.at = now;
        heard.sequence = ++sequence_;
        for (const auto& entry : status.values) {
          char* end = nullptr;
          const double value = std::strtod(entry.value.c_str(), &end);
          if (end != entry.value.c_str() && *end == '\0') heard.trails[entry.key].push(value);
        }
        updated.emit(letter.origin, status);
      }
    }
  }

  Robots& apps_;
  std::string name_;
  Clock::duration fresh_;
  TopicInbox<srf_engine::msgs::DiagnosticArray> inbox_;
  std::map<std::string, Heard> by_app_;
  std::uint64_t sequence_ = 0;
  Connection changed_;  // 마지막에 — 먼저 끊긴다
};

}  // namespace srf_viz::core
