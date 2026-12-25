#include "srf_viz/core/presentation/window/pane_layout.hpp"

#include <algorithm>

namespace srf_viz::core {

PaneLayout PaneLayout::compute(int width, bool left_open, bool right_open, WindowFocus focus) {
  PaneLayout l;
  const bool right = focus == WindowFocus::Right || focus == WindowFocus::Tabs;
  if (width < kTiny) {
    l.left = left_open && focus == WindowFocus::Left;
    l.right = right_open && right;
    l.main = !l.left && !l.right;
  } else if (width < kNarrow) {
    l.left = left_open && focus == WindowFocus::Left;
    l.right = right_open && !l.left;
  } else {
    l.left = left_open;
    l.right = right_open;
  }
  if (!l.main) {  // 칸 하나가 화면 전체
    (l.left ? l.left_width : l.right_width) = width;
    return l;
  }
  if (l.left) l.left_width = std::clamp(width / 5, 24, 34);
  if (l.right) l.right_width = std::clamp(width * 3 / 10, 30, 50);
  const int separators = (l.left ? 1 : 0) + (l.right ? 1 : 0);
  l.main_width = std::max(10, width - l.left_width - l.right_width - separators);
  return l;
}

}  // namespace srf_viz::core
