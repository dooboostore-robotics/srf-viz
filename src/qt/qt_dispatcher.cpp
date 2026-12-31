#include "qt_dispatcher.hpp"

#include <QMetaObject>
#include <QObject>

#include <utility>

namespace srf_viz::qt {

QtDispatcher::QtDispatcher() : screen_(std::make_unique<QObject>()) {}

QtDispatcher::~QtDispatcher() = default;

void QtDispatcher::post(std::function<void()> fn) { QMetaObject::invokeMethod(screen_.get(), std::move(fn), Qt::QueuedConnection); }

}  // namespace srf_viz::qt
