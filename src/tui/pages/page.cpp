#include "srf_viz/tui/pages/page.hpp"

#include <cstdio>

#include "srf_viz/core/presentation/menus/menu_cursor.hpp"
#include "srf_viz/tui/menus/action_item.hpp"
#include "srf_viz/tui/menus/info_item.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::tui {

void Page::add_entries(const std::vector<core::MenuEntry>& entries) {
  for (const auto& e : entries) {
    auto item = make_item(e);
    warn_if_duplicate(item->key());
    items_.push_back(std::move(item));
  }
}

std::unique_ptr<MenuItem> Page::make_item(const core::MenuEntry& e) {
  if (e.action) return std::make_unique<ActionItem>(e.key, e.label, e.action, e.enabled, e.visible);
  return std::make_unique<InfoItem>(e.label());
}

std::vector<MenuItem*> Page::visible_items() const {
  std::vector<MenuItem*> out;
  for (const auto& item : items_) {
    if (item->visible()) out.push_back(item.get());
  }
  return out;
}

std::vector<std::string> Page::duplicate_keys() const {
  std::vector<std::string> keys;
  for (const auto& item : items_) keys.push_back(item->key());
  return core::MenuCursor::duplicates(keys);
}

void Page::warn_if_duplicate(const std::string& key) const {
  if (key.empty()) return;
  for (const auto& item : items_) {
    if (item->key() == key) {
      std::fprintf(stderr, tr("[viz] Menu key used twice: \"%s\" (%s). The later item has no key\n"), key.c_str(), title_.c_str());
      return;
    }
  }
}

}  // namespace srf_viz::tui
