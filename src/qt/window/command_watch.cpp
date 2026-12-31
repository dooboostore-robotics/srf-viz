#include "command_watch.hpp"

#include <QApplication>
#include <QEvent>
#include <QTabBar>

#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt {

CommandWatch::CommandWatch(VizModel& model, const QWidget& views, const QWidget& panels, QObject* parent) : QObject(parent), model_(model), views_(views), panels_(panels) {
  qApp->installEventFilter(this);
}

bool CommandWatch::inside(const QWidget& widget) const {
  for (const QWidget* at = &widget; at != nullptr; at = at->parentWidget())
    if (at == &views_ || at == &panels_) return true;
  return false;
}

bool CommandWatch::eventFilter(QObject* watched, QEvent* event) {
  const auto type = event->type();
  // the release too: an App can come between the two, and most commands go out with the release
  const bool key = type == QEvent::KeyPress || type == QEvent::KeyRelease;
  if (key || type == QEvent::MouseButtonPress || type == QEvent::MouseButtonRelease || type == QEvent::MouseButtonDblClick || type == QEvent::Wheel) {  // the wheel turns sliders
    const auto* widget = qobject_cast<QWidget*>(watched);
    // a key: wherever the focus is in the window, panels hear their keys everywhere
    if (widget != nullptr && ((key && widget->window() == views_.window()) || (qobject_cast<const QTabBar*>(widget) == nullptr && inside(*widget)))) model_.commanded();
  }
  return QObject::eventFilter(watched, event);
}

}  // namespace srf_viz::qt
