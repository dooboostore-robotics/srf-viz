#pragma once
#include <QPushButton>
#include <QTimer>

#include <functional>

#include "srf_viz/core/models/e_stop/e_stop_model.hpp"

namespace srf_viz::qt {

// E-STOP · E-PAUSE 단추 (웹 components/EStop.ts 와 같다). 줄의 것은 토글이다: 칠해짐 = 걸림. 누르면 걸려 있어도 언제나 멈춤이고, 걸린 것을 1 초 누르고 있어야 풀린다:
//   걸린 줄 모르고 급하게 누른 것이 팔에 토크를 돌려주지 않게
class StopButton final : public QPushButton {
  Q_OBJECT
 public:
  using EStop = core::EStopModel::EStop;
  static constexpr int kHoldMs = 1000, kTickMs = 30;

  StopButton(EStop level, QWidget* parent);
  std::function<void(const core::EStopModel::Cell&)> on_hold;
  void show_cell(const core::EStopModel::Cell& cell);

 protected:
  void mousePressEvent(QMouseEvent* event) override;
  void mouseReleaseEvent(QMouseEvent* event) override;
  void paintEvent(QPaintEvent* event) override;

 private:
  [[nodiscard]] bool lit(const core::EStopModel::Cell& cell) const { return cell.on == (pause_ ? EStop::HoldTorque : EStop::ReleaseTorque); }
  void draw_icon();

  const bool pause_;
  bool held_ = false, icon_enabled_ = true;
  core::EStopModel::Cell cell_, held_cell_;
  int ticks_ = 0;
  QTimer tick_;
};

}  // namespace srf_viz::qt
