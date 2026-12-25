#pragma once
// 뜻이 있는 돌이: 무엇을 기다리는지가 모양으로 다르다. 진짜 일이 있을 때만 부른다 (끊긴 연결에 돌이를 그리면 거짓말이다). 폭은 kSpinnerWidth 로 같다.
#include <chrono>
#include <string>

namespace srf_viz::tui {

enum class Busy {
  Connecting,  // ●╌╌ ○  이쪽에서 저쪽으로 선이 뻗는다
  Searching,   // ·▐▌··  빛이 훑고 지나간다
  Saving,      // ██▁▁▁  쌓인다
  Waiting,     // ◐      답을 기다린다 (core::pulse 와 같은 모양)
};

inline constexpr int kSpinnerWidth = 5;
[[nodiscard]] std::string spinner(Busy busy, std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now());

}  // namespace srf_viz::tui
