#pragma once

#include <memory>

#include "srf_viz/core/dispatcher.hpp"

class QObject;

namespace srf_viz::qt {

// Work for the screen thread, over the event loop of Qt. Made in the screen thread; what still waits when it goes is dropped
class QtDispatcher final : public core::Dispatcher {
 public:
  QtDispatcher();
  ~QtDispatcher() override;

  void post(std::function<void()> fn) override;

 private:
  std::unique_ptr<QObject> screen_;
};

}  // namespace srf_viz::qt
