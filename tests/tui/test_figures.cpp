// 작은 그림 (tui/views/figure_view) 과 바뀐 칸만 쓰기 (tui/frame_patch): 경계값 · 폭 · 한글 · 색 없는 터미널.
#include <chrono>
#include <cmath>
#include <limits>
#include <string>

#include <ftxui/dom/node.hpp>
#include <ftxui/screen/string.hpp>

#include "srf_viz/core/presentation/figure.hpp"
#include "srf_viz/core/trail.hpp"
#include "srf_viz/tui/frame_patch.hpp"
#include "srf_viz/tui/views/figure_view.hpp"
#include "support/check.hpp"

using namespace srf_viz;
using namespace srf_viz::tui;
using namespace std::chrono_literals;

namespace {
constexpr double kNan = std::numeric_limits<double>::quiet_NaN();

std::string drawn(const core::Figure& figure, int width, FigureClock::time_point now = {}) {
  std::string out;
  for (const auto& span : figure_spans(figure, width, core::Tone::Normal, now)) out += span.text;
  return out;
}

ftxui::Screen screen_of(const ftxui::Element& element, int width, int height = 1) {
  ftxui::Screen screen(width, height);
  ftxui::Render(screen, element);
  return screen;
}

std::string row(const Lines& lines, std::size_t index, int width) {
  const auto screen = screen_of(LineColumns(lines).render(lines[index], width), width);
  std::string out;
  for (int x = 0; x < width; ++x) out += screen.PixelAt(x, 0).character;
  return out;
}
}  // namespace

TEST(figure_progress_edges) {
  CHECK(drawn(core::Progress{0.0}, 8) == "········");
  CHECK(drawn(core::Progress{0.5}, 8) == "████····");
  CHECK(drawn(core::Progress{0.5 + 1.0 / 64}, 8) == "████▏···");  // 1/8 칸까지
  CHECK(drawn(core::Progress{1.0}, 8) == "████████");
  CHECK(drawn(core::Progress{7.0}, 8) == "████████" && drawn(core::Progress{-3.0}, 8) == "········");
  CHECK(drawn(core::Progress{kNan}, 8) == "········");
  CHECK(drawn(core::Progress{0.0001}, 8) == "▏·······");  // 시작했으면 보이고
  CHECK(drawn(core::Progress{0.9999}, 8) == "███████▉");  // 끝나기 전엔 차지 않는다
  CHECK(core::percent(0.999) == "99%" && core::percent(1.0) == "100%" && core::percent(0.29) == "29%");
  CHECK(core::percent(kNan) == "-" && core::percent(-1.0) == "0%");
}

TEST(figure_spark_keeps_a_steady_flow_in_the_middle) {
  CHECK(core::spark({10, 10, 10, 0, 30}) == "▅▅▅▁█");
  CHECK(core::spark({}).empty() && core::spark({0, 0}) == "▁▁");
  CHECK(core::spark({-1, kNan, 5}) == "··▅");
  CHECK(core::spark({0, 50, 100}, 0, 100.0) == "▁▅█");
  CHECK(core::spark({1, 1, 100, 100}, 2) == "▅▅");  // 최근 2 개만 보고 맞춘다
  CHECK(drawn(core::Wave{{5}}, 6) == "·····▅");       // 새 값이 오른쪽
  CHECK((core::steps({3, 5, 5, 1}) == std::vector<double>{2, 0, -4}));  // 다시 시작 = 모름 (음수)
}

TEST(figure_flow_moves_and_keeps_its_width) {
  std::string before;
  for (int i = 0; i < 40; ++i) {
    const std::string now = drawn(core::Flow{}, 12, FigureClock::time_point(100ms * i));
    CHECK(ftxui::string_width(now) == 12);
    if (i > 0) CHECK(now != before || now == "············");
    before = now;
  }
}

TEST(figure_lights_and_journey) {
  using core::Tone;
  CHECK(drawn(core::Lights{{Tone::Normal, Tone::Dim, Tone::Error}}, 8) == "● ○ ●");
  CHECK(drawn(core::Lights{std::vector<Tone>(8, Tone::Normal)}, 8) == "●●●●●●●●");
  CHECK(drawn(core::Lights{std::vector<Tone>(20, Tone::Normal)}, 8) == "●●●●●●●…");
  CHECK(drawn(core::Lights{}, 8).empty());
  CHECK(drawn(core::Journey{0.0}, 8) == "●▸─────○");
  CHECK(drawn(core::Journey{0.5}, 9) == "━━━●▸───○");
  CHECK(drawn(core::Journey{1.0}, 8) == "━━━━━━━●");
  CHECK(drawn(core::Journey{kNan}, 8) == "───────○" && drawn(core::Journey{-1.0}, 8) == "●▸─────○");
}

TEST(figure_pulse_turns_only_while_values_arrive) {
  const FigureClock::time_point t{};
  CHECK(core::pulse(0.2, t) != core::pulse(0.2, t + 500ms));
  CHECK(core::pulse(5.0, t) == "○" && core::pulse(std::nullopt, t) == "○");
}

