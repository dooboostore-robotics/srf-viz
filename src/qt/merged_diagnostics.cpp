#include "merged_diagnostics.hpp"

#include <algorithm>
#include <string>
#include <utility>

#include "srf_engine/qos.hpp"

namespace srf_viz::qt {

MergedDiagnostics::MergedDiagnostics(core::Store& store)
    : arrives_(store.topic<srf_engine::msgs::DiagnosticArray>("diagnostics", srf_engine::QOS_DIAGNOSTICS)
                   .tap([this](const std::string&, const std::shared_ptr<const srf_engine::msgs::DiagnosticArray>& message) { add(*message); })) {}

std::shared_ptr<const srf_engine::msgs::DiagnosticArray> MergedDiagnostics::latest() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return merged_;
}

void MergedDiagnostics::add(const srf_engine::msgs::DiagnosticArray& message) {
  std::lock_guard<std::mutex> lock(mutex_);
  auto merged = merged_ ? std::make_shared<srf_engine::msgs::DiagnosticArray>(*merged_) : std::make_shared<srf_engine::msgs::DiagnosticArray>();
  merged->header = message.header;
  for (const auto& status : message.status) {
    const auto known = std::find_if(merged->status.begin(), merged->status.end(), [&](const auto& it) { return it.name == status.name; });
    if (known == merged->status.end()) merged->status.push_back(status);
    else *known = status;
  }
  merged_ = std::move(merged);
}

}  // namespace srf_viz::qt
