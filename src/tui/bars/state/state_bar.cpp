#include "srf_viz/tui/bars/state/state_bar.hpp"

#include <ftxui/dom/flexbox_config.hpp>
#include <ftxui/screen/string.hpp>

#include <algorithm>

namespace srf_viz::tui {

using namespace ftxui;

void StateBar::add(std::size_t row, std::unique_ptr<State> state) {
  if (rows_.size() <= row) rows_.resize(row + 1);
  rows_[row].push_back(std::move(state));
}

std::vector<State*> StateBar::focusable_states() const {
  std::vector<State*> out;
  for (const auto& row : rows_) {
    for (const auto& state : row) {
      if (state->focusable() && !state->text().empty()) out.push_back(state.get());
    }
  }
  return out;
}

bool StateBar::focusable() const { return !focusable_states().empty(); }

bool StateBar::on_key(const core::Key& key) {
  const auto states = focusable_states();
  if (states.empty()) return false;
  if (key == "left" || key == "right") {
    selected_ = (selected_ + (key == "left" ? states.size() - 1 : 1)) % states.size();
    return true;
  }
  if (key == "enter") {
    activate();
    return true;
  }
  return false;
}

void StateBar::activate() {
  const auto states = focusable_states();
  if (!states.empty()) states[selected_ % states.size()]->activate();
}

Element StateBar::render(const RenderContext& context) {
  const auto states = focusable_states();
  const State* selected = context.focused && !states.empty() ? states[selected_ % states.size()] : nullptr;
  Elements lines;
  for (const auto& row : rows_) {
    Elements cells;
    for (const auto& state : row) {
      if (state->text().empty()) continue;
      // 칸 하나는 쪼개지 않고, 폭을 넘으면 칸째 다음 줄로 (flexbox wrap)
      Element cell = state->render({.width = context.width, .height = 1, .focused = context.focused, .selected = state.get() == selected});
      cells.push_back(hbox({cells.empty() ? text("") : text(" │ ") | dim, cell}));
    }
    if (!cells.empty()) lines.push_back(flexbox(std::move(cells), FlexboxConfig().Set(FlexboxConfig::Wrap::Wrap)));
  }
  return vbox(std::move(lines));
}

Lines StateBar::lines() const {
  Lines out;
  for (const auto& row : rows_) {
    for (const auto& state : row) {
      for (auto& line : state->summary()) out.push_back(std::move(line));
    }
  }
  return out;
}

int StateBar::preferred_size(int available) const {
  // render 의 flexbox 와 같은 규칙으로 줄 수를 센다 (칸째 넘김) — Window 가 가운데 높이를 정확히 잡으려고
  const int width = std::max(10, available);
  int lines = 0;
  for (const auto& row : rows_) {
    int used = -1;  // -1 = 이 줄에 아직 칸 없음
    for (const auto& state : row) {
      const std::string label = state->text();
      if (label.empty()) continue;
      const int cell = ftxui::string_width(label) + 3;  // " │ " 포함
      if (used < 0 || used + cell > width) {
        ++lines;
        used = cell;
      } else {
        used += cell;
      }
    }
  }
  return lines;
}

}  // namespace srf_viz::tui
