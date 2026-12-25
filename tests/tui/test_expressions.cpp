// 터미널 표현 부품: 정보를 잃지 않는다 — 벽 · 통로 · 숫자 · 색 없음 · ASCII · 한글 폭 · 가만한 화면은 0 바이트
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <thread>

#include <ftxui/screen/screen.hpp>
#include <ftxui/screen/string.hpp>
#include <ftxui/screen/terminal.hpp>

#include "map_score.hpp"
#include "srf_viz/core/presentation/change_glow.hpp"
#include "srf_viz/tui/frame_patch.hpp"
#include "srf_viz/tui/painter/dot_canvas.hpp"
#include "srf_viz/tui/painter/dot_map_painter.hpp"
#include "srf_viz/tui/painter/tui_map_painter.hpp"
#include "srf_viz/tui/views/big_number.hpp"
#include "srf_viz/tui/views/charts.hpp"
#include "srf_viz/tui/views/list_views.hpp"
#include "srf_viz/tui/views/panel.hpp"
#include "srf_viz/tui/views/spinner.hpp"
#include "support/check.hpp"

using namespace srf_viz;
using namespace std::chrono_literals;
using core::Tone;
using Clock = std::chrono::steady_clock;

namespace {
constexpr double kUnknown = std::numeric_limits<double>::quiet_NaN();

ftxui::Screen draw(const ftxui::Element& element, int width, int height) {
  ftxui::Terminal::SetColorSupport(ftxui::Terminal::Color::TrueColor);
  ftxui::Screen screen(width, height);
  ftxui::Render(screen, element);
  return screen;
}

std::string row_text(const ftxui::Screen& screen, int y) {
  std::string row;
  for (int x = 0; x < screen.dimx(); ++x) row += screen.PixelAt(x, y).character;
  return row;
}

std::string all_text(const ftxui::Screen& screen) {
  std::string out;
  for (int y = 0; y < screen.dimy(); ++y) out += row_text(screen, y) + "\n";
  return out;
}

bool has(const std::string& text, std::string_view part) { return text.find(part) != std::string::npos; }

core::MapGrid grid_of(const std::vector<std::string>& rows, double resolution) {  // '#' 벽 · '.' 빈 곳 · ' ' 모름, 첫 줄이 위
  srf_engine::msgs::OccupancyGrid grid;
  grid.info.width = static_cast<std::uint32_t>(rows[0].size());
  grid.info.height = static_cast<std::uint32_t>(rows.size());
  grid.info.resolution = resolution;
  grid.info.origin.orientation.w = 1.0;
  for (auto row = rows.rbegin(); row != rows.rend(); ++row) {
    for (char c : *row) grid.data.push_back(c == '#' ? 100 : c == '.' ? 0 : -1);
  }
  return core::MapGrid(grid);
}

// 두 방 사이의 한 칸짜리 벽과 네 칸짜리 문, 비스듬한 벽
std::vector<std::string> two_rooms(int width, int height) {
  std::vector<std::string> rows(static_cast<std::size_t>(height), std::string(static_cast<std::size_t>(width), '.'));
  for (int x = 0; x < width; ++x) rows.front()[static_cast<std::size_t>(x)] = rows.back()[static_cast<std::size_t>(x)] = '#';
  for (int y = 0; y < height; ++y) {
    auto& row = rows[static_cast<std::size_t>(y)];
    row.front() = row.back() = '#';
    if (y < height / 2 - 2 || y >= height / 2 + 2) row[static_cast<std::size_t>(width / 2)] = '#';
    if (y > 5 && y < height / 3) row[static_cast<std::size_t>(y + 5)] = '#';
  }
  return rows;
}

template <class Painter>
tui::MapScore score(const core::MapGrid& grid, double scale, int cols, int rows, int dot_height, ftxui::Terminal::Color colors = ftxui::Terminal::Color::TrueColor, bool scan = false) {
  ftxui::Terminal::SetColorSupport(colors);
  core::Viewport view;
  view.resize(cols * 2.0, rows * 2.0 * dot_height);
  view.set_scale(scale);
  view.center_on(grid.frame().bounds().center());
  Painter painter(view, cols, rows);
  painter.grid(grid);
  for (int y = 0; scan && y < grid.frame().height(); ++y) {  // 스캔은 벽마다 맞는다
    for (int x = 0; x < grid.frame().width(); ++x) {
      if (grid.cell(0, x, y) == core::Cell::Occupied) painter.dot(grid.frame().center(x, y), core::palette::kScan, 1.0);
    }
  }
  return tui::map_score(grid, view, painter.element(), cols, rows, dot_height);
}

// 부품 하나씩, 같은 값 · 주어진 시각으로 (움직이는 것이 섞이지 않은 것만)
std::map<std::string, std::function<ftxui::Element()>> still_parts() {
  static const std::vector<double> values = {1, 2, 3, 0, kUnknown, 5, 4, 3};
  static core::FilterList list = [] {
    core::FilterList l;
    l.set_items({"camera/color/image_raw", "camera/depth/image_rect_raw", "scan", "한글 토픽"});
    l.set_query("cam im");
    return l;
  }();
  return {
      {"big", [] { return tui::big_number("12.5", Tone::Good); }},
      {"trace", [] { return tui::trace(values, 30, 5, Tone::Info); }},
      {"columns", [] { return tui::column_chart(values, 30, 5, Tone::Info); }},
      {"heat", [] { return tui::heat_strip(values, 30, 5.0); }},
      {"radar", [] { return tui::radar({{1, 0}, {0, 1}}, 30, 10, 3.0); }},
      {"tank", [] { return tui::tank(0.4, 30, 6, false); }},
      {"panel", [] { return tui::panel({.title = "지도", .note = "3/5", .focused = true, .progress = 0.6}, ftxui::text("본문")); }},
      {"tasks", [] { return tui::task_list({{"저장", core::TaskState::Done, 1.2}, {"면 만들기", core::TaskState::Failed, 0.4, "자리 없음"}, {"끝"}}, 34); }},
      {"filter", [] { return tui::filter_list(list, 34, 6, true, "치면 걸러집니다", "없음"); }},
      {"route", [] { return tui::route_map({{"map", "", "map"}, {"odom", "map", "odom"}, {"base", "odom", "base", "3 ms"}, {"scan", "base", "scan"}, {"w", "base", "바퀴", {}, Tone::Dim}}, 34, 8); }},
  };
}
}  // namespace

