#pragma once
// 그린 지도가 진짜 지도의 정보를 지켰나: 터미널에 나갈 글자 (1/4 블록 · 색) 를 다시 풀어 level 0 의 칸과 맞춰 본다. 겹친 점이 앉은 글자는 그 바탕색으로 읽는다.
#include <ftxui/dom/elements.hpp>

#include "srf_viz/core/map/map_grid.hpp"
#include "srf_viz/core/map/viewport.hpp"

namespace srf_viz::tui {

struct MapScore {
  int walls = 0;      // 화면 안의 벽 칸 (level 0)
  int lost = 0;       // 그 자리가 벽으로 안 보이는 것
  int rooms = 0;      // 이어진 빈 곳 (가장 큰 덩어리) 의 칸
  int cut_off = 0;    // 그중 그림에서는 큰 덩어리와 끊긴 것 (막힌 통로)
  int unknown = 0;    // 화면 안의 모르는 칸
  int hidden = 0;     // 그중 빈 곳 색으로 보이는 것
  double ink = 0.0;   // 그림의 벽 넓이 / 진짜 벽 넓이 (1 보다 크면 두꺼워졌다)
};

// dot_height = 색 점 하나의 화면 단위 높이 (가로는 1): TuiMapPainter 1, DotMapPainter 2
[[nodiscard]] MapScore map_score(const core::MapGrid& grid, const core::Viewport& viewport, const ftxui::Element& drawn, int cols, int rows, int dot_height);

}  // namespace srf_viz::tui
