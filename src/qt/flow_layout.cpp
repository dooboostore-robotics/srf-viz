#include "flow_layout.hpp"

#include <QWidget>

#include <algorithm>
#include <utility>
#include <vector>

namespace srf_viz::qt {

FlowLayout::FlowLayout(QWidget* parent) : QLayout(parent) {
  setContentsMargins(6, 6, 6, 4);
  setSpacing(4);
}

FlowLayout::~FlowLayout() {
  while (QLayoutItem* item = takeAt(0)) delete item;
}

void FlowLayout::setGeometry(const QRect& rect) {
  QLayout::setGeometry(rect);
  arrange(rect, true);
}

QSize FlowLayout::minimumSize() const {
  QSize size;
  for (auto* item : items_) size = size.expandedTo(item->minimumSize());
  const QMargins m = contentsMargins();
  return size + QSize(m.left() + m.right(), m.top() + m.bottom());
}

int FlowLayout::line_width() const {
  const QMargins m = contentsMargins();
  int width = m.left() + m.right();
  int shown = 0;
  for (auto* item : items_) {
    if (item->widget() != nullptr && item->widget()->isHidden()) continue;
    width += item->sizeHint().width() + (shown++ > 0 ? spacing() : 0);
  }
  return width;
}

int FlowLayout::arrange(const QRect& rect, bool apply) const {
  const QMargins m = contentsMargins();
  const QRect area = rect.adjusted(m.left(), m.top(), -m.right(), -m.bottom());
  int x = area.x();
  int y = area.y();
  int line = 0;
  std::vector<std::pair<QLayoutItem*, QRect>> placed;  // the items of this line: each stands at its middle
  const auto end_line = [&] {
    for (const auto& [item, at] : placed)
      if (apply) item->setGeometry(at.translated(0, (line - at.height()) / 2));
    placed.clear();
  };
  for (auto* item : items_) {
    if (item->widget() != nullptr && item->widget()->isHidden()) continue;
    const QSize size = item->sizeHint();
    if (x + size.width() > area.right() + 1 && line > 0) {
      end_line();
      x = area.x();
      y += line + spacing();
      line = 0;
    }
    placed.emplace_back(item, QRect(QPoint(x, y), size));
    x += size.width() + spacing();
    line = std::max(line, size.height());
  }
  end_line();
  return y + line - rect.y() + m.bottom();
}

}  // namespace srf_viz::qt
