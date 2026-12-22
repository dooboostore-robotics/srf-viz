#pragma once
// core::Figure 를 터미널 칸으로 그리는 하나뿐인 곳, 그리고 그림이 있는 줄 (core::Line) 의 칸 맞춤: 라벨 │ 그림 │ 값 │ 덧글.
//   모든 화면 (가운데 글 · 왼쪽 칸 · 창) 이 이것을 쓴다 — 플러그인은 Line 에 값만 넣는다.
#include <chrono>

#include "srf_viz/tui/style.hpp"

namespace srf_viz::tui {

using FigureClock = std::chrono::steady_clock;

// 그림 하나를 width 칸으로 (뜻마다 나눈 조각들 — 이으면 꼭 width 칸, 등불은 더 짧을 수 있다)
[[nodiscard]] Lines figure_spans(const core::Figure& figure, int width, core::Tone tone = core::Tone::Normal,
                                 FigureClock::time_point now = FigureClock::now());
[[nodiscard]] ftxui::Element render_figure(const core::Figure& figure, int width, core::Tone tone = core::Tone::Normal);

// 한 화면의 줄들이 같이 쓰는 칸 (라벨 · 값의 가장 넓은 폭). 그림도 값도 없는 줄은 글 그대로
class LineColumns {
 public:
  static constexpr int kMinFigure = 6;   // 이보다 좁으면 그림을 뺀다
  static constexpr int kMaxFigure = 40;
  static constexpr int kSideFigure = 8;

  // side = 왼쪽 칸처럼 좁은 목록 (이름을 자르지 않는 것이 먼저다)
  explicit LineColumns(const Lines& lines, bool side = false);
  [[nodiscard]] ftxui::Element render(const Line& line, int width) const;

 private:
  bool side_;
  int label_ = 0;
  int value_ = 0;  // 그림이 있는 줄만
  int note_ = 0;
};

}  // namespace srf_viz::tui
