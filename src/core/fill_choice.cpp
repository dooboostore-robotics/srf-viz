#include "srf_viz/core/fill_choice.hpp"

#include <cstdio>
#include <limits>

#include "srf_engine/util/strings.hpp"

namespace srf_viz::core {

namespace {
constexpr double kMax = 10.0;  // m: 채운 조각에 적혀 오는 지름의 끝 (srf-engine nvblox_msgs.cpp)

double metres(const std::string& value) { return srf_engine::strings::to_double(value).value_or(0.0); }

std::string count(std::size_t n) { return n >= 10000 ? std::to_string((n + 5000) / 10000) + "만" : std::to_string(n); }
}  // namespace

std::optional<std::string> fill_diameter(const std::string& text, std::string& error) {
  const auto number = srf_engine::strings::to_double(text);
  if (!number) error = "지름을 숫자로 적는다 (m, 예: 0.15)";
  else if (*number <= 0.0) error = "지름은 0 보다 커야 한다 — 안 채우려면 \"없음\"";
  else if (*number > kMax) error = "지름은 10 m 까지 — 더 큰 구멍까지면 \"전부\"";
  else {
    char out[32];
    std::snprintf(out, sizeof(out), "%g", *number);
    return out;
  }
  return std::nullopt;
}

std::string FillChoice::key(const std::string& value) { return metres(value) > 0.0 ? "small" : value; }

std::string FillChoice::read(const std::string& value, const std::string& at_start) {
  const bool changed = !value.empty() && !picked.empty() && value != picked;
  const std::string send = changed && node.empty() ? picked : std::string();
  if (changed && send.empty()) picked.clear();
  node = send.empty() ? value : send;
  initial = at_start;
  return send;
}

std::string FillChoice::shown() const {
  if (!node.empty()) return node;
  if (filled == false) return "none";
  const std::string kept = saved.empty() ? "full" : saved, want = picked.empty() ? kept : picked;
  if (want == "full") return kept;  // 저장된 것보다 더 보일 수는 없다
  return key(want) == "small" && want != kept && !sizes ? "none" : want;
}

double FillChoice::limit() const {
  constexpr double all = std::numeric_limits<double>::infinity();
  const std::string value = shown();
  if (value == "none" || value == "full") return value == "full" ? all : 0.0;
  if (key(saved) == "small" && metres(value) >= metres(saved)) return all;  // 저장된 그대로
  return sizes ? metres(value) : 0.0;
}

std::string FillChoice::diameter() const {
  for (const std::string& value : {shown(), node.empty() ? saved : initial})
    if (key(value) == "small") return value;
  return "0.15";
}

std::vector<std::pair<std::string, std::string>> FillChoice::choices() const {
  if (node.empty() && filled == false) return {{"none", "채운 면 없이 저장됨"}};
  const bool live = !node.empty();
  const std::string from = live ? initial : saved, word = live ? "설정 파일 값" : "저장된 값";
  const bool sized = key(from) == "small";
  std::vector<std::pair<std::string, std::string>> out;
  for (const auto& [name, label] : {std::pair<std::string, std::string>{"none", "없음"}, {"small", "작은 구멍만"}, {"full", "전부"}}) {
    if (!live && ((name == "small" && !sizes && !sized) || (name == "full" && sized))) continue;
    std::string text = label;
    if (!from.empty() && name == key(from)) text += " (" + word + (sized ? " " + from + " m" : "") + ")";
    else if (name == "full" && !live && filled == true) text += " (저장된 그대로)";
    out.emplace_back(name, text);
  }
  return out;
}

std::string FillChoice::faces_text(std::size_t filled_faces, std::size_t faces) const {
  const std::string whose = node.empty() ? "" : "불러온 지도 ";  // 노드가 있으면 선택지는 노드의 것이라 누구 것인지 적는다
  if (filled == false) return node.empty() ? "" : whose + "채운 면 없음";
  return filled == true && filled_faces > 0 ? whose + "채운 면 " + count(filled_faces) + " / " + count(faces) : "";
}

std::string FillChoice::saved_text() const {
  if (!filled) return {};
  const std::string how = !*filled ? "채운 면 없이" : key(saved) == "small" ? saved + " m 까지 채워서" : saved == "full" ? "전부 채워서" : "채워서";
  return "불러온 지도는 " + how + " 저장됐다" + (saved.empty() ? " (채운 값은 지도에 적혀 있지 않다)" : "");
}

}  // namespace srf_viz::core