TEST(figure_columns_line_up_with_hangul_and_shrink) {
  const Lines lines = {{.text = "배터리", .figure = core::Progress{0.5}, .value = "50%", .note = "11.1 V"},
                       {.text = "CPU", .figure = core::Progress{1.0}, .value = "100%"},
                       {.text = "포트", .value = "/dev/ttyUSB0"},
                       {"그냥 글"}};
  CHECK(row(lines, 0, 40).starts_with("배터리  ██████"));  // 한글 = 두 칸
  CHECK(row(lines, 1, 40).starts_with("CPU     ██████"));
  CHECK(row(lines, 2, 40).starts_with("포트    /dev/ttyUSB0"));
  CHECK(row(lines, 3, 40).starts_with("그냥 글"));
  CHECK(row(lines, 0, 40).find(" 50%  11.1 V") != std::string::npos && row(lines, 1, 40).find("  100%") != std::string::npos);
  CHECK(row(lines, 0, 22).find("50%") != std::string::npos && row(lines, 0, 22).find("11.1") == std::string::npos);  // 덧글부터 빠진다
  CHECK(row(lines, 1, 11).starts_with("CPU"));  // 그림도 못 넣을 폭
  const Lines longest = {{.text = "아주 긴 한글 토픽 이름입니다", .figure = core::Wave{{1, 1}}, .value = "10Hz"}};
  CHECK(row(longest, 0, 30).find("…") != std::string::npos && row(longest, 0, 30).find("10Hz") != std::string::npos);
  const Lines waiting = {{.text = "발행자를 묻는 중", .figure = core::Flow{}}, {.text = "CPU", .figure = core::Progress{1.0}, .value = "100%"}};
  CHECK(row(waiting, 1, 40).starts_with("CPU  ██████"));  // 기다리는 문장이 남의 칸을 밀지 않는다
  CHECK(row(waiting, 0, 40).starts_with("발행자를 묻는 중  "));
  for (int width = 0; width < 60; ++width) {
    for (std::size_t i = 0; i < lines.size(); ++i) (void)row(lines, i, width);  // 어떤 폭에서도 죽지 않는다
  }
}

TEST(figure_side_columns_keep_the_name) {
  const Lines lines = {{.text = "○ scan", .figure = core::Wave{{5, 5}}, .value = "10Hz"}, {.text = "○ global_costmap/costmap", .figure = core::Wave{{5, 5}}, .value = "1.0Hz"}};
  const auto side = [&](std::size_t i, int width) {
    const auto screen = screen_of(LineColumns(lines, true).render(lines[i], width), width);
    std::string out;
    for (int x = 0; x < width; ++x) out += screen.PixelAt(x, 0).character;
    return out;
  };
  CHECK(side(0, 32) == "○ scan           ······▅▅   10Hz");
  CHECK(side(1, 32) == "○ global_costmap/costmap   1.0Hz");  // 이름이 길면 그림을 뺀다
  CHECK(side(1, 22) == "○ global_costm…  1.0Hz");
}

TEST(trail_samples_once_a_second_and_forgets) {
  core::Trail trail;
  const core::Trail::Clock::time_point t{};
  trail.sample(1, t), trail.sample(2, t + 500ms), trail.sample(3, t + 1s);
  CHECK((trail.values() == std::vector<double>{1, 3}));
  for (int i = 0; i < 100; ++i) trail.push(i);
  CHECK(trail.values().size() == core::Trail::kKeep && trail.values().back() == 99);
}

TEST(frame_patch_sends_only_changed_cells) {
  using namespace ftxui;
  const auto a = screen_of(text("abc 로봇 10") | bold, 20, 2);
  CHECK(frame_patch(&a, a).empty());
  CHECK(frame_patch(nullptr, a).starts_with("\x1b[?25l\x1b[0m\x1b[2J\x1b[1;1H"));
  const auto b = screen_of(text("abc 로봇 12") | bold, 20, 2);
  CHECK(frame_patch(&a, b) == "\x1b[1;11H\x1b[0;1m2\x1b[0m");
  // 두 칸 글자가 사라지면 뒤 칸까지 지운다
  const auto wide = screen_of(text("가"), 4), narrow = screen_of(text("x"), 4);
  CHECK(frame_patch(&wide, narrow) == "\x1b[1;1Hx ");
  CHECK(frame_patch(&narrow, wide) == "\x1b[1;1H가");
  CHECK(frame_patch(nullptr, screen_of(text("abc가"), 4)).ends_with("abc"));  // 한 칸 남은 줄 끝에 두 칸 글자는 안 찍는다
}

TEST(frame_patch_for_plain_terminals) {
  using namespace ftxui;
  CHECK(!TerminalLook::of("xterm-256color", "ko_KR.UTF-8").ascii && !TerminalLook::of("xterm", "C.utf8").ascii && !TerminalLook::of("xterm", "").ascii);
  CHECK(TerminalLook::of("xterm", "C").ascii && TerminalLook::of("dumb", "C.UTF-8").ascii);
  CHECK(!TerminalLook::of("dumb", "C").color && !TerminalLook::of("vt100", "C").color && TerminalLook::of("xterm", "C").color);
  const auto screen = screen_of(hbox({text("██▌·⣶") | color(Color::Red), text("●") | inverted}), 6);
  const std::string plain = frame_patch(nullptr, screen, {.ascii = true, .color = false});
  CHECK(plain.find("###..") != std::string::npos && plain.find("\x1b[0;7m*") != std::string::npos);
  CHECK(plain.find("31") == std::string::npos && plain.find("█") == std::string::npos);
}