// 한 칸 벽 · 문 · 비스듬한 벽 · 흩어진 모르는 칸
core::MapGrid speckled_rooms() {
  auto rows = two_rooms(121, 90);
  for (std::size_t y = 0; y < rows.size(); ++y) {
    for (std::size_t x = 0; x < rows[y].size(); ++x) {
      if (rows[y][x] == '.' && (x * 7 + y * 13) % 17 == 0) rows[y][x] = ' ';
    }
  }
  return grid_of(rows, 0.05);
}

TEST(map_loses_no_wall_and_never_calls_unknown_free) {
  const auto grid = speckled_rooms();
  using Colors = ftxui::Terminal::Color;
  int before_lost = 0, before_hidden = 0;
  for (double scale : {0.011, 0.03, 0.05, 0.0637, 0.071, 0.099, 0.1, 0.127, 0.19, 0.31}) {
    for (Colors colors : {Colors::TrueColor, Colors::Palette256, Colors::Palette16}) {
      const auto s = score<tui::DotMapPainter>(grid, scale, 100, 40, 2, colors);
      CHECK(s.walls > 0 && s.unknown > 0);
      CHECK(s.lost == 0);
      CHECK(s.hidden == 0);
    }
    const auto old = score<tui::TuiMapPainter>(grid, scale, 100, 40, 1);
    before_lost += old.lost, before_hidden += old.hidden;
  }
  CHECK(before_lost > 0 && before_hidden > 0);  // 옛 그림은 둘 다 잃는다 (이 시험이 그것을 잡는다)
  ftxui::Terminal::SetColorSupport(Colors::TrueColor);
}

