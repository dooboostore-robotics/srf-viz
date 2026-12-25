#include "srf_viz/tui/window.hpp"

#include <algorithm>

#include <ftxui/screen/string.hpp>

#include "srf_viz/core/presentation/window/pane_layout.hpp"
#include "srf_viz/tui/dialog/pager_dialog.hpp"
#include "srf_viz/tui/dialog/select_dialog.hpp"
#include "srf_viz/tui/style.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::tui {

using namespace ftxui;

namespace {
// "주행 (목표 · 경유점)" → "주행", "주행 (바퀴) (키보드)" → "주행 (바퀴)" (탭 이름 — 마지막 괄호만 뗀다)
std::string short_label(const std::string& label) {
  const auto cut = label.rfind(" (");
  return cut == std::string::npos ? label : label.substr(0, cut);
}

Element chip(const std::string& label, bool active, bool focused) {
  Element e = text(" " + label + " ");
  if (!active) return e | dim;
  return focused ? e | inverted | bold | color(Color::Cyan) : e | inverted | bold;
}
}  // namespace

Window::Window(Navigator& navigator, std::string app_title, std::unique_ptr<Menu> main_menu, std::unique_ptr<StateBar> state_bar,
               std::unique_ptr<Component> map_view)
    : app_title_(std::move(app_title)),
      main_menu_(std::move(main_menu)),
      state_bar_(std::move(state_bar)),
      map_view_(std::move(map_view)),
      model_(navigator, *main_menu_, left_, *map_view_, *state_bar_,
             {.pager = [](std::string title, std::string text) -> std::unique_ptr<Dialog> {
                return std::make_unique<PagerDialog>(std::move(title), text);
              },
              .toast = [this](std::string text, core::Tone tone) { toast(std::move(text), tone); },
              .help_extra = {},
              .global_key = [this](const core::Key& key) { return global_key_ && global_key_(key); },
              .select = [](std::string title, std::vector<std::string> options,
                           std::function<void(std::optional<std::size_t>)> done) -> std::unique_ptr<Dialog> {
                return std::make_unique<SelectDialog>(std::move(title), std::move(options), 0, std::move(done));
              }}) {}

Window::~Window() = default;

void Window::tick() {
  left_.tick();
  model_.tick();
}

Elements Window::tab_rows(int width) const {
  struct Tab {
    std::string label;
    bool active;
  };
  std::vector<Tab> tabs = {{std::string("m ") + tr("srf-viz.window.overview"), model_.depth() == 0}};
  for (const MenuItem* item : main_menu_->visible_items()) {
    if (item->key().empty()) continue;
    tabs.push_back({item->key() + " " + short_label(item->label()), model_.depth() > 0 && item->key() == model_.active_tab()});
  }
  const bool focused = model_.focused(Focus::Right);
  Elements rows;
  Elements line;
  int used = 0;
  for (const auto& tab : tabs) {
    const int w = string_width(tab.label) + 2;
    if (used > 0 && used + w > width) {
      rows.push_back(hbox(std::move(line)));
      line.clear();
      used = 0;
    }
    line.push_back(chip(tab.label, tab.active, focused));
    used += w;
  }
  if (!line.empty()) rows.push_back(hbox(std::move(line)));
  return rows;
}

Element Window::render_right(int width, int height) {
  Elements rows = tab_rows(width);
  const int tab_count = static_cast<int>(rows.size());
  rows.push_back(separatorLight());
  const bool focused = model_.focused(Focus::Right);
  const bool folded = model_.right_folded();
  Element head = text(std::string(folded ? "▸ " : "▾ ") + page().title()) | bold;
  rows.push_back(focused ? head | color(Color::Cyan) : head);
  const int avail = std::max(1, height - tab_count - 2);
  if (!folded) {
    Component* status = page().status();
    const int items = std::max(1, static_cast<int>(page().menu_items().size()));
    const int menu_rows = status != nullptr ? std::min(items, std::max(1, avail * 3 / 5)) : avail;
    rows.push_back(page().menu().render({width, menu_rows, focused}) | size(HEIGHT, EQUAL, menu_rows));
    const int status_rows = avail - menu_rows - 1;
    if (status != nullptr && status_rows > 0) {
      rows.push_back(separatorLight());
      rows.push_back(status->render({width, status_rows, false}) | size(HEIGHT, EQUAL, status_rows));
    }
  }
  return vbox(std::move(rows));
}

Element Window::render_main(int width, int height) {
  Elements tabs;
  const bool focused = model_.focused(Focus::Main);
  const auto views = model_.views();
  for (Page* view : views) tabs.push_back(chip((view == nullptr ? std::string(tr("srf-viz.common.2d_map")) : view->title()) + (view == model_.view() && views.size() > 1 ? " ×" : ""), view == model_.view(), focused));
  tabs.push_back(filler());
  if (views.size() > 1) tabs.push_back(text(tr("srf-viz.window.view_w_close")) | dim);
  const std::size_t closed = model_.closed_views().size();  // 탭 줄 오른쪽 끝: 닫은 보기 수 (Ctrl+T 로 다시 연다 — 웹 + ▾)
  tabs.push_back(text(closed > 0 ? " +" + std::to_string(closed) + " ▾ ^T " : " + ▾ ^T ") | (closed > 0 ? bold : dim));
  const int rows = std::max(1, height - 1);
  return vbox({hbox(std::move(tabs)), model_.main_component().render({width, rows, focused}) | size(HEIGHT, EQUAL, rows)});
}

Element Window::render(int width, int height) {
  const int state_rows = state_bar_->preferred_size(width);
  const int body_height = std::max(3, height - state_rows - 4);  // 머리 1 · 구분 1 · 구분 1 · 안내 1
  const auto l = core::PaneLayout::compute(width, model_.left_open() && left_.focusable(), model_.right_open(), model_.focus());
  hint_bar_.set_hints(model_.hints());

  Element header = hbox({text(" " + app_title_ + " ") | bold | inverted, text(" " + model_.path() + " ") | bold, filler(),
                         text(header_ ? header_() + " " : std::string()) | dim});

  Elements columns;
  if (l.left) {
    columns.push_back(left_.render({l.left_width, body_height, model_.focused(Focus::Left)}) | size(WIDTH, EQUAL, l.left_width));
  }
  if (l.main) {
    if (!columns.empty()) columns.push_back(separatorLight());
    columns.push_back(render_main(l.main_width, body_height) | size(WIDTH, EQUAL, l.main_width));
  }
  if (l.right) {
    if (!columns.empty()) columns.push_back(separatorLight());
    columns.push_back(render_right(l.right_width, body_height) | size(WIDTH, EQUAL, l.right_width));
  }

  Element frame = vbox({header,
                        state_bar_->render({width, state_rows, model_.focused(Focus::States)}),
                        separator(),
                        hbox(std::move(columns)) | size(HEIGHT, EQUAL, body_height),
                        separator(),
                        hint_bar_.render({width, 1, false})});
  Dialog* dialog = model_.modal();
  if (dialog == nullptr) return frame;
  return dbox({frame, dialog->render({width, height, true})});
}

}  // namespace srf_viz::tui
