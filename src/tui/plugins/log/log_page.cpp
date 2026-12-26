#include "tui/plugins/log/log_page.hpp"

#include <cstdio>
#include <filesystem>

#include "srf_viz/core/models/log/log_model.hpp"
#include "srf_viz/core/robots.hpp"
#include "srf_viz/tui/menus/action_item.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::features {

namespace {
core::Tone level_tone(int level) {
  if (level >= core::LogFilter::kError) return core::Tone::Error;
  if (level >= core::LogFilter::kWarn) return core::Tone::Warn;
  return level >= 20 ? core::Tone::Normal : core::Tone::Dim;
}

const char* level_name(int level) {
  if (level >= 50) return "FATAL";
  if (level >= 40) return "ERROR";
  if (level >= 30) return "WARN";
  if (level >= 20) return "INFO";
  return "DEBUG";
}
}  // namespace

LogPage::LogPage(core::LogModel& model, core::Robots& robots)
    : Page(i18n::tr_later("srf-viz.log.log")), model_(model), robots_(robots), view_([this] { return lines(); }) {
  for (const auto& choice : core::LogFilter::choices()) {
    const auto level = choice.level;
    add<tui::ActionItem>(choice.key, [this, level, label = choice.label] { return std::string(model_.filter().level() == level ? "● " : "○ ") + tr(label); },
                         [this, level] { model_.filter().set_level(level); });
  }
}

std::string LogPage::title() const {
  const std::string focus = robots_.focus();
  return std::string(tr("srf-viz.log.log")) + " (" + std::string(core::LogFilter::label(model_.filter().level())) + " · " + (focus.empty() ? tr("srf-viz.log.all_robots") : robots_.label(focus)) + ")";
}

void LogPage::on_enter() { model_.mark_seen(); }

void LogPage::tick() { model_.mark_seen(); }

tui::Lines LogPage::lines() const {
  const auto entries = model_.visible();
  if (entries.empty()) {
    return {{model_.buffer().entries().empty() ? tr("srf-viz.log.no_logs_yet_rosout") : tr("srf-viz.log.nothing_passes_the_filter_d"), core::Tone::Dim}};
  }
  tui::Lines out;
  out.reserve(entries.size());
  for (const core::LogEntry* entry : entries) {
    const auto& log = entry->log;
    char head[48];
    std::snprintf(head, sizeof(head), "%.3f %-5s ", log.stamp, level_name(log.level));
    std::string row = std::string(head) + "[" + robots_.label(entry->origin) + "] " + log.name + ": " + log.msg;
    if (!log.file.empty()) row += "  " + std::filesystem::path(log.file).filename().string() + ":" + std::to_string(log.line);
    out.push_back({std::move(row), level_tone(log.level)});
  }
  return out;
}

}  // namespace srf_viz::features
