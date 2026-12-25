#pragma once
// 구멍 채우기 고르기 창: 없음 · 작은 구멍만 (지름을 묻는다) · 전부 — 규칙은 core/fill_choice.hpp (web · Qt 의 칸과 같다)
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "srf_viz/core/fill_choice.hpp"
#include "srf_viz/core/ui_spec.hpp"
#include "srf_viz/tui/ui.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::tui {

inline void ask_fill(Ui& ui, const std::string& title, const core::FillChoice& fill, std::function<void(std::string)> pick) {
  const auto choices = fill.choices();
  std::vector<std::string> labels;
  std::size_t now = 0;
  for (std::size_t i = 0; i < choices.size(); ++i) {
    labels.push_back(choices[i].second);
    if (choices[i].first == core::FillChoice::key(fill.value)) now = i;
  }
  ui.select(title, labels, [&ui, title, choices, diameter = fill.diameter(), pick = std::move(pick)](std::optional<std::size_t> picked) {
    if (!picked) return;
    if (choices[*picked].first != "small") return pick(choices[*picked].first);
    core::InputSpec spec;
    spec.title = title;
    spec.body = {tr("Fills only holes up to this diameter.")};
    spec.prompt = tr("Diameter (m)");
    spec.initial = diameter;
    spec.validate = [](const std::string& text) {
      std::string error;
      (void)core::fill_diameter(text, error);
      return error;
    };
    ui.input(spec, [pick](std::optional<std::string> text) {
      std::string error;
      if (const auto value = text ? core::fill_diameter(*text, error) : std::nullopt) pick(*value);
    });
  }, now);
}

// 값의 짧은 글 (칸이 좁다): "0.3 m 까지" · "없음" · "전부"
inline std::string fill_label(const std::string& value) {
  return core::FillChoice::key(value) == "small" ? i18n::text("up to %s m", value.c_str()) : value == "none" ? tr("None") : value == "full" ? tr("All of it") : value;
}

}  // namespace srf_viz::tui
