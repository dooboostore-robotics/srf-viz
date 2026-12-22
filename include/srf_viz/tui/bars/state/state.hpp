#pragma once
// 상태바 한 칸의 부모 (Template Method): text() · tone() 만 정하면 된다. 빈 글이면 그 칸은 안 보인다.
// focusable 칸은 Tab 으로 상태바에 들어가 ←→ 로 고르고 Enter → activate() (예: 진단 칸 → 진단 화면).
#include <string>
#include <utility>

#include "srf_viz/core/tone.hpp"
#include "srf_viz/tui/component.hpp"
#include "srf_viz/tui/style.hpp"

namespace srf_viz::tui {

class State : public Component {
 public:
  [[nodiscard]] virtual std::string text() const = 0;
  [[nodiscard]] virtual core::Tone tone() const { return core::Tone::Normal; }
  // 개요 요약에 놓일 줄 (칸보다 넓다 — 막대 · 물결로 보일 값이 있으면 바꾼다). 빈 글이면 없다
  [[nodiscard]] virtual Lines summary() const {
    if (std::string label = text(); !label.empty()) return {{std::move(label), tone()}};
    return {};
  }
  // 칸 하나 (고른 칸은 반전)
  [[nodiscard]] ftxui::Element render(const RenderContext& context) override;
};

}  // namespace srf_viz::tui
