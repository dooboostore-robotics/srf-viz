#include "srf_viz/tui/menus/action_item.hpp"
#include "srf_viz/core/i18n.hpp"

#include <utility>

namespace srf_viz::tui {

ActionItem::ActionItem(std::string key, LabelFn label, std::function<void()> action, PredicateFn enabled, PredicateFn visible)
    : MenuItem(std::move(key)), label_(std::move(label)), action_(std::move(action)), enabled_(std::move(enabled)), visible_(std::move(visible)) {}

ActionItem::ActionItem(std::string key, std::string label, std::function<void()> action, PredicateFn enabled, PredicateFn visible)
    : ActionItem(std::move(key), LabelFn([label = std::move(label)] { return tr(label.c_str()); }), std::move(action), std::move(enabled), std::move(visible)) {}

}  // namespace srf_viz::tui
