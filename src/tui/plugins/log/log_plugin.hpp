#pragma once
// 기본 기능: 로그 (rosout). 설치하면 바로 받기 시작한다 (화면을 안 열어도 경고 칸이 센다).
// 메인 메뉴 항목 + 경로 "log" → LogPage · 상태바 줄 1 에 LogAlertState.
//   app.install(std::make_unique<LogTuiPlugin>("l"));
#include <memory>
#include <string>

#include "srf_viz/tui/plugin.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {
class LogModel;
}

namespace srf_viz::features {

class LogTuiPlugin final : public tui::Plugin {
 public:
  explicit LogTuiPlugin(std::string menu_key = "l");
  ~LogTuiPlugin() override;
  [[nodiscard]] tui::PluginInfo info() const override { return {"log", tr("srf-viz.log.log")}; }
  void install(tui::App& app) override;

 private:
  std::string menu_key_;
  std::unique_ptr<core::LogModel> model_;
};

}  // namespace srf_viz::features