TEST(map_keeps_the_door_open) {
  // 문 20 cm. 문이 색 점 둘보다 넓은 배율에서는 두 방이 이어져 보인다
  const auto grid = grid_of(two_rooms(121, 90), 0.05);
  for (double scale : {0.02, 0.03, 0.05, 0.06}) {
    const auto s = score<tui::DotMapPainter>(grid, scale, 160, 60, 2);
    if (s.cut_off != 0) std::printf("  %.3f m: 끊김 %d / %d\n", scale, s.cut_off, s.rooms);
    CHECK(s.rooms > 500);
    CHECK(s.cut_off == 0);
  }
  // 스캔 점이 앉은 벽 글자는 통째로 벽이다: 문이 글자 둘 (높이 = 배율 × 4) 만큼 넓으면 그래도 열려 보인다
  for (double scale : {0.015, 0.02, 0.025, 0.03, 0.05, 0.06}) {
    const auto s = score<tui::DotMapPainter>(grid, scale, 240, 90, 2, ftxui::Terminal::Color::TrueColor, true);
    std::printf("  스캔을 얹고 %.3f m (글자 높이 %.0f cm, 문 20 cm): 벽 사라짐 %d · 끊김 %d / %d\n", scale, scale * 400, s.lost, s.cut_off, s.rooms);
    CHECK(s.lost == 0);
    if (scale <= 0.025) CHECK(s.cut_off == 0);
  }
}

TEST(map_and_strip_read_without_color) {
  ftxui::Terminal::SetColorSupport(ftxui::Terminal::Color::Palette1);
  // 벽과 모르는 칸이 든 글자는 빈칸이 아니다. 빈 곳은 빈칸이다
  const auto grid = speckled_rooms();
  core::Viewport view;
  view.resize(200, 160);
  view.set_scale(0.0637);
  view.center_on(grid.frame().bounds().center());
  tui::DotMapPainter painter(view, 100, 40);
  painter.grid(grid);
  ftxui::Screen screen(100, 40);
  ftxui::Render(screen, painter.element());
  int blank = 0;
  for (int y = 0; y < 40; ++y) {
    for (int x = 0; x < 100; ++x) blank += screen.PixelAt(x, y).character == " ";
  }
  CHECK(blank > 100);
  for (int iy = 0; iy < grid.frame().height(); ++iy) {
    for (int ix = 0; ix < grid.frame().width(); ++ix) {
      const auto s = view.to_screen(grid.frame().center(ix, iy));
      if (grid.cell(0, ix, iy) == core::Cell::Free || s.x < 0 || s.y < 0 || s.x >= 200 || s.y >= 160) continue;
      CHECK(screen.PixelAt(static_cast<int>(s.x) / 2, static_cast<int>(s.y) / 4).character != " ");
    }
  }
  ftxui::Screen strip(4, 1);
  ftxui::Render(strip, tui::heat_strip({1, 8}, 4, 8.0));
  CHECK(strip.PixelAt(2, 0).character == "▁" && strip.PixelAt(3, 0).character == "█");  // 높이가 값이다
  ftxui::Terminal::SetColorSupport(ftxui::Terminal::Color::TrueColor);
}

TEST(map_dots_are_square) {
  // 정사각형 방이 정사각형으로: 점자 점은 글자 칸 (1:2) 의 가로 1/2 · 세로 1/4
  core::Viewport view;
  view.resize(80, 80);  // 40 × 20 글자
  view.set_scale(0.1);
  const auto a = view.to_screen({-1.0, 1.0}), b = view.to_screen({1.0, -1.0});
  CHECK(std::abs((b.x - a.x) / 2.0 * 1.0 - (b.y - a.y) / 4.0 * 2.0) < 1e-9);
}

TEST(overlay_dots_never_hide_a_wall) {
  const auto grid = grid_of(two_rooms(60, 40), 0.05);
  core::Viewport view;
  view.resize(80, 80);
  view.fit(grid.frame().bounds());
  tui::DotMapPainter painter(view, 40, 20);
  painter.grid(grid);
  const auto plain = draw(painter.element(), 40, 20);
  painter.line({0.1, 1.9}, {2.9, 0.1}, core::palette::kPlan, 1.0);  // 벽들을 가로지르는 길
  const auto over = draw(painter.element(), 40, 20);
  const auto black = tui::to_color(core::palette::kOccupied);
  int crossed = 0;
  for (int y = 0; y < 20; ++y) {
    for (int x = 0; x < 40; ++x) {
      const auto &p = plain.PixelAt(x, y), &o = over.PixelAt(x, y);
      if (p.character == o.character) continue;
      const bool wall = p.background_color == black || (p.character != " " && p.foreground_color == black);
      if (!wall) continue;
      ++crossed;
      CHECK(o.background_color == black);
    }
  }
  CHECK(crossed > 0);
}

