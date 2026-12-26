#pragma once
// 첫 화면 (개요) 의 모델: 메뉴 줄 = 붙은 로봇 (대상 ☑ · 기준 ★ · 켜짐 · 마지막 수신, Enter = 기준), 아래 글 = 요약 (상태바 칸들).
// 플러그인 탭 항목은 화면의 MainMenu 에 따로 붙고 개요 메뉴에는 안 나온다 (탭 줄과 겹치지 않게).
#include <vector>

#include "srf_viz/core/connection.hpp"
#include "srf_viz/core/presentation/line.hpp"
#include "srf_viz/core/presentation/menus/menu_entry.hpp"

namespace srf_engine {
class Context;
}

namespace srf_viz::core {

class Robots;

class MainMenuModel {
 public:

  MainMenuModel(srf_engine::Context& context, Robots& apps);
  MainMenuModel(const MainMenuModel&) = delete;
  MainMenuModel& operator=(const MainMenuModel&) = delete;

  // 로봇 줄 (로봇마다: ☑ 대상 · ★ 기준 · ● 살아 있음). Enter = 기준. 없으면 안내 줄 하나
  [[nodiscard]] std::vector<MenuEntry> entries();
  // summary = 상태바 칸들 (연결 · 진단 · SLAM · 목표 · CPU …)
  [[nodiscard]] Lines center_lines(const Lines& summary) const;
  // 로봇 목록이 바뀌었나 (한 번 묻고 나면 지운다)
  [[nodiscard]] bool take_changed();

 private:
  [[nodiscard]] std::string app_label(const std::string& name) const;

  srf_engine::Context& context_;
  Robots& apps_;
  bool changed_ = true;
  Connection on_apps_;
};

}  // namespace srf_viz::core
