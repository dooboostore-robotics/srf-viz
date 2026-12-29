#include "srf_viz/qt/app_scope.hpp"

#include <utility>

namespace srf_viz::qt {

namespace {
thread_local const AppScope* innermost = nullptr;
}

AppScope::AppScope(std::string app) : app_(std::move(app)), before_(innermost) { innermost = this; }
AppScope::~AppScope() { innermost = before_; }

const std::string* AppScope::app() { return innermost == nullptr ? nullptr : &innermost->app_; }

}  // namespace srf_viz::qt
