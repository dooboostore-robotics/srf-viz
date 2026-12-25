#pragma once
// 상태바 경고 칸: 아직 안 본 로그 오류 · 경고 수와 보낸 로봇들 ("✗ 오류 2 · ⚠ 경고 1 (pak, pa23)"). 없으면 안 보인다.
// Enter → 로그 화면 (경로 "log").
#include <functional>
#include <utility>

#include "srf_viz/tui/bars/state/state.hpp"

namespace srf_viz::core {
class LogModel;
class Robots;
}  // namespace srf_viz::core

namespace srf_viz::features {

class LogAlertState final : public tui::State {
 public:
  LogAlertState(const core::LogModel& model, const core::Robots& robots, std::function<void()> open_log)
      : model_(model), robots_(robots), open_log_(std::move(open_log)) {}
  [[nodiscard]] std::string text() const override;
  [[nodiscard]] core::Tone tone() const override;
  [[nodiscard]] bool focusable() const override { return static_cast<bool>(open_log_); }
  void activate() override {
    if (open_log_) open_log_();
  }

 private:
  const core::LogModel& model_;
  const core::Robots& robots_;
  std::function<void()> open_log_;
};

}  // namespace srf_viz::features
