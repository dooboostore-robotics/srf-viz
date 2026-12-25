#pragma once
// 지도를 점 단위로 그리는 MapPainter: 화면 단위 = 점자 점 하나 (가로 2 · 세로 4 per 글자, 거의 정사각형) — Viewport 는 cols*2 × rows*4 로 맞춘다.
//   그래서 정사각형 방이 정사각형으로 보인다 (TuiMapPainter 는 단위가 1/4 블록 = 1:2 라 세로로 두 배 늘어난다).
//
// 한 칸을 다투는 규칙 (글자 하나 = 색 둘 · 글자 하나):
//   1. 글 (이름 · ● · ┼) > 점자 (스캔 · 길) > 지도 색. 화살표는 지도 색에 섞어 칠한다 (먼저 그린 점자 · 벽을 덮는다). 뒤에 그린 겹침이 앞의 것을 이긴다.
//   2. 점자가 놓인 칸은 바탕이 한 색이다: 벽이 조금이라도 있으면 벽 색, 없으면 네 점의 평균. 겹침은 벽을 지우지 않는다.
//   3. 점자가 없는 칸은 벽의 모양과 색이 먼저다. 나머지 (빈 곳 · 모름 · costmap) 가 남은 한 색으로 섞인다. 벽이 없으면 색이 가장 덜 틀리게 나눈다.
//   4. 지도의 벽 칸은 하나도 안 빠진다: 점마다 그 안의 원본 칸을 모두 본다. 벽에는 costmap 을 칠하지 않는다.
//   5. 모르는 칸이 섞인 점은 섞인 만큼 어둡다 (16 색에서는 모름 그대로). 빈 곳인 척하지 않는다.
//   색 없는 터미널: 벽 = 꽉 찬 모양 (그 위의 겹침은 뒤집힌 글자), 치명 비용 = ▒, 모름 = ░, 팽창 비용 = ·, 빈 곳 = 빈칸.
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "srf_viz/core/map/map_painter.hpp"
#include "srf_viz/tui/painter/color_cell.hpp"

namespace srf_viz::tui {

class DotMapPainter final : public core::MapPainter {
 public:
  DotMapPainter(const core::Viewport& viewport, int cols, int rows);

  [[nodiscard]] const core::Viewport& viewport() const override { return viewport_; }
  void grid(const core::MapGrid& grid) override;
  void costmap(const core::CostGrid& grid) override;
  void line(core::Point2 a, core::Point2 b, core::Color color, double width) override;
  void polygon(std::span<const core::Point2> points, core::Color stroke, std::optional<core::Color> fill) override;
  void dot(core::Point2 at, core::Color color, double radius) override;
  void arrow(core::Pose2 pose, double length, core::Color color) override;
  void text(core::Point2 at, std::string_view text, core::Color color) override;
  void crosshair(core::Color color) override;

  [[nodiscard]] ftxui::Element element() const;

 private:
  struct Cell {
    ColorDots dots;
    std::uint8_t wall = 0;     // 벽인 점들의 비트
    std::uint8_t unknown = 0;  // 모르는 칸이 하나라도 든 점들의 비트
    std::uint8_t cost = 0;     // 가장 센 비용
    std::uint8_t braille = 0;  // 점자 비트 (0 = 없음)
    std::uint8_t solid = 0;    // 화살표가 (거의) 덮은 점들의 비트
    std::string glyph;         // 글 ("" = 없음)
    core::Color over;          // 점자 · 글의 색
    bool skip = false;         // 앞의 두 칸 글자가 차지했다
  };

  [[nodiscard]] static const char* plain(const Cell& cell);
  [[nodiscard]] Cell* at(int col, int row);
  void braille_dot(int x, int y, core::Color color);
  [[nodiscard]] std::pair<int, int> to_dots(core::Point2 world) const;
  void put(int col, int row, const std::string& glyph, core::Color color);

  const core::Viewport& viewport_;
  int cols_, rows_;
  std::vector<Cell> cells_;
};

}  // namespace srf_viz::tui
