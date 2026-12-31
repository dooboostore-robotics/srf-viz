#pragma once
#include <QLabel>

namespace srf_viz::qt {

// "로봇이 붙어 있지 않다": 보기들 한가운데에 (웹 offline-overlay)
class OfflineNote final : public QLabel {
  Q_OBJECT
 public:
  explicit OfflineNote(QWidget* over);
  void show_offline(bool offline);
};

}  // namespace srf_viz::qt
