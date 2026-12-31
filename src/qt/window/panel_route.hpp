#pragma once
#include <QLabel>

class QDockWidget;

namespace srf_viz::qt {

// 패널의 첫 줄 "→ ★ robot1 +1" (웹 <srf-viz-panel-route>): 그 패널의 명령이 누구에게 가는가. 패널이 App 을 따로 고르지 않는다.
//   dock 의 속성: srfRoute = "reference" (없으면 이것) · "targets" (대상 모두) · "none" (줄이 없다), srfRouteNote = 뒤에 붙일 말의 키
class PanelRoute final : public QLabel {
  Q_OBJECT
 public:
  PanelRoute(const QDockWidget& dock, QWidget* parent);
  void show_apps(const QString& reference, const QString& targets, bool any);  // any: 붙은 App 이 있다

 private:
  QString route_;
  QString note_;
};

}  // namespace srf_viz::qt
