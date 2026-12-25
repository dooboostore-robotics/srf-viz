#pragma once
// 둥근 테두리의 네모: 제목은 윗변에, 덧글 (숫자 · 단위) 은 윗변 오른쪽에. 포커스 = 강조색 테두리 + 뒤집힌 제목 (색이 없어도 보인다).
// progress 를 주면 테두리가 진행 막대다: 왼쪽 위에서 시계 방향으로 굵어진다 (안의 자리를 안 쓴다 — 숫자는 note 에).
#include <optional>
#include <string>

#include "srf_viz/tui/style.hpp"

namespace srf_viz::tui {

struct PanelLook {
  std::string title{};
  std::string note{};
  core::Tone tone = core::Tone::Dim;  // 테두리 · 덧글의 뜻 (경고 · 오류면 그 색)
  bool focused = false;
  std::optional<double> progress{};
};

[[nodiscard]] ftxui::Element panel(PanelLook look, ftxui::Element body);

}  // namespace srf_viz::tui
