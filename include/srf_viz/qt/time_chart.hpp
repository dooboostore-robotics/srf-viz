#pragma once
// 시간 축 하나를 같이 쓰는 선 그래프 여러 칸 (계산은 core/time_chart.hpp, 웹은 artifacts/web/src/plugin-parts/time_chart.ts — 같은 모습).
//   auto chart = std::make_shared<core::TimeChart>();            // 구독 콜백이 붙잡고 push 한다 (어느 스레드에서나)
//   const auto cell = chart->add_cell({.title = "가속도", .unit = "m/s²", .lines = core::axis_lines()});
//   auto* view = new TimeChartView(chart, tab);  toolbar->addWidget(view->controls());
//   chart->push(cell, imu.header.stamp, {x, y, z}, TimeChartView::now());
// 보이지 않는 동안에는 그리지 않는다. 마우스를 대거나 (멈춘 뒤에도) ← → 로 그 자리의 값을 읽는다.
#include <QString>
#include <QWidget>

#include <memory>
#include <optional>

#include "srf_viz/core/time_chart.hpp"

class QPushButton;
class QTimer;

namespace srf_viz::qt {

class TimeChartView final : public QWidget {
 public:
  explicit TimeChartView(std::shared_ptr<core::TimeChart> chart, QWidget* parent = nullptr);

  [[nodiscard]] static double now();                       // s, push 의 wall
  [[nodiscard]] QWidget* controls() { return controls_; }  // 10 · 30 · 60 초 · 멈춤 — 탭의 도구 줄에 넣는다
  void set_notice(const QString& text);                    // 그래프 가운데의 글 (왜 값이 없는지). 비면 없앤다

 protected:
  void paintEvent(QPaintEvent* event) override;
  void showEvent(QShowEvent* event) override;
  void hideEvent(QHideEvent* event) override;
  void mouseMoveEvent(QMouseEvent* event) override;
  void leaveEvent(QEvent* event) override;
  void keyPressEvent(QKeyEvent* event) override;

 private:
  void set_cursor(std::optional<double> cursor);

  std::shared_ptr<core::TimeChart> chart_;
  QWidget* controls_ = nullptr;
  QPushButton* pause_ = nullptr;
  QTimer* timer_ = nullptr;
  std::optional<double> cursor_;  // 0 … 1
  QString notice_;
};

}  // namespace srf_viz::qt
