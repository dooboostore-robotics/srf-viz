#include "srf_viz/tui/views/text_view.hpp"

#include <algorithm>

#include "srf_viz/tui/views/figure_view.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::tui {

using namespace ftxui;

bool TextView::on_key(const core::Key& key) {
  if (!overflow_) return false;
  if (key == "up") scroll_ -= 1;
  else if (key == "down") scroll_ += 1;
  else if (key == "pgup") scroll_ -= page_;
  else if (key == "pgdn") scroll_ += page_;
  else if (key == "home") scroll_ = 0;
  else if (key == "end") scroll_ = max_scroll_;
  else return false;
  scroll_ = std::clamp(scroll_, 0, max_scroll_);
  return true;
}

Element TextView::render(const RenderContext& context) {
  constexpr int kRoomForGraphs = 24;  // 이보다 낮으면 그래프 줄을 뺀다: 글 · 숫자의 자리를 뺏지 않는다 (값은 Wave 줄에 있다)
  Lines lines = source_ ? source_() : Lines{};
  if (context.height < kRoomForGraphs) std::erase_if(lines, [](const Line& line) { return std::holds_alternative<core::Graph>(line.figure); });
  const LineColumns columns(lines);
  const int height = std::max(1, context.height);
  page_ = std::max(1, height - 1);
  overflow_ = static_cast<int>(lines.size()) > height;
  max_scroll_ = overflow_ ? static_cast<int>(lines.size()) - height + 1 : 0;  // 마지막 줄 = "↓ 더 있음" 자리
  scroll_ = std::clamp(scroll_, 0, max_scroll_);
  Elements rows;
  const int shown = overflow_ ? height - 1 : height;
  for (int i = scroll_; i < static_cast<int>(lines.size()) && static_cast<int>(rows.size()) < shown; ++i) {
    rows.push_back(columns.render(lines[static_cast<std::size_t>(i)], context.width));
  }
  if (overflow_) {
    const int below = static_cast<int>(lines.size()) - scroll_ - shown;
    rows.push_back(text(below > 0 ? "  ↓ " + i18n::text("srf-viz.text.lines_below_tab_here_then", below) : std::string("  ― ") + tr("srf-viz.text.end") + " ―") | dim);
  }
  return vbox(std::move(rows));
}

}  // namespace srf_viz::tui
