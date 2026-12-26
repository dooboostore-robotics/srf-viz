#include "srf_viz/tui/menus/toggle_item.hpp"
#include "srf_viz/core/i18n.hpp"

#include <utility>

namespace srf_viz::tui {

ToggleItem::ToggleItem(std::string key, std::string label, std::function<bool()> get, std::function<void(bool)> set)
    : ToggleItem(std::move(key), LabelFn([label = std::move(label)] { return tr(label.c_str()); }), std::move(get), std::move(set)) {}

ToggleItem::ToggleItem(std::string key, LabelFn label, std::function<bool()> get, std::function<void(bool)> set)
    : MenuItem(std::move(key)), label_(std::move(label)), get_(std::move(get)), set_(std::move(set)) {}

std::string ToggleItem::label() const { return label_() + (get_() ? std::string(": ● ") + tr("srf-viz.common.on") : std::string(": ○ ") + tr("srf-viz.common.off")); }

}  // namespace srf_viz::tui
