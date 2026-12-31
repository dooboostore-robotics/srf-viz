#pragma once
#include <QWidget>

#include <vector>

class QButtonGroup;
class QDockWidget;
class QTabWidget;

namespace srf_viz::qt {

class PanelRoute;
class VizModel;

// 오른쪽 (웹 <srf-viz-control-panel>): 플러그인의 패널을 하나씩 보인다. 고르는 단추는 여러 줄로 흐른다 (모두 보인다)
class ControlPanel final : public QWidget {
  Q_OBJECT
 public:
  explicit ControlPanel(QWidget* parent);
  // dock 의 내용을 옮겨 와 보인다. dock 은 빈 껍데기로 남는다. dock 의 속성 srfTab: 단추의 짧은 이름 (웹에서는 플러그인의 이름), srfRoute · srfRouteNote: PanelRoute
  void add_panel(const QDockWidget& dock);
  void show_first();
  void show_routes(const VizModel& model);  // 패널마다 첫 줄에: 명령이 누구에게 가는가

 private:
  QWidget* line_ = nullptr;  // 단추들
  QButtonGroup* buttons_ = nullptr;
  QTabWidget* panels_ = nullptr;
  std::vector<PanelRoute*> routes_;
};

}  // namespace srf_viz::qt
