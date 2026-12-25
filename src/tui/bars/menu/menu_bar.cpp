#include "srf_viz/tui/bars/menu/menu_bar.hpp"

#include <algorithm>

#include <ftxui/screen/string.hpp>

#include "srf_viz/tui/pages/page.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::tui {

using namespace ftxui;

std::vector<MenuItem*> MenuBar::items() const { return page_.menu_items(); }

MenuItem* MenuBar::focused() const {
  const auto list = items();
  return list.empty() ? nullptr : list[cursor_.index(list.size())];
}

void MenuBar::activate() {
  if (MenuItem* item = focused()) item->activate();
}

std::string MenuBar::hints() const { return tr("↑↓ move · Enter run · key of the item · Esc back · m main · ? help · q quit"); }

bool MenuBar::on_key(const core::Key& key) {
  std::vector<std::string> keys;
  for (const MenuItem* item : items()) keys.push_back(item->key());
  return cursor_.on_key(key, keys);
}

Element MenuBar::render(const RenderContext& context) {
  const auto list = items();
  const std::size_t index = cursor_.index(list.size());
  Elements rows;
  // 화면보다 길면 고른 줄이 보이게 위아래를 자른다
  const int height = std::max(1, context.height);
  int first = 0;
  if (static_cast<int>(list.size()) > height) {
    first = std::clamp(static_cast<int>(index) - height / 2, 0, static_cast<int>(list.size()) - height);
  }
  for (int i = first; i < static_cast<int>(list.size()) && static_cast<int>(rows.size()) < height; ++i) {
    const bool selected = static_cast<std::size_t>(i) == index;
    rows.push_back(list[static_cast<std::size_t>(i)]->render({.width = context.width, .height = 1, .focused = context.focused, .selected = selected}));
  }
  return vbox(std::move(rows));
}

int MenuBar::preferred_size(int available) const {
  int widest = 12;
  for (const MenuItem* item : items()) {
    widest = std::max(widest, ftxui::string_width(item->label()) + static_cast<int>(item->key().size()) + 6);
  }
  return std::min(widest, std::max(18, available / 3));
}

}  // namespace srf_viz::tui
