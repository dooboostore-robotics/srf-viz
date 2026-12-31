#include "window/panel_route.hpp"

#include <QDockWidget>
#include <QVariant>

namespace srf_viz::qt {

PanelRoute::PanelRoute(const QDockWidget& dock, QWidget* parent)
    : QLabel(parent), route_(dock.property("srfRoute").isValid() ? dock.property("srfRoute").toString() : "reference"), note_(dock.property("srfRouteNote").toString()) {
  setObjectName("panelRoute");
  setContentsMargins(10, 8, 10, 2);
  setWordWrap(true);  // 긴 로봇 이름이 패널을 오른쪽 폭보다 넓혀 단추가 잘리지 않게
  hide();
}

void PanelRoute::show_apps(const QString& reference, const QString& targets, bool any) {
  setText("→ " + (route_ == "targets" ? targets : reference) + (note_.isEmpty() ? QString() : " · " + QObject::tr(note_.toUtf8())));
  setVisible(any && route_ != "none");
}

}  // namespace srf_viz::qt
