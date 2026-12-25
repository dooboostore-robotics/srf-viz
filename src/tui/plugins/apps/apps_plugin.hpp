#pragma once
// 기본 기능: Apps (붙은 App · 왕복 지연 · 속도 · 겹침). 오른쪽 탭 · 경로 "apps" (AppsPage) · "apps.detail" (AppDetailPage, id · label) · 왼쪽 칸 Apps 묶음.
//   app.install(std::make_unique<AppsTuiPlugin>());
#include <memory>
#include <string>

#include "srf_viz/core/models/apps/apps_model.hpp"
#include "srf_viz/tui/plugin.hpp"

namespace srf_viz::features {

class AppsTuiPlugin final : public tui::Plugin {
 public:
  explicit AppsTuiPlugin(std::string menu_key = "a") : menu_key_(std::move(menu_key)) {}
  [[nodiscard]] tui::PluginInfo info() const override { return {"apps", "Apps"}; }
  void install(tui::App& app) override;

 private:
  std::string menu_key_;
  std::unique_ptr<core::AppsModel> model_;
};

}  // namespace srf_viz::features
