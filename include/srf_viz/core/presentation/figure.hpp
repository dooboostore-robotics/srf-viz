#pragma once
// 글 줄에 붙는 작은 그림의 값 (그리기는 화면이 자기 폭으로 — TUI 는 tui/views/figure_view). 뜻에 맞는 것 하나를 고른다:
//   Progress  끝을 아는 일 (배터리 · CPU · 메모리)     Flow    끝을 모르는 일 (응답을 기다린다) — 저절로 움직이는 것은 이것뿐
//   Graph     Wave 를 여러 줄로 크게 — 숫자가 있는 Wave 줄 아래에 덧붙인다 (graph_lines, line.hpp). 낮은 창에서는 빠진다
//   Wave      흐름이 중요한 값 (Hz · 지연 · 속도)      Lights  여럿의 켜짐 (●○)     Journey  목표로 가는 로봇
#include <chrono>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "srf_viz/core/tone.hpp"

namespace srf_viz::core {

struct Progress {
  double ratio = 0.0;  // 0..1 (밖이면 끝에 붙인다, NaN = 모름)
  friend bool operator==(const Progress&, const Progress&) = default;
};
struct Flow {
  friend bool operator==(const Flow&, const Flow&) = default;
};
struct Wave {
  std::vector<double> values;  // 오래된 것부터 (음수 · NaN = 모름)
  double top = 0.0;            // 맨 위 칸의 값. 0 = 저절로 (평소 값이 가운데)
  friend bool operator==(const Wave&, const Wave&) = default;
};
struct Lights {
  std::vector<Tone> lamps;  // Dim = 꺼짐 ○, 나머지 = 켜짐 ● (뜻의 색)
  friend bool operator==(const Lights&, const Lights&) = default;
};
struct Journey {
  double ratio = 0.0;  // 온 만큼 0..1 (NaN = 모름)
  friend bool operator==(const Journey&, const Journey&) = default;
};
struct Graph {
  std::vector<double> values;  // 오래된 것부터 (음수 · NaN = 모름, 모름 · 0 은 바닥의 납작한 선)
  int row = 0, rows = 3;       // 그래프의 몇째 줄인가
  friend bool operator==(const Graph&, const Graph&) = default;
};
using Figure = std::variant<std::monostate, Progress, Flow, Wave, Lights, Journey, Graph>;

// 최근 값의 물결 "▂▄▄█▁" — 값 하나에 한 칸, 최근 width 개 (0 = 모두), 모르는 값은 "·"
[[nodiscard]] std::string spark(const std::vector<double>& values, std::size_t width = 0, double top = 0.0);
// 쌓이기만 하는 수 (스캔 · 프레임 · keyframe) 의 기록 → 한 번에 는 만큼 (다시 시작해 줄면 모름)
[[nodiscard]] std::vector<double> steps(const std::vector<double>& totals);
// 살아 있음 표시 한 글자: 값이 들어오는 동안 (마지막 수신 age 가 1 초 안) 돌고, 끊기면 "○" 로 멈춘다
[[nodiscard]] std::string pulse(std::optional<double> age_sec, std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now());
// "28%" (끝나기 전에는 100% 라고 하지 않는다 · NaN 은 "-")
[[nodiscard]] std::string percent(double ratio);

}  // namespace srf_viz::core
