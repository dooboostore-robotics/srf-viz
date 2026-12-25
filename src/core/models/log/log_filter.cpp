#include "srf_viz/core/models/log/log_filter.hpp"
#include "srf_viz/core/i18n.hpp"

#include <array>

namespace srf_viz::core {

namespace {
constexpr std::array<LogFilter::Choice, 4> kChoices = {{
    {"d", LogFilter::Level::All, i18n::tr_later("srf-viz.log_filter.all_levels")},
    {"i", LogFilter::Level::Info, i18n::tr_later("srf-viz.log_filter.info_and_above")},
    {"w", LogFilter::Level::Warn, i18n::tr_later("srf-viz.log_filter.warn_and_above")},
    {"e", LogFilter::Level::Error, i18n::tr_later("srf-viz.log_filter.error_and_above")},
}};
}  // namespace

std::span<const LogFilter::Choice> LogFilter::choices() { return kChoices; }

std::optional<LogFilter::Level> LogFilter::from_key(std::string_view key) {
  for (const auto& choice : kChoices) {
    if (key == choice.key) return choice.level;
  }
  return std::nullopt;
}

std::string_view LogFilter::label(Level level) {
  for (const auto& choice : kChoices) {
    if (choice.level == level) return tr(choice.label);
  }
  return {};
}

bool LogFilter::accepts(const LogEntry& entry, const std::string& robot) const {
  if (entry.log.level < static_cast<int>(level_)) return false;
  return robot.empty() || entry.origin == robot;
}

}  // namespace srf_viz::core
