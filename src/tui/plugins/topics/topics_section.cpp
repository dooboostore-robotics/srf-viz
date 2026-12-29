#include "tui/plugins/topics/topics_section.hpp"

#include <cstdio>
#include <utility>

#include "srf_viz/core/params.hpp"
#include "srf_viz/tui/window.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::features {

namespace {
std::string rate(double hz) {
  char text[32];
  std::snprintf(text, sizeof(text), hz >= 10.0 ? "%.0fHz" : "%.1fHz", hz);
  return text;
}
}  // namespace

std::vector<TopicsSection::Row> TopicsSection::layout() const {
  std::vector<Row> out;
  std::string app;
  for (const auto& entry : model_->catalog().entries()) {
    if (entry.app != app) out.push_back({app = entry.app, ""});
    if (!folds_.folded(app)) out.push_back({app, entry.name});
  }
  return out;
}

tui::Lines TopicsSection::rows() {
  tui::Lines out;
  for (const auto& [app, topic] : layout()) {
    if (topic.empty()) {
      out.push_back({std::string(folds_.marker(app)) + " " + apps_.label(app), core::Tone::Normal, true});
      continue;
    }
    tui::Line line{.text = std::string(model_->subscribed(topic) ? "● " : "○ ") + topic, .tone = core::Tone::Dim};
    if (const auto& trail = model_->trail(topic, app); !trail.empty()) {
      line.tone = core::Tone::Normal;
      line.figure = core::Wave{trail};
      line.value = rate(trail.back());
    }
    out.push_back(std::move(line));
  }
  if (out.empty()) out.push_back({tr("srf-viz.common.no_topics"), core::Tone::Dim});
  return out;
}

void TopicsSection::activate(std::size_t row) {
  const auto rows = layout();
  if (row >= rows.size()) return;
  if (rows[row].topic.empty()) return folds_.toggle(rows[row].app);
  window_.home();  // 오른쪽에 쌓인 화면 위가 아니라 새로 (b · m 으로 개요)
  window_.navigate("topics", core::Params().set("name", rows[row].topic));
}

void TopicsSection::tick() {
  // 모델은 만들 때 (플러그인 설치 = 아직 아무것도 안 낸 때) 한 번 봤다 — 첫 tick 에 바로 다시 봐서 kPeriod 를 기다리지 않게
  if (std::exchange(first_tick_, false)) model_->catalog().refresh();
  model_->tick();
}

bool TopicsSection::toggle(std::size_t row) {
  const auto rows = layout();
  if (row >= rows.size()) return false;
  if (rows[row].topic.empty()) folds_.toggle(rows[row].app);
  else model_->toggle_subscribed(rows[row].topic);
  return true;
}

}  // namespace srf_viz::features
