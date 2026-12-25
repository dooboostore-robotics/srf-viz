#pragma once
// 기본 기능: 토픽 보기. 오른쪽 탭 하나 + 경로 "topics" (name = 바로 고를 토픽) → TopicsPage, 왼쪽 칸에 Topics 묶음.
//   app.install(std::make_unique<TopicsTuiPlugin>("t"));
#include <string>
#include <utility>

#include "srf_viz/tui/plugin.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::features {

class TopicsTuiPlugin final : public tui::Plugin {
 public:
  explicit TopicsTuiPlugin(std::string menu_key = "t") : menu_key_(std::move(menu_key)) {}
  [[nodiscard]] tui::PluginInfo info() const override { return {"topics", tr("srf-viz.common.topics")}; }
  void install(tui::App& app) override;

 private:
  std::string menu_key_;
};

}  // namespace srf_viz::features
