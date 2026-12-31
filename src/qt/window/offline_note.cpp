#include "window/offline_note.hpp"

#include <QEvent>

#include <algorithm>

#include "srf_viz/qt/translator.hpp"

namespace srf_viz::qt {

OfflineNote::OfflineNote(QWidget* over) : QLabel(over) {
  setObjectName("offlineOverlay");
  setAlignment(Qt::AlignCenter);
  setStyleSheet("background: rgba(13,16,22,225); border: 1px solid #e6a15a; border-radius: 6px; padding: 14px 22px; color: #f2d2b0;");
  hide();
  over->installEventFilter(this);
  on_language(this, [this] {
    setText("<b>" + QObject::tr("srf-viz.common.robot_not_connected") + "</b><br>" + QObject::tr("srf-viz.common.the_last_data_was_cleared"));
    place();
  });
}

void OfflineNote::show_offline(bool offline) {
  setVisible(offline);
  if (!offline) return;
  place();
  raise();
}

bool OfflineNote::eventFilter(QObject* watched, QEvent* event) {
  if (event->type() == QEvent::Resize) place();
  return QLabel::eventFilter(watched, event);
}

void OfflineNote::place() {
  if (isHidden()) return;
  constexpr int kBeside = 24;  // web .offline-overlay padding
  setWordWrap(false);
  const int wide = std::min(sizeHint().width(), parentWidget()->width() - 2 * kBeside);  // no wider than its longest line
  setWordWrap(true);
  resize(wide, heightForWidth(wide));
  move((parentWidget()->width() - width()) / 2, (parentWidget()->height() - height()) / 2);
}

}  // namespace srf_viz::qt
