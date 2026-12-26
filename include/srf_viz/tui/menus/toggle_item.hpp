#pragma once
// 켜고 끄기 한 줄: 라벨 앞에 ● / ○
#include <functional>
#include <string>

#include "srf_viz/tui/menus/menu_item.hpp"

namespace srf_viz::tui {

class ToggleItem final : public MenuItem {
 public:
  ToggleItem(std::string key, LabelFn label, std::function<bool()> get, std::function<void(bool)> set);
  ToggleItem(std::string key, std::string label, std::function<bool()> get, std::function<void(bool)> set);
  [[nodiscard]] std::string label() const override;
  void activate() override { set_(!get_()); }

 private:
  LabelFn label_;
  std::function<bool()> get_;
  std::function<void(bool)> set_;
};

}  // namespace srf_viz::tui
