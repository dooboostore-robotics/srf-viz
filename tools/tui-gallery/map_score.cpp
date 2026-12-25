#include "map_score.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

#include <ftxui/screen/screen.hpp>

#include "srf_viz/tui/style.hpp"

namespace srf_viz::tui {

namespace {
struct Plane {
  int width, height;
  std::vector<char> on;
  [[nodiscard]] bool at(int x, int y) const { return x >= 0 && y >= 0 && x < width && y < height && on[static_cast<std::size_t>(y * width + x)] != 0; }
};

// 네 방향으로 이어진 가장 큰 덩어리만 남긴다
Plane largest(const Plane& in) {
  Plane out{in.width, in.height, std::vector<char>(in.on.size(), 0)};
  std::vector<int> mark(in.on.size(), 0);
  int best = 0, label = 0;
  std::size_t most = 0;
  for (std::size_t start = 0; start < in.on.size(); ++start) {
    if (in.on[start] == 0 || mark[start] != 0) continue;
    ++label;
    std::vector<std::size_t> todo{start};
    mark[start] = label;
    std::size_t count = 0;
    while (!todo.empty()) {
      const std::size_t i = todo.back();
      todo.pop_back();
      ++count;
      const int x = static_cast<int>(i) % in.width, y = static_cast<int>(i) / in.width;
      for (const auto [dx, dy] : {std::array{1, 0}, std::array{-1, 0}, std::array{0, 1}, std::array{0, -1}}) {
        if (!in.at(x + dx, y + dy)) continue;
        const auto next = static_cast<std::size_t>((y + dy) * in.width + x + dx);
        if (mark[next] != 0) continue;
        mark[next] = label;
        todo.push_back(next);
      }
    }
    if (count > most) most = count, best = label;
  }
  for (std::size_t i = 0; i < mark.size(); ++i) out.on[i] = best != 0 && mark[i] == best ? 1 : 0;
  return out;
}
}  // namespace

MapScore map_score(const core::MapGrid& grid, const core::Viewport& viewport, const ftxui::Element& drawn, int cols, int rows, int dot_height) {
  static constexpr std::array<const char*, 16> kQuad = {" ", "▘", "▝", "▀", "▖", "▌", "▞", "▛", "▗", "▚", "▐", "▜", "▄", "▙", "▟", "█"};
  ftxui::Screen screen(cols, rows);
  ftxui::Render(screen, drawn);
  Plane wall{cols * 2, rows * 2, std::vector<char>(static_cast<std::size_t>(cols * rows * 4), 0)};
  Plane open = wall, clear = wall;
  const auto black = to_color(core::palette::kOccupied), dark = to_color(core::palette::kUnknown), white = to_color(core::palette::kFree);
  std::size_t inked = 0;
  for (int row = 0; row < rows; ++row) {
    for (int col = 0; col < cols; ++col) {
      const ftxui::Pixel& pixel = screen.PixelAt(col, row);
      unsigned bits = 0;
      while (bits < 16 && pixel.character != kQuad[bits]) ++bits;
      if (bits == 16) bits = 0;  // 겹친 점 (점자 · ●): 지도는 바탕색뿐이다
      for (int q = 0; q < 4; ++q) {
        const auto color = (bits >> q & 1U) != 0 ? pixel.foreground_color : pixel.background_color;
        const auto i = static_cast<std::size_t>((row * 2 + q / 2) * cols * 2 + col * 2 + q % 2);
        wall.on[i] = color == black;
        open.on[i] = color != black && color != dark && color != ftxui::Color();
        clear.on[i] = color == white;
        inked += wall.on[i] != 0;
      }
    }
  }

  const auto& frame = grid.frame();
  const int width = frame.width(), height = frame.height();
  Plane free{width, height, std::vector<char>(static_cast<std::size_t>(width * height), 0)};
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) free.on[static_cast<std::size_t>(y * width + x)] = grid.cell(0, x, y) == core::Cell::Free;
  }
  free = largest(free);
  open = largest(open);

  MapScore score;
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const core::Point2 s = viewport.to_screen(frame.center(x, y));
      const int dx = static_cast<int>(std::floor(s.x)), dy = static_cast<int>(std::floor(s.y / dot_height));
      if (dx < 0 || dy < 0 || dx >= wall.width || dy >= wall.height) continue;
      if (grid.cell(0, x, y) == core::Cell::Occupied) {
        ++score.walls;
        score.lost += !wall.at(dx, dy);
      } else if (grid.cell(0, x, y) == core::Cell::Unknown) {
        ++score.unknown;
        score.hidden += clear.at(dx, dy);
      } else if (free.at(x, y)) {
        ++score.rooms;
        score.cut_off += !wall.at(dx, dy) && !open.at(dx, dy);  // 두꺼워진 벽에 덮인 칸은 ink 가 센다
      }
    }
  }
  const double dot_area = viewport.scale() * viewport.scale() * dot_height;
  if (score.walls > 0) score.ink = static_cast<double>(inked) * dot_area / (score.walls * frame.resolution() * frame.resolution());
  return score;
}

}  // namespace srf_viz::tui
