#include "srf_viz/tui/painter/dot_map_painter.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include <ftxui/screen/string.hpp>
#include <ftxui/screen/terminal.hpp>

#include "srf_viz/tui/painter/dot_canvas.hpp"

namespace srf_viz::tui {

namespace {
core::Color blend(core::Color under, core::Color over) {
  const double a = over.a / 255.0;
  const auto mix = [a](std::uint8_t u, std::uint8_t o) { return static_cast<std::uint8_t>(std::lround(u * (1 - a) + o * a)); };
  return {mix(under.r, over.r), mix(under.g, over.g), mix(under.b, over.b), 255};
}

bool inside(std::span<const core::Point2> poly, core::Point2 p) {
  bool in = false;
  for (std::size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
    if (((poly[i].y > p.y) != (poly[j].y > p.y)) && (p.x < (poly[j].x - poly[i].x) * (p.y - poly[i].y) / (poly[j].y - poly[i].y) + poly[i].x)) in = !in;
  }
  return in;
}

core::Point2 middle(const core::Viewport& viewport, int col, int row, int q) {
  return viewport.to_world({col * 2.0 + q % 2 + 0.5, row * 4.0 + (q / 2) * 2.0 + 1.0});
}

// 색 점 (글자의 1/4 = 점 1×2) 마다 그 안에 가운데가 든 원본 칸을 모두 본다. 하나도 안 들면 (칸이 점보다 크다) 점의 가운데가 놓인 칸.
//   피라미드 (at 의 level) 는 줄일 때 빈 곳이 모름을 이겨, 멀리서 보면 모르는 곳이 빈 곳이 된다 — 그래서 늘 원본 칸이다
// shortcut: 그릴 때마다 지도의 모든 칸을 돈다, 수백만 칸 지도가 느리면 지도 · 보기가 바뀔 때만 다시 센다
template <class Grid, class Visit>
void gather(const Grid& grid, const core::Viewport& viewport, int cols, int rows, Visit&& visit) {
  std::vector<char> seen(static_cast<std::size_t>(cols * rows * 4), 0);
  for (int iy = 0; iy < grid.frame().height(); ++iy) {
    for (int ix = 0; ix < grid.frame().width(); ++ix) {
      const core::Point2 s = viewport.to_screen(grid.frame().center(ix, iy));
      if (s.x < 0.0 || s.y < 0.0 || s.x >= cols * 2.0 || s.y >= rows * 4.0) continue;
      const int x = static_cast<int>(s.x), y = static_cast<int>(s.y / 2.0);
      visit(x / 2, y / 2, y % 2 * 2 + x % 2, grid.cell(0, ix, iy));
      seen[static_cast<std::size_t>(y * cols * 2 + x)] = 1;
    }
  }
  for (int y = 0; y < rows * 2; ++y) {
    for (int x = 0; x < cols * 2; ++x) {
      const int q = y % 2 * 2 + x % 2;
      if (seen[static_cast<std::size_t>(y * cols * 2 + x)] == 0) visit(x / 2, y / 2, q, grid.at(0, middle(viewport, x / 2, y / 2, q)));
    }
  }
}
}  // namespace

DotMapPainter::DotMapPainter(const core::Viewport& viewport, int cols, int rows)
    : viewport_(viewport), cols_(std::max(1, cols)), rows_(std::max(1, rows)), cells_(static_cast<std::size_t>(cols_) * static_cast<std::size_t>(rows_)) {}

DotMapPainter::Cell* DotMapPainter::at(int col, int row) {
  if (col < 0 || row < 0 || col >= cols_ || row >= rows_) return nullptr;
  return &cells_[static_cast<std::size_t>(row * cols_ + col)];
}

void DotMapPainter::grid(const core::MapGrid& grid) {
  struct Count {
    int walls = 0, free = 0, unknown = 0;
  };
  std::vector<std::array<Count, 4>> counts(cells_.size());
  gather(grid, viewport_, cols_, rows_, [&](int col, int row, int q, core::Cell c) {
    Count& n = counts[static_cast<std::size_t>(row * cols_ + col)][static_cast<std::size_t>(q)];
    n.walls += c == core::Cell::Occupied, n.free += c == core::Cell::Free, n.unknown += c == core::Cell::Unknown;
  });
  for (std::size_t i = 0; i < cells_.size(); ++i) {
    Cell& cell = cells_[i];
    cell.wall = cell.unknown = 0;
    for (std::size_t q = 0; q < 4; ++q) {
      const Count& n = counts[i][q];
      cell.dots[q].reset();  // 지도 밖 = 터미널 바탕 그대로
      if (n.walls > 0) {
        cell.dots[q] = core::palette::kOccupied;
        cell.wall = static_cast<std::uint8_t>(cell.wall | 1U << q);
      } else if (n.free + n.unknown > 0) {  // 모르는 칸이 섞인 만큼 어둡게: 빈 곳인 척하지 않는다
        core::Color open = core::palette::kFree;
        open.a = static_cast<std::uint8_t>(255 * n.free / (n.free + n.unknown));
        cell.dots[q] = blend(core::palette::kUnknown, open);
        if (n.unknown > 0) cell.unknown = static_cast<std::uint8_t>(cell.unknown | 1U << q);
      }
    }
  }
}

void DotMapPainter::costmap(const core::CostGrid& grid) {
  std::vector<std::array<std::uint8_t, 4>> most(cells_.size(), {0, 0, 0, 0});
  gather(grid, viewport_, cols_, rows_, [&](int col, int row, int q, std::uint8_t cost) {
    auto& now = most[static_cast<std::size_t>(row * cols_ + col)][static_cast<std::size_t>(q)];
    now = std::max(now, cost);
  });
  for (std::size_t i = 0; i < cells_.size(); ++i) {
    Cell& cell = cells_[i];
    for (std::size_t q = 0; q < 4; ++q) {
      if ((cell.wall >> q & 1) != 0) continue;  // 벽은 그대로 보이게
      cell.cost = std::max(cell.cost, most[i][q]);
      if (const auto color = core::cost_color(most[i][q])) cell.dots[q] = blend(cell.dots[q].value_or(core::palette::kFree), *color);
    }
  }
}

std::pair<int, int> DotMapPainter::to_dots(core::Point2 world) const {
  const core::Point2 s = viewport_.to_screen(world);
  return {static_cast<int>(std::floor(s.x)), static_cast<int>(std::floor(s.y))};
}

void DotMapPainter::braille_dot(int x, int y, core::Color color) {
  Cell* cell = at(x >= 0 ? x / 2 : -1, y >= 0 ? y / 4 : -1);
  if (cell == nullptr || cell->skip) return;
  cell->glyph.clear();
  cell->solid = 0;
  cell->braille |= braille_bit(x % 2, y % 4);
  cell->over = color;
}

void DotMapPainter::line(core::Point2 a, core::Point2 b, core::Color color, double) {
  // 화면 밖으로 나가는 긴 선은 화면 (조금 넉넉히) 에 걸리는 곳만
  core::Point2 p = viewport_.to_screen(a), q = viewport_.to_screen(b);
  double from = 0.0, to = 1.0;
  const auto clip = [&](double start, double delta, double limit) {
    if (delta == 0.0) return start >= 0.0 && start < limit;
    double t0 = -start / delta, t1 = (limit - start) / delta;
    if (t0 > t1) std::swap(t0, t1);
    from = std::max(from, t0), to = std::min(to, t1);
    return from <= to;
  };
  const double dx = q.x - p.x, dy = q.y - p.y;
  if (!clip(p.x, dx, cols_ * 2.0) || !clip(p.y, dy, rows_ * 4.0)) return;
  const int steps = std::max(1, static_cast<int>(std::ceil(std::max(std::abs(dx), std::abs(dy)) * (to - from))));
  for (int i = 0; i <= steps; ++i) {
    const double t = from + (to - from) * i / steps;
    braille_dot(static_cast<int>(std::floor(p.x + dx * t)), static_cast<int>(std::floor(p.y + dy * t)), color);
  }
}

void DotMapPainter::polygon(std::span<const core::Point2> points, core::Color stroke, std::optional<core::Color> fill) {
  if (points.size() < 2) return;
  if (fill && points.size() >= 3) {
    for (int row = 0; row < rows_; ++row) {
      for (int col = 0; col < cols_; ++col) {
        Cell& cell = *at(col, row);
        for (int q = 0; q < 4; ++q) {
          if ((cell.wall >> q & 1) != 0 || !inside(points, middle(viewport_, col, row, q))) continue;
          auto& dot = cell.dots[static_cast<std::size_t>(q)];
          dot = blend(dot.value_or(core::palette::kFree), *fill);
        }
      }
    }
  }
  for (std::size_t i = 0; i < points.size(); ++i) line(points[i], points[(i + 1) % points.size()], stroke, 1.0);
}

void DotMapPainter::put(int col, int row, const std::string& glyph, core::Color color) {
  Cell* cell = at(col, row);
  if (cell == nullptr || cell->skip) return;
  if (cell->solid != 0) color = {255, 255, 255};  // 화살표 위의 이름은 같은 색이라 묻힌다
  cell->glyph = glyph;
  cell->braille = cell->solid = 0;
  cell->over = color;
}

void DotMapPainter::dot(core::Point2 at_world, core::Color color, double radius) {
  const auto [x, y] = to_dots(at_world);
  if (radius < 1.5) braille_dot(x, y, color);
  else if (x >= 0 && y >= 0) put(x / 2, y / 4, "●", color);
}

// 축 + 화살촉, 자리가 한가운데. 색 점마다 덮인 만큼 바탕과 섞는다 — 가장자리가 부드러워 어느 각도든 화살표로 보인다
//   (화살표 글자는 여덟 방향뿐이고, 점자는 성겨서 흩어지고, 섞지 않은 1/4 블록은 덩어리가 된다)
void DotMapPainter::arrow(core::Pose2 pose, double length, core::Color color) {
  const core::Point2 at_dot = viewport_.to_screen(pose.point());
  const core::Point2 c{std::floor(at_dot.x) + 0.5, std::floor(at_dot.y / 2.0) * 2.0 + 1.0};  // 색 점의 가운데로: 걸치면 축이 두 줄로 흐려진다
  const double cosine = std::cos(pose.yaw), sine = std::sin(pose.yaw), tip = 1.3 * length;
  const auto inside = [&](double x, double y) {  // 화면 단위, 자리에서 잰 것 (아래가 +)
    const double ahead = (x * cosine - y * sine) / length, side = std::abs(x * sine + y * cosine) / length;
    return ahead < 0.3 ? ahead > -1.0 && side < 0.1 : side < (1.3 - ahead) * 0.6;
  };
  const auto first = [&](double at) { return std::max(0, static_cast<int>(std::floor(at - tip))); };
  for (int y = first(c.y) / 2; y * 2 < std::min(c.y + tip, rows_ * 4.0); ++y) {
    for (int x = first(c.x); x < std::min(c.x + tip, cols_ * 2.0); ++x) {
      Cell& cell = *at(x / 2, y / 2);
      if (cell.skip) continue;
      int covered = 0;  // 색 점 (1×2) 안의 32 곳 중 든 곳
      for (int i = 0; i < 32; ++i) covered += inside(x + (i % 4 + 0.5) / 4.0 - c.x, y * 2.0 + (i / 4 + 0.5) / 4.0 - c.y) ? 1 : 0;
      if (covered == 0) continue;
      const int q = y % 2 * 2 + x % 2;
      core::Color part = color;
      part.a = static_cast<std::uint8_t>(std::min(255, 255 * covered / 26));
      auto& dot = cell.dots[static_cast<std::size_t>(q)];
      dot = blend(dot.value_or(core::palette::kFree), part);
      if (covered < 14) continue;
      cell.solid = static_cast<std::uint8_t>(cell.solid | 1U << q);
      cell.wall = static_cast<std::uint8_t>(cell.wall & ~(1U << q));
      cell.glyph.clear();
      cell.braille = 0;
      cell.over = color;
    }
  }
}

void DotMapPainter::text(core::Point2 at_world, std::string_view label, core::Color color) {
  const auto [x, y] = to_dots(at_world);
  if (x < 0 || y < 0) return;
  int col = x / 2 + 1;
  const int row = y / 4;
  for (const auto& glyph : ftxui::Utf8ToGlyphs(std::string(label))) {
    if (glyph.empty()) continue;
    const int width = std::max(1, ftxui::string_width(glyph));
    if (at(col, row) == nullptr || at(col + width - 1, row) == nullptr) return;
    at(col, row)->skip = false;
    put(col, row, glyph, color);
    for (int extra = 1; extra < width; ++extra) at(col + extra, row)->skip = true;
    col += width;
  }
}

void DotMapPainter::crosshair(core::Color color) {
  if (at(cols_ / 2, rows_ / 2)->solid == 0) put(cols_ / 2, rows_ / 2, "┼", color);  // 화살표 위에는 안 그린다: 그 자리는 화살표가 말한다
}

ftxui::Element DotMapPainter::element() const {
  // 16 색에서는 섞은 회색이 빈 곳과 같은 색으로 떨어진다 — 섞지 않고 모름으로
  const bool coarse = ftxui::Terminal::ColorSupport() == ftxui::Terminal::Color::Palette16;
  CellGrid grid(cols_, rows_);
  for (int row = 0; row < rows_; ++row) {
    for (int col = 0; col < cols_; ++col) {
      const Cell& cell = cells_[static_cast<std::size_t>(row * cols_ + col)];
      GridCell& out = *grid.at(col, row);
      if (cell.skip) {
        out.glyph.clear();
        continue;
      }
      const bool block = cell.solid != 0 && (coarse || colorless());  // 섞은 색을 못 내면 모양으로
      const bool covered = cell.braille != 0 || block || !cell.glyph.empty();
      if (covered) {
        out.glyph = block ? quarter_blocks(cell.solid) : cell.braille != 0 ? braille_glyph(cell.braille) : cell.glyph;
        out.fg = to_color(cell.over);
      }
      if (colorless()) {
        out.inverted = covered && cell.wall != 0;
        if (!covered) out.glyph = plain(cell);
        continue;
      }
      ColorDots dots = cell.dots;
      if (coarse && cell.unknown != 0) {
        const bool shared = covered || cell.wall != 0;  // 벽 · 겹침과 한 글자를 쓰면 남은 색은 하나뿐이다
        for (unsigned q = 0; q < 4; ++q) {
          if ((cell.wall >> q & 1U) == 0 && dots[q] && (shared || (cell.unknown >> q & 1U) != 0)) dots[q] = core::palette::kUnknown;
        }
      }
      if (covered) {
        const auto under = cell.wall != 0 ? core::palette::kOccupied : color_cell(dots, 15).bg;  // 벽이 조금이라도 있으면 벽, 없으면 네 점의 평균
        if (under) out.bg = to_color(*under);
        continue;
      }
      if (cell.wall == 15) {  // 글자로도 벽이다 (복사 · 시험이 읽는다)
        out.glyph = "█";
        out.fg = out.bg = to_color(core::palette::kOccupied);
        continue;
      }
      const ColorCell color = color_cell(dots, cell.wall);
      out.glyph = color.glyph;
      if (color.fg) out.fg = to_color(*color.fg);
      if (color.bg) out.bg = to_color(*color.bg);
    }
  }
  return grid.element();
}

// 색 없이: 벽 = 꽉 찬 모양, 치명 비용 = ▒, 모름 = ░, 팽창 비용 = ·, 빈 곳 = 빈칸
const char* DotMapPainter::plain(const Cell& cell) {
  if (cell.wall != 0) {
    if (cell.wall == 15 || cell.unknown != 0) return "█";  // 벽 옆의 모름은 빈칸으로 두지 않는다
    ColorDots only;
    for (unsigned q = 0; q < 4; ++q) {
      if ((cell.wall >> q & 1U) != 0) only[q] = core::palette::kOccupied;
    }
    return color_cell(only).glyph;
  }
  if (cell.cost >= core::CostGrid::kLethal) return "▒";
  if (cell.unknown != 0) return "░";
  return cell.cost > 0 ? "·" : " ";
}

}  // namespace srf_viz::tui
