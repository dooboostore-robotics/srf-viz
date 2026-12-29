#include "flow_layout.hpp"

#include <QWidget>

#include <algorithm>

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

int FlowLayout::arrange(const QRect& rect, bool apply) const {
  const QMargins m = contentsMargins();
  const QRect area = rect.adjusted(m.left(), m.top(), -m.right(), -m.bottom());
  int x = area.x();
  int y = area.y();
  int line = 0;
  for (auto* item : items_) {
    if (item->widget() != nullptr && item->widget()->isHidden()) continue;
    const QSize size = item->sizeHint();
    if (x + size.width() > area.right() + 1 && line > 0) {
      x = area.x();
      y += line + spacing();
      line = 0;
    }
    if (apply) item->setGeometry(QRect(QPoint(x, y), size));
    x += size.width() + spacing();
    line = std::max(line, size.height());
  }
  return y + line - rect.y() + m.bottom();
}

}  // namespace srf_viz::qt
