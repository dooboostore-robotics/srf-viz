#pragma once

#include <memory>
#include <mutex>

#include "srf_engine/msgs.hpp"
#include "srf_viz/core/connection.hpp"
#include "srf_viz/core/store.hpp"

namespace srf_viz::qt {

// The last status of every name: each node publishes diagnostics of its own (as the diagnostic_aggregator of ROS 2 puts them together)
class MergedDiagnostics {
 public:
  explicit MergedDiagnostics(core::Store& store);

  [[nodiscard]] std::shared_ptr<const srf_engine::msgs::DiagnosticArray> latest() const;  // another object after each message. nullptr = none came

 private:
  void add(const srf_engine::msgs::DiagnosticArray& message);

  mutable std::mutex mutex_;
  std::shared_ptr<const srf_engine::msgs::DiagnosticArray> merged_;  // mutex_
  core::Connection arrives_;                                         // last: it goes first
};

}  // namespace srf_viz::qt