TEST(arrow_shows_every_heading) {
  // 색이 없어도 어느 각도든: 자리가 칠해져 있고 (십자선이 덮지 않는다), 넓은 화살촉은 앞에만 있다
  ftxui::Terminal::SetColorSupport(ftxui::Terminal::Color::Palette1);
  core::Viewport view;
  view.resize(160, 160);
  for (int degree = 0; degree < 360; degree += 10) {
    const double yaw = degree * M_PI / 180.0, length = 30.0;
    tui::DotMapPainter painter(view, 80, 40);
    painter.arrow({0.0, 0.0, yaw}, length, core::palette::kRobot);
    painter.crosshair(core::palette::kCursor);
    ftxui::Screen screen(80, 40);
    ftxui::Render(screen, painter.element());
    const auto painted = [&](double ahead, double side) {
      const double x = 80.0 + length * (ahead * std::cos(yaw) - side * std::sin(yaw)), y = 80.0 - length * (ahead * std::sin(yaw) + side * std::cos(yaw));
      const std::string& glyph = screen.PixelAt(static_cast<int>(x) / 2, static_cast<int>(y) / 4).character;
      return glyph != " " && glyph != "┼";
    };
    CHECK(painted(0.0, 0.0));
    CHECK(painted(0.45, 0.35) && painted(0.45, -0.35));
    CHECK(!painted(-0.45, 0.35) && !painted(-0.45, -0.35));
  }
  ftxui::Terminal::SetColorSupport(ftxui::Terminal::Color::TrueColor);
}

TEST(color_cell_keeps_two_colors_and_walls_exactly) {
  const core::Color a{10, 20, 30}, b{200, 100, 0};
  const auto two = tui::color_cell({a, b, b, a});
  CHECK(std::string(two.glyph) == "▚" || std::string(two.glyph) == "▞");
  CHECK((two.fg == a && two.bg == b) || (two.fg == b && two.bg == a));
  // 벽 한 점은 색이 비슷해도 제 모양으로
  const auto wall = tui::color_cell({a, core::Color{11, 21, 31}, b, b}, 1);
  CHECK(std::string(wall.glyph) == "▘");
  CHECK(wall.fg == a);
  // 터미널 바탕은 글자색이 될 수 없다
  const auto edge = tui::color_cell({std::nullopt, a, std::nullopt, a});
  CHECK(std::string(edge.glyph) == "▐" && edge.fg == a && !edge.bg);
}

TEST(still_parts_write_nothing) {
  // 값이 그대로면 시각이 흘러도 터미널로 한 바이트도 안 간다 (ssh)
  for (const auto& [name, part] : still_parts()) {
    const auto before = draw(part(), 34, 12);
    std::this_thread::sleep_for(1ms);
    const std::string patch = tui::frame_patch(&before, draw(part(), 34, 12));
    if (!patch.empty()) std::printf("  %s\n", name.c_str());
    CHECK(patch.empty());
  }
  // 멈춘 물은 시각을 안 본다, 하는 중인 일만 돈다
  const auto t = Clock::time_point(10s);
  const auto frame = [](ftxui::Element e) { return all_text(draw(e, 30, 6)); };
  CHECK(frame(tui::tank(0.4, 30, 6, false, t)) == frame(tui::tank(0.4, 30, 6, false, t + 1700ms)));
  CHECK(frame(tui::tank(0.4, 30, 6, true, t)) != frame(tui::tank(0.4, 30, 6, true, t + 1700ms)));
  const std::vector<core::TaskStep> done = {{"저장", core::TaskState::Done, 1.0}}, running = {{"저장", core::TaskState::Running, 1.0}};
  CHECK(frame(tui::task_list(done, 30, t)) == frame(tui::task_list(done, 30, t + 500ms)));
  CHECK(frame(tui::task_list(running, 30, t)) != frame(tui::task_list(running, 30, t + 500ms)));
}

