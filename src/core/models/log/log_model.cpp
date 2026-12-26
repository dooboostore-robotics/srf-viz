#include "srf_viz/core/models/log/log_model.hpp"

#include <utility>

#include "srf_engine/log/log.hpp"
#include "srf_viz/core/robots.hpp"
#include "srf_viz/core/store.hpp"

namespace srf_viz::core {

LogModel::LogModel(Store& store, std::size_t capacity)
    : apps_(store.robots()),
      buffer_(capacity),
      inbox_(store.topic<srf_engine::msgs::Log>(srf_engine::ROSOUT_TOPIC_NAME), capacity),
      arrived_(inbox_.slot().changed.connect([this] { flush(); })) {}

void LogModel::flush() {
  const auto letters = inbox_.drain();
  for (const auto& letter : letters) {
    LogEntry entry{*letter.message, letter.origin};
    if (entry.log.level >= LogFilter::kError) ++unseen_[entry.origin].errors;
    else if (entry.log.level >= LogFilter::kWarn) ++unseen_[entry.origin].warnings;
    buffer_.push(std::move(entry));
  }
  if (!letters.empty()) changed.emit();
}

std::vector<const LogEntry*> LogModel::visible() const {
  const std::string focus = apps_.focus();
  std::vector<const LogEntry*> out;
  for (const auto& entry : buffer_.entries()) {
    if (filter_.accepts(entry, focus)) out.push_back(&entry);
  }
  return out;
}

LogModel::Tally LogModel::unseen_total() const {
  Tally total;
  for (const auto& [app, tally] : unseen_) {
    total.warnings += tally.warnings;
    total.errors += tally.errors;
  }
  return total;
}

void LogModel::mark_seen() {
  if (unseen_.empty()) return;
  unseen_.clear();
  changed.emit();
}

}  // namespace srf_viz::core
