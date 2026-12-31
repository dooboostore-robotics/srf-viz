#pragma once
#include <QLabel>

namespace srf_viz::qt {

// "로봇이 붙어 있지 않다": 보기들 한가운데에 (웹 offline-overlay). 좁으면 줄을 바꾼다
class OfflineNote final : public QLabel {
  Q_OBJECT
 public:
  explicit OfflineNote(QWidget* over);
  void show_offline(bool offline);

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override;  // 보기들의 크기가 바뀌면 다시 가운데로

 private:
  void place();
};

}  // namespace srf_viz::qt
