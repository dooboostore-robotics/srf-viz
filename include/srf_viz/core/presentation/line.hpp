#pragma once
// 글 한 줄 (가운데 글 화면 · 결과창): 글 · 뜻 (Tone) · 굵게. 세 화면이 같은 값을 그린다.
// 그림이나 값이 있으면 글은 라벨이 되고, 한 화면의 라벨 · 그림 · 값이 칸을 맞춘다 (폭은 화면이 정한다 — 글에 빈칸을 넣어 맞추지 않는다):
//   {.text = "CPU", .figure = Progress{0.42}, .value = "42%", .note = "61°C"}  →  CPU  ████▏·····  42%  61°C
#include <string>
#include <vector>

#include "srf_viz/core/presentation/figure.hpp"
#include "srf_viz/core/tone.hpp"

namespace srf_viz::core {

struct Line {
  std::string text;
  Tone tone = Tone::Normal;
  bool bold = false;
  Figure figure{};
  std::string value{};  // 그림 오른쪽 (오른쪽 맞춤)
  std::string note{};   // 덜 중요한 끝 글 (좁으면 먼저 잘린다)
  friend bool operator==(const Line&, const Line&) = default;
};
using Lines = std::vector<Line>;

}  // namespace srf_viz::core