TEST(parts_use_only_glyphs_the_terminal_draws) {
  // 상자 · 블록 · 점자 (터미널이 직접 그린다) 와 이미 쓰던 글자만 — 글꼴에 없을 수 있는 글자 (sextant · octant · ◉ ◷) 를 못 들이게
  static const std::set<std::string> kUsed = {"●", "○", "◐", "◓", "◑", "◒", "✓", "✗", "❯", "…", "·", "▲"};
  std::string glyphs;
  for (const auto& [name, part] : still_parts()) glyphs += all_text(draw(part(), 34, 12));
  for (auto busy : {tui::Busy::Connecting, tui::Busy::Searching, tui::Busy::Saving, tui::Busy::Waiting}) {
    for (int i = 0; i < 12; ++i) {
      const std::string frame = tui::spinner(busy, Clock::time_point(200ms * i));
      CHECK(ftxui::string_width(frame) == tui::kSpinnerWidth);
      glyphs += frame;
    }
  }
  for (const auto& glyph : ftxui::Utf8ToGlyphs(glyphs)) {
    if (glyph.size() < 3 || ftxui::string_width(glyph) == 2) {  // ASCII · 한글
      CHECK(glyph.size() != 2 || glyph == "·");
      continue;
    }
    const auto c = static_cast<unsigned>((glyph[0] & 0x0F) << 12 | (glyph[1] & 0x3F) << 6 | (glyph[2] & 0x3F));
    const bool drawn = (c >= 0x2500 && c < 0x25A0) || (c >= 0x2800 && c < 0x2900);
    if (!drawn && kUsed.count(glyph) == 0) std::printf("  %s\n", glyph.c_str());
    CHECK(glyph.size() == 3 && (drawn || kUsed.count(glyph) != 0));
  }
}

TEST(big_number_is_readable) {
  const auto screen = draw(tui::big_number("10", Tone::Good), tui::big_number_width("10"), tui::kBigRows);
  CHECK(row_text(screen, 0) == "▄█ ▄▀▀▄");
  CHECK(row_text(screen, 1) == " █ █  █");
  CHECK(row_text(screen, 2) == " █ ▀▄▄▀");
  std::set<std::string> shapes;  // 열 숫자가 서로 다르다
  for (char c = '0'; c <= '9'; ++c) shapes.insert(all_text(draw(tui::big_number(std::string(1, c)), 4, 3)));
  CHECK(shapes.size() == 10);
}

TEST(trace_goes_flat_when_the_value_stops) {
  const auto screen = draw(tui::trace({5, 5, 5, 5, 0, 0, kUnknown, kUnknown}, 4, 3, Tone::Good), 4, 3);
  CHECK(row_text(screen, 0) != "    ");
  CHECK(screen.PixelAt(3, 2).character == tui::braille_glyph(0xC0));  // 바닥의 두 점
  CHECK(screen.PixelAt(3, 2).foreground_color == tui::tone_color(Tone::Error));
  CHECK(screen.PixelAt(3, 0).character == " ");
}

TEST(panel_puts_title_and_note_in_the_border) {
  const auto screen = draw(tui::panel({.title = "지도", .note = "0.05 m"}, ftxui::text("x")), 24, 3);
  const std::string top = row_text(screen, 0);
  CHECK(has(top, "╭─ 지도 ─") && has(top, "─ 0.05 m ─╮"));
  CHECK(ftxui::string_width(top) == 24);
  // 좁으면 제목이 잘리고 숫자는 남는다. 줄은 안 밀린다
  const std::string narrow = row_text(draw(tui::panel({.title = "아주 긴 제목의 지도", .note = "42%"}, ftxui::text("x")), 14, 3), 0);
  CHECK(has(narrow, "42%"));
  CHECK(ftxui::string_width(narrow) == 14);
  // 테두리 진행: 반이면 테두리의 반이 굵다
  const std::string half = all_text(draw(tui::panel({.progress = 0.5}, ftxui::text("")), 10, 4));
  int thick = 0;
  for (const auto& g : ftxui::Utf8ToGlyphs(half)) thick += g == "━" || g == "┃";
  CHECK(thick == 10);  // 둘레 24 의 반에서 모서리 둘을 뺀 것
}

TEST(focus_and_state_show_without_color) {
  const auto look = tui::TerminalLook{.ascii = false, .color = false};
  const auto text = [&](ftxui::Element e) { return tui::frame_patch(nullptr, draw(e, 34, 6), look); };
  CHECK(text(tui::panel({.title = "지도", .focused = true}, ftxui::text(""))) != text(tui::panel({.title = "지도"}, ftxui::text(""))));
  core::FilterList list;
  list.set_items({"scan", "scan_raw"});
  const auto plain = text(tui::filter_list(list, 34, 4, true, "", ""));
  list.on_key(core::Key("down"));
  CHECK(plain != text(tui::filter_list(list, 34, 4, true, "", "")));
}

