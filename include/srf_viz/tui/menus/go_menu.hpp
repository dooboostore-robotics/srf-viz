#pragma once
// 하위 화면 열기: 고를 때마다 factory 로 새 화면을 만들어 Window 에 쌓는다
#include <functional>
#include <memory>
#include <string>

#include "srf_viz/tui/menus/menu_item.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::tui {

class Page;
class Window;

class GoMenu final : public MenuItem {
 public:
  using Factory = std::function<std::unique_ptr<Page>()>;
  GoMenu(std::string key, std::string label, Window& window, Factory factory, PredicateFn visible = {});
  [[nodiscard]] std::string label() const override { return tr(label_.c_str()); }
  [[nodiscard]] bool visible() const override { return !visible_ || visible_(); }
  [[nodiscard]] bool opens_page() const override { return true; }
  void activate() override;

 private:
  std::string label_;
  Window& window_;
  Factory factory_;
  PredicateFn visible_;
};

}  // namespace srf_viz::tui
