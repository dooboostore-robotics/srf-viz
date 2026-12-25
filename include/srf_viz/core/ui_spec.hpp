#pragma once
// 창 (Dialog) 을 여는 요청 — 세 화면이 같은 모양으로 받는다 (Ui::confirm · input · form …).
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

// 값 검사: 비면 통과, 아니면 거부 사유 (창이 닫히지 않고 사유를 보인다)
using Validator = std::function<std::string(const std::string&)>;

struct ConfirmSpec {
  std::string title = tr("srf-viz.ui_spec.confirm");
  std::vector<std::string> body;  // 결정 전에 알아야 할 것 (경고 · 현재값)
  std::string question;
  bool default_yes = false;
  bool danger = false;  // 로봇을 움직이는 일 등 — 빨간 틀
};

struct InputSpec {
  std::string title;
  std::vector<std::string> body;
  std::string prompt = tr("srf-viz.ui_spec.value");
  std::string initial;
  Validator validate;
  bool secret = false;
};

struct FormField {
  enum class Kind { Text, Number, Choice, Toggle };
  std::string key;
  std::string label;
  Kind kind = Kind::Text;
  std::string value;                 // Toggle: "1" / "0", Choice: 고른 항목 글
  std::vector<std::string> choices;  // Choice
  Validator validate;
  std::string hint;
};

using FormValues = std::map<std::string, std::string>;

struct FormSpec {
  std::string title;
  std::vector<std::string> body;
  std::vector<FormField> fields;
  std::string submit = tr("srf-viz.common.ok");
};

// 숫자 검사 (Number 칸과 입력창이 같이 쓴다)
[[nodiscard]] inline Validator number_between(double low, double high) {
  return [low, high](const std::string& text) -> std::string {
    try {
      std::size_t used = 0;
      const double v = std::stod(text, &used);
      if (used != text.size()) return tr("srf-viz.ui_spec.numbers_only");
      if (v < low || v > high) return i18n::text("srf-viz.ui_spec.out_of_range_to", low, high);
      return {};
    } catch (const std::exception&) {
      return tr("srf-viz.ui_spec.not_a_number");
    }
  };
}

[[nodiscard]] inline Validator not_empty(std::string what = tr("srf-viz.ui_spec.value")) {
  return [what = std::move(what)](const std::string& text) -> std::string { return text.empty() ? i18n::text("srf-viz.ui_spec.missing", what.c_str()) : std::string(); };
}

}  // namespace srf_viz::core
