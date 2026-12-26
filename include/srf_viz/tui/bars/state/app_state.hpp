#pragma once
// 대상 칸 (Enter → Apps 에서 대상 고르기). 고를 로봇이 있을 때만 포커스된다
#include <functional>
#include <utility>

#include "srf_viz/tui/bars/state/state.hpp"

namespace srf_viz::core {
class Robots;
}

namespace srf_viz::tui {

class AppState final : public State {
 public:
  AppState(core::Robots& apps, std::function<void()> on_activate) : apps_(apps), activate_(std::move(on_activate)) {}
  [[nodiscard]] std::string text() const override;
  [[nodiscard]] core::Tone tone() const override;
  [[nodiscard]] bool focusable() const override;
  void activate() override {
    if (activate_) activate_();
  }

 private:
  core::Robots& apps_;
  std::function<void()> activate_;
};

}  // namespace srf_viz::tui
