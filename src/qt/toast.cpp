#include "toast.hpp"

#include <QTimer>

#include <algorithm>

namespace srf_viz::qt {

Toast::Toast(QWidget* parent) : QLabel(parent) {
  setObjectName("toast");
  setWordWrap(true);
  setAttribute(Qt::WA_TransparentForMouseEvents);
  hide();
  gone_ = new QTimer(this);
  gone_->setSingleShot(true);
  connect(gone_, &QTimer::timeout, this, &QWidget::hide);
}

void Toast::show_text(const QString& text) {
  if (text.isEmpty()) return;
  setText(text);
  setFixedWidth(std::min(420, fontMetrics().horizontalAdvance(text) + 30));
  adjustSize();
  move(parentWidget()->width() - width() - 16, parentWidget()->height() - height() - 16);
  show();
  raise();
  gone_->start(4000);
}

}  // namespace srf_viz::qt
