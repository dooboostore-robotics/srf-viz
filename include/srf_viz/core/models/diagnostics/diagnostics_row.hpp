#pragma once
// 진단 화면 한 줄 (값). depth 0 = 그룹 요약 · 묶이지 않은 항목, 1 = 그룹 안 항목. app = 보낸 App ("" = 이 App 안).
#include <string>
#include <vector>

#include "srf_engine/msgs.hpp"
#include "srf_viz/core/tone.hpp"

namespace srf_viz::core {

struct DiagnosticsRow {
  // DiagnosticStatus::level 과 같은 숫자
  static constexpr int kOk = 0;
  static constexpr int kWarn = 1;
  static constexpr int kError = 2;
  static constexpr int kStale = 3;

  std::string app;
  int depth = 0;
  bool group = false;  // agg 그룹 요약 줄 (아래에 자식이 있다 — 개수 셀 때 빼고)
  std::string path;    // 원래 이름 (agg 는 "/그룹/이름") — key 에 쓴다
  std::string name;    // 보여 줄 이름 (그룹 안이면 그룹 접두어를 뗀 것)
  int level = kOk;
  std::string message;
  std::string hardware_id;
  std::vector<srf_engine::msgs::KeyValue> values;

  // 다시 모아도 같은 줄을 가리키는 열쇠 (고른 줄 기억)
  [[nodiscard]] std::string key() const { return app + '\n' + path; }
  // "OK" · "WARN" · "ERROR" · "STALE"
  [[nodiscard]] static const char* level_name(int level) {
    switch (level) {
      case kOk: return "OK";
      case kWarn: return "WARN";
      case kError: return "ERROR";
      default: return "STALE";
    }
  }
  [[nodiscard]] static Tone level_tone(int level) {
    switch (level) {
      case kOk: return Tone::Good;
      case kWarn: return Tone::Warn;
      case kError: return Tone::Error;
      default: return Tone::Dim;
    }
  }
};

}  // namespace srf_viz::core
