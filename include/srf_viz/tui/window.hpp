#pragma once
// TUI 화면 틀 (View) — 웹 viz 와 같은 세 칸: 머리 줄 · 상단 상태바 / 왼쪽 칸 (SidePanel: 토픽 · App) │ 가운데 (보기 탭 + 큰 보기,
// 기본은 지도) │ 오른쪽 칸 (플러그인 탭 + 맨 위 Page 의 메뉴 · 상태) / 하단 안내 · 맨 위 창.
// 칸 배치는 core::PaneLayout, 화면 쌓기 · 창 쌓기 · 포커스 고리 · 키 나누기 규칙은 core::WindowModel — 여기는 넘기기와 FTXUI 배치만.
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>

#include "srf_viz/core/key.hpp"
#include "srf_viz/core/lifetime.hpp"
#include "srf_viz/core/navigator.hpp"
#include "srf_viz/core/params.hpp"
#include "srf_viz/core/presentation/window/window_model.hpp"
#include "srf_viz/tui/bars/hint_bar.hpp"
#include "srf_viz/tui/bars/state/state_bar.hpp"
#include "srf_viz/tui/dialog/dialog.hpp"
#include "srf_viz/tui/menus/menu.hpp"
#include "srf_viz/tui/pages/page.hpp"
#include "srf_viz/tui/panels/side_panel.hpp"

namespace srf_viz::tui {

using Navigator = core::Navigator<Page>;
using DialogId = std::uint64_t;

class Window {
 public:
  using Focus = core::WindowFocus;

  // map_view = 가운데 기본 보기 (지도)
  Window(Navigator& navigator, std::string app_title, std::unique_ptr<Menu> main_menu, std::unique_ptr<StateBar> state_bar,
         std::unique_ptr<Component> map_view);
  ~Window();
  Window(const Window&) = delete;
  Window& operator=(const Window&) = delete;

  [[nodiscard]] StateBar& state_bar() { return *state_bar_; }
  // 오른쪽 개요 화면 = 플러그인 탭 목록 (항목 키 = 탭의 이름: 화면에 안 보이고 눌러도 안 열린다)
  [[nodiscard]] Menu& main_menu() { return *main_menu_; }
  [[nodiscard]] SidePanel& left() { return left_; }
  [[nodiscard]] Page& page() const { return model_.page(); }
  [[nodiscard]] std::size_t depth() const { return model_.depth(); }
  [[nodiscard]] Focus focus() const { return model_.focus(); }
  [[nodiscard]] bool left_open() const { return model_.left_open(); }
  [[nodiscard]] bool right_open() const { return model_.right_open(); }
  [[nodiscard]] bool right_folded() const { return model_.right_folded(); }
  // 가운데에 보이는 큰 보기의 Page (nullptr = 지도)
  [[nodiscard]] Page* view() const { return model_.view(); }

  // 화면 (키 처리가 끝난 뒤에 바뀐다)
  void push(std::unique_ptr<Page> page) { model_.push(std::move(page)); }
  void back() { model_.back(); }
  void home() { model_.home(); }
  bool open_tab(const std::string& id) { return model_.open_tab(id); }
  // 등록된 경로로 화면 열기. 없는 이름이면 false (알림을 띄운다)
  bool navigate(const std::string& route, const core::Params& params = {}) { return model_.navigate(route, params); }

  // 창
  DialogId open(std::unique_ptr<Dialog> dialog) { return model_.open(std::move(dialog)); }
  void close(DialogId id) { model_.close(id); }
  [[nodiscard]] core::Lifetime::Guard guard() const { return lifetime_.guard(); }
  [[nodiscard]] Dialog* modal() const { return model_.modal(); }
  [[nodiscard]] Dialog* find(DialogId id) const { return model_.find(id); }

  void toast(std::string text, core::Tone tone = core::Tone::Info) { hint_bar_.toast(std::move(text), tone); }
  [[nodiscard]] const HintBar& hint_bar() const { return hint_bar_; }

  // 키 하나. q 로 끝내기를 고르면 quit_requested()
  void on_key(const core::Key& key) {
    if (key_pressed_) key_pressed_();
    model_.on_key(key);
  }
  [[nodiscard]] bool quit_requested() const { return model_.quit_requested(); }
  void request_quit() { model_.request_quit(); }
  // 메뉴에서 고른 일이 지도에서 이어질 때 (목표 · 경유점 찍기) — 가운데를 지도로, 다음 키부터 지도가 받는다
  void focus_map() { model_.focus_map(); }
  // 화면 스레드에서 자주: 왼쪽 묶음 · 맨 위 화면 · 창의 tick, 미뤄 둔 화면 바꾸기
  void tick();
  [[nodiscard]] ftxui::Element render(int width, int height);

  // 머리 줄 오른쪽에 붙일 글 (보는 로봇 · 따라가기 · 십자선 좌표) — App 이 정한다
  void set_header(std::function<std::string()> header) { header_ = std::move(header); }
  // 화면만의 전역 키 (못 받은 키를 Window 규칙보다 먼저) — App 이 정한다 (r 따라가기)
  void set_global_key(std::function<bool(const core::Key&)> handler) { global_key_ = std::move(handler); }
  // 어떤 키든, 그 키가 하는 일보다 먼저 — App 이 정한다
  void set_key_pressed(std::function<void()> handler) { key_pressed_ = std::move(handler); }

 private:
  [[nodiscard]] ftxui::Element render_main(int width, int height);
  [[nodiscard]] ftxui::Element render_right(int width, int height);
  [[nodiscard]] ftxui::Elements tab_rows(int width) const;

  std::string app_title_;
  std::unique_ptr<Menu> main_menu_;
  std::unique_ptr<StateBar> state_bar_;
  std::unique_ptr<Component> map_view_;
  SidePanel left_;
  HintBar hint_bar_;
  std::function<bool(const core::Key&)> global_key_;
  std::function<void()> key_pressed_;
  core::WindowModel<Page, Dialog, Component> model_;  // 위 멤버들 뒤 — 그것들을 참조한다
  std::function<std::string()> header_;
  core::Lifetime lifetime_;
};

}  // namespace srf_viz::tui
