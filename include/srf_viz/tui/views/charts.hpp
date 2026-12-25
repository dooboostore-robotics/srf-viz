#pragma once
// 여러 줄짜리 작은 그래프들. 모두 값만 받아 그린다 (시각을 안 본다): 새 값이 없으면 화면도 그대로다. 숫자는 부르는 쪽이 옆에 글로 둔다.
//   모르는 값 = NaN · 음수. 끊긴 값 (모름 · 0) 은 바닥의 납작한 빨간 선으로 보인다.
#include <chrono>
#include <vector>

#include "srf_viz/core/map/geometry.hpp"
#include "srf_viz/tui/style.hpp"

namespace srf_viz::tui {

// 흐르는 선 (점자, 값 하나 = 반 글자): 가장 새 값이 오른쪽 끝. top 0 = 보이는 값의 최대
//   row 0.. = 그 줄 하나만 (글 줄 사이에 끼울 때)
[[nodiscard]] ftxui::Element trace(const std::vector<double>& values, int cols, int rows, core::Tone tone, double top = 0.0, int row = -1);
// 세로 막대 (1/8 블록, 값 하나 = 한 글자)
[[nodiscard]] ftxui::Element column_chart(const std::vector<double>& values, int cols, int rows, core::Tone tone, double top = 0.0);
// 열 띠 (색 점, 값 하나 = 반 글자, 한 줄): 0 어두움 → top 밝음, 모름 = 바탕 그대로
[[nodiscard]] ftxui::Element heat_strip(const std::vector<double>& values, int cols, double top);
// 둘레 (라이다): 로봇이 가운데 (앞이 위), 1 m 마다 고리. points = 로봇 기준 (x 앞 · y 왼쪽)
[[nodiscard]] ftxui::Element radar(const std::vector<core::Point2>& points, int cols, int rows, double range_m);
// 물통: 끝을 아는 큰 일의 차오름, 가운데 퍼센트. moving 일 때만 물결이 움직인다 (now)
[[nodiscard]] ftxui::Element tank(double ratio, int cols, int rows, bool moving, std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now());

// 0..1 → 어두운 파랑에서 밝은 색으로 (열 띠 · 깊이 그림)
[[nodiscard]] core::Color ramp(double ratio);

}  // namespace srf_viz::tui
