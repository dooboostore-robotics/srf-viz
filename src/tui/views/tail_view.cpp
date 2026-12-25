#include "srf_viz/tui/views/tail_view.hpp"
#include "srf_viz/core/i18n.hpp"

#include <algorithm>

namespace srf_viz::tui {

using namespace ftxui;

int TailView::bottom_top() const { return std::max(0, lines_ - (rows_ - 1)); }

bool TailView::on_key(const core::Key& key) {
  if (!overflow_) return false;
  const int page = std::max(1, rows_ - 2);
  int top = top_;
  if (key == "up") top -= 1;
  else if (key == "down") top += 1;
  else if (key == "pgup") top -= page;
  else if (key == "pgdn") top += page;
  else if (key == "home") top = 0;
  else if (key == "end") top = bottom_top();
  else return false;
  top_ = std::clamp(top, 0, bottom_top());
  follow_ = top_ >= bottom_top();  // 맨 아래에 닿으면 다시 따라간다
  return true;
}

Element TailView::render(const RenderContext& context) {
  const Lines lines = source_ ? source_() : Lines{};
  lines_ = static_cast<int>(lines.size());
  rows_ = std::max(1, context.height);
  overflow_ = lines_ > rows_;
  if (!overflow_) follow_ = true;
  // 따라가는 동안은 화면 전부, 멈춘 동안은 마지막 줄이 안내
  const int shown = follow_ ? rows_ : rows_ - 1;
  top_ = follow_ ? std::max(0, lines_ - rows_) : std::clamp(top_, 0, bottom_top());
  Elements rows;
  for (int i = top_; i < lines_ && static_cast<int>(rows.size()) < shown; ++i) rows.push_back(render_line(lines[static_cast<std::size_t>(i)]));
  if (!follow_) {
    const int below = lines_ - top_ - shown;
    rows.push_back(text("  ⏸ " + i18n::text("paused · %d lines below · End follow the end", std::max(0, below))) | dim);
  }
  return vbox(std::move(rows));
}

}  // namespace srf_viz::tui