TEST(filter_list_narrows_and_keeps_the_choice) {
  core::FilterList list;
  list.set_items({"camera/color/image_raw", "camera/depth/image_rect_raw", "Cmd_vel", "scan"});
  for (const char* key : {"i", "m", "space", "c", "a", "m"}) CHECK(list.on_key(core::Key(key)));
  CHECK(list.shown().size() == 2);
  list.on_key(core::Key("down"));
  CHECK(list.selected() == "camera/depth/image_rect_raw");
  list.set_items({"camera/depth/image_rect_raw", "camera/zoom/image", "scan"});  // 목록이 바뀌어도 고른 것
  CHECK(list.selected() == "camera/depth/image_rect_raw");
  list.on_key(core::Key("ctrl+u"));
  CHECK(list.shown().size() == 3);
  CHECK(list.selected() == "camera/depth/image_rect_raw");
  list.set_query("zzz");
  CHECK(list.selected().empty());
  CHECK(!list.on_key(core::Key("enter")) && !list.on_key(core::Key("esc")));
  CHECK(has(all_text(draw(tui::filter_list(list, 30, 4, true, "", "맞는 것 없음"), 30, 4)), "0/3"));
}

TEST(route_map_shows_every_stop_once) {
  // 깊은 줄기는 곧게, 곁가지만 갈라진다
  const auto rows = core::route_rows({{"map", "", "map"}, {"odom", "map", "odom"}, {"base", "odom", "base"}, {"scan", "base", "scan"}, {"arm", "base", "arm"}, {"hand", "arm", "hand"}});
  CHECK(rows.size() == 6);
  std::map<std::string, std::size_t> depth;
  for (const auto& row : rows) depth[row.stop.id] = row.rails.size();
  CHECK(depth["map"] == 1 && depth["base"] == 1 && depth["hand"] == 1 && depth["scan"] == 3);
  // 고리 · 자기 자신 · 없는 부모 · 같은 이름 둘이어도 끝나고 하나도 안 빠진다
  const auto odd = core::route_rows({{"a", "b", "a"}, {"b", "a", "b"}, {"c", "c", "c"}, {"d", "none", "d"}, {"d", "", "d2"}});
  CHECK(odd.size() == 5);
  const std::string cut = all_text(draw(tui::route_map({{"1", "", "1"}, {"2", "1", "2"}, {"3", "2", "3"}, {"4", "3", "4"}}, 12, 3), 12, 3));
  CHECK(has(cut, "… +2"));
}

TEST(task_list_shows_time_reason_and_korean_width) {
  const auto screen = draw(tui::task_list({{"저장", core::TaskState::Done, 1.23}, {"면 만들기", core::TaskState::Failed, 0.4, "자리 없음"}, {"끝"}}, 30), 30, 3);
  CHECK(has(row_text(screen, 0), "✓ 저장 ·") && has(row_text(screen, 0), "1.2 s"));
  CHECK(has(row_text(screen, 1), "✗ 면 만들기 자리 없음") && has(row_text(screen, 1), "0.4 s"));
  CHECK(has(row_text(screen, 2), "· 끝"));
  for (int y = 0; y < 3; ++y) CHECK(ftxui::string_width(row_text(screen, y)) == 30);
}

TEST(change_glow_lights_only_real_changes) {
  core::ChangeGlow glow;
  const Clock::time_point t(10s);
  CHECK(!glow.fresh("a", "x", t));  // 처음 보는 값
  CHECK(!glow.fresh("a", "x", t + 1s));
  CHECK(glow.fresh("a", "y", t + 2s));
  CHECK(glow.fresh("a", "y", t + 2500ms));
  CHECK(!glow.fresh("a", "y", t + 3s));
}

TEST(tank_says_the_percent) {
  CHECK(has(all_text(draw(tui::tank(0.42, 20, 5, false), 20, 5)), "42%"));
  CHECK(has(all_text(draw(tui::tank(kUnknown, 20, 5, false), 20, 5)), " - "));
}
