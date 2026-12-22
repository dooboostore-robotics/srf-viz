#include "srf_viz/core/presentation/window/key_help.hpp"

namespace srf_viz::core {

std::string key_help(std::string_view extra_line, std::string_view focused_hints) {
  std::string text =
      "키 규약 (모든 화면 공통)\n"
      "\n"
      "  화면       왼쪽 = 토픽 · App (· 지도 겹침) │ 가운데 = 보기 탭 (지도 2D · 플러그인의 큰 보기) │ 오른쪽 = 플러그인 탭 · 패널\n"
      "  어디서나   Tab / Shift+Tab  왼쪽 → 가운데 → 오른쪽 → 상태바 · 플러그인 글자 = 오른쪽 탭 · m 개요 · b 뒤로\n"
      "             [ / ] 왼쪽 / 오른쪽 칸 접기 · < / > 가운데 보기 바꾸기 · r 로봇 따라가기 · ? 도움말 · q 끝\n"
      "             Ctrl+L 화면이 깨지면 전부 다시 그리기 (터미널)\n"
      "             Ctrl+W 가운데 보기 탭 닫기 (지도 빼고) · Ctrl+T 닫은 보기 다시 열기 (Qt · 웹: 탭의 × · 탭 줄 끝 + ▾)\n"
      "  왼쪽       ↑↓ 이동 · Enter 열기 (토픽 = 내용 · App = 상세) · 묶음 머리에서 Enter/Space 접고 펴기 · Esc 오른쪽으로\n"
      "  오른쪽     ↑↓ 이동 · Enter 실행 · 항목 키 (숫자 · 글자) · Space 패널 접기 · Esc/←/b 뒤로\n"
      "  가운데     부품이 먼저 받는다 (지도: ↑↓←→ 이동 · +/- 확대 · f 전체 · 숫자 겹침 켜고 끄기 · Enter 찍기) · Esc 오른쪽으로\n"
      "  상태바     ←→ 칸 · Enter 열기 · Esc 오른쪽으로\n"
      "  확인창     y 예 · n/Esc 아니오 · Enter 기본값\n"
      "  입력창     Enter 확인 (빈칸 = 기본값, 검증 실패면 사유) · Esc/← 취소 · Ctrl+U 비우기\n"
      "  폼         Tab/↓ 다음 칸 · Shift+Tab/↑ 앞 칸 · ←→ 고르기 · Space 켜기 · Enter 확인 · Esc 취소\n"
      "  결과창     ↑↓ PgUp PgDn 스크롤 · Enter/Esc 닫기\n";
  if (!extra_line.empty()) text += "  " + std::string(extra_line) + "\n";
  text += "\n창이 떠 있는 동안에는 전역 키가 먹지 않습니다.";
  if (!focused_hints.empty()) text += "\n\n지금 포커스: " + std::string(focused_hints);
  return text;
}

}  // namespace srf_viz::core
