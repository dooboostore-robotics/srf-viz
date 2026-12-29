#include "srf_viz/tui/terminal.hpp"

#include <ftxui/component/component.hpp>
#include <ftxui/component/loop.hpp>
#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/screen/terminal.hpp>

#include <chrono>
#include <iostream>
#include <optional>

#include "srf_viz/tui/app.hpp"
#include "srf_viz/tui/frame_patch.hpp"

namespace srf_viz::tui {

using ftxui::Event;

core::Key key_from_event(const Event& e) {
  struct Named {
    const Event* event;
    const char* name;
  };
  static const Named kNamed[] = {
      {&Event::ArrowUp, "up"},       {&Event::ArrowDown, "down"}, {&Event::ArrowLeft, "left"},   {&Event::ArrowRight, "right"},
      {&Event::Return, "enter"},     {&Event::Escape, "esc"},     {&Event::Tab, "tab"},          {&Event::TabReverse, "shift+tab"},
      {&Event::Backspace, "backspace"}, {&Event::Delete, "delete"}, {&Event::PageUp, "pgup"},    {&Event::PageDown, "pgdn"},
      {&Event::Home, "home"},        {&Event::End, "end"},        {&Event::CtrlU, "ctrl+u"},
      {&Event::CtrlW, "ctrl+w"},     {&Event::CtrlT, "ctrl+t"},
  };
  for (const auto& n : kNamed) {
    if (e == *n.event) return core::Key(n.name);
  }
  if (e.input() == "\x1b[1;2D") return core::Key("shift+left");  // FTXUI 에 이름이 없다
  if (e.input() == "\x1b[1;2C") return core::Key("shift+right");
  if (e.is_character()) {
    const std::string c = e.character();
    return core::Key(c == " " ? std::string("space") : c);
  }
  return core::Key();
}

namespace {
// std::cout 의 출구를 되살린다 (Loop 가 끝나며 터미널을 되돌리는 글이 버려지지 않게 — Loop 보다 먼저 사라진다)
class CoutGuard {
 public:
  CoutGuard() : out_(std::cout.rdbuf()) {}
  ~CoutGuard() { restore(); }
  CoutGuard(const CoutGuard&) = delete;
  CoutGuard& operator=(const CoutGuard&) = delete;
  void mute() { std::cout.rdbuf(nullptr); }
  void restore() { std::cout.rdbuf(out_); }

 private:
  std::streambuf* out_;
};
}  // namespace

int InteractiveTerminal::run(App& app) {
  auto screen = ftxui::ScreenInteractive::Fullscreen();
  screen.TrackMouse(false);  // 마우스를 안 쓴다 (켜 두면 움직일 때마다 다시 그린다)
  const TerminalLook look = TerminalLook::of_environment();
  if (!look.color) ftxui::Terminal::SetColorSupport(ftxui::Terminal::Color::Palette1);  // 색으로 그리는 부품 (지도) 이 글자로 바꿔 그린다
  std::optional<ftxui::Screen> shown;  // 지금 터미널에 있는 화면
  CoutGuard* output = nullptr;

  // 바뀐 칸만 우리가 쓴다. FTXUI (6.1.9) 는 이 함수가 끝난 뒤 화면 전체를 쓴다 — 그 글은 버리고, 한 바퀴가 끝나면 출구를 되살린다
  auto root = ftxui::Renderer([&] {
    app.tick();
    const auto size = ftxui::Terminal::Size();
    ftxui::Screen frame(size.dimx, size.dimy);
    ftxui::Render(frame, app.window().render(size.dimx, size.dimy));
    // screen.dimx() 가 0 = 처음 · Ctrl+Z 에서 돌아옴 (터미널이 비어 있다)
    const bool whole = !shown || screen.dimx() == 0 || shown->dimx() != size.dimx || shown->dimy() != size.dimy;
    std::cout << frame_patch(whole ? nullptr : &*shown, frame, look) << std::flush;
    shown = std::move(frame);
    output->mute();
    return ftxui::emptyElement();
  });
  root |= ftxui::CatchEvent([&](const Event& e) {
    if (e == Event::Custom) return true;  // 다시 그리기만
    if (e == Event::CtrlL) {              // 화면이 깨졌을 때 전부 다시
      shown.reset();
      return true;
    }
    const core::Key key = key_from_event(e);
    if (key.empty()) return false;
    app.window().on_key(key);
    if (app.window().quit_requested()) screen.Exit();
    return true;
  });

  ftxui::Loop loop(&screen, root);
  CoutGuard guard;
  output = &guard;
  auto looked = std::chrono::steady_clock::now();
  while (!loop.HasQuitted()) {
    loop.RunOnceBlocking();  // FTXUI 가 15 ms 마다 깨운다
    guard.restore();
    // 키가 없으면 0.1 s 마다 다시 본다 (상태바 · 지도 · 흐르는 막대). 새 값도 그때 모아서 — 바뀐 칸이 없으면 아무것도 안 쓴다
    if (const auto now = std::chrono::steady_clock::now(); now - looked >= std::chrono::milliseconds(100)) {
      looked = now;
      screen.PostEvent(Event::Custom);
    }
  }
  return 0;
}

}  // namespace srf_viz::tui
