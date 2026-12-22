#pragma once
// 함수로 정하는 칸 (Adapter) — 작은 칸을 위해 클래스를 만들지 않아도 되게
#include <functional>
#include <string>
#include <utility>

#include "srf_viz/tui/bars/state/state.hpp"

namespace srf_viz::tui {

class TextState final : public State {
 public:
  TextState(std::function<std::string()> text, std::function<core::Tone()> tone = {}, std::function<void()> on_activate = {},
            std::function<Lines()> summary = {})
      : text_(std::move(text)), tone_(std::move(tone)), activate_(std::move(on_activate)), summary_(std::move(summary)) {}
  [[nodiscard]] std::string text() const override { return text_ ? text_() : std::string(); }
  [[nodiscard]] core::Tone tone() const override { return tone_ ? tone_() : core::Tone::Normal; }
  [[nodiscard]] Lines summary() const override { return summary_ ? summary_() : State::summary(); }
  [[nodiscard]] bool focusable() const override { return static_cast<bool>(activate_); }
  void activate() override {
    if (activate_) activate_();
  }

 private:
  std::function<std::string()> text_;
  std::function<core::Tone()> tone_;
  std::function<void()> activate_;
  std::function<Lines()> summary_;
};

}  // namespace srf_viz::tui
