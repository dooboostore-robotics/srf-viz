#pragma once
// TUI 의 색 · 글 모양. 뜻 (core::Tone) → FTXUI 꾸밈.
#include <ftxui/dom/elements.hpp>

#include "srf_viz/core/map/geometry.hpp"
#include "srf_viz/core/presentation/line.hpp"
#include "srf_viz/core/tone.hpp"

namespace srf_viz::tui {

// 글 한 줄 (가운데 글 화면 · 결과창) — core 모델이 내는 값 그대로
using Line = core::Line;
using Lines = core::Lines;

[[nodiscard]] ftxui::Color tone_color(core::Tone tone);
[[nodiscard]] ftxui::Decorator tone_style(core::Tone tone);
[[nodiscard]] ftxui::Element render_line(const Line& line);
[[nodiscard]] ftxui::Color to_color(const core::Color& c);

}  // namespace srf_viz::tui
