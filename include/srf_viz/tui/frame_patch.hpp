#pragma once
// 앞 화면과 달라진 칸만 터미널 글로 (ssh 로 보는 일이 많다 — FTXUI 는 그릴 때마다 화면 전체를 쓴다). 달라진 것이 없으면 빈 글.
// 터미널이 못 그리는 것도 여기 한 곳에서 바꾼다: UTF-8 이 아니면 (LANG=C · TERM=dumb) 그림 글자를 ASCII 로, 색이 없는 터미널이면 색만 뺀다
// (고른 줄의 반전 · 굵기는 남긴다).
#include <ftxui/screen/screen.hpp>

#include <string>
#include <string_view>

namespace srf_viz::tui {

struct TerminalLook {
  bool ascii = false;
  bool color = true;
  // term = $TERM, locale = $LC_ALL · $LC_CTYPE · $LANG 중 처음 있는 것
  [[nodiscard]] static TerminalLook of(std::string_view term, std::string_view locale);
  [[nodiscard]] static TerminalLook of_environment();
};

// before 가 없으면 (처음 · 크기가 바뀜 · Ctrl+Z 에서 돌아옴) 지우고 전부 그린다. 크기가 같은 두 화면이어야 한다
[[nodiscard]] std::string frame_patch(const ftxui::Screen* before, const ftxui::Screen& after, TerminalLook look = {});

}  // namespace srf_viz::tui
