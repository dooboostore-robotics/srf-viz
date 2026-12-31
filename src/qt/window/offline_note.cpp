#include "window/offline_note.hpp"

#include "srf_viz/qt/translator.hpp"

namespace srf_viz::qt {

OfflineNote::OfflineNote(QWidget* over) : QLabel(over) {
  on_language(this, [this] { setText("<b>" + QObject::tr("srf-viz.common.robot_not_connected") + "</b><br>" + QObject::tr("srf-viz.common.the_last_data_was_cleared")); });
  setObjectName("offlineOverlay");
  setAlignment(Qt::AlignCenter);
  setStyleSheet("background: rgba(13,16,22,225); border: 1px solid #e6a15a; border-radius: 6px; padding: 14px 22px; color: #f2d2b0;");
  hide();
}

void OfflineNote::show_offline(bool offline) {
  setVisible(offline);
  if (!offline) return;
  adjustSize();
  move((parentWidget()->width() - width()) / 2, (parentWidget()->height() - height()) / 2);
  raise();
}

}  // namespace srf_viz::qt
