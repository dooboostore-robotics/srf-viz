// 구멍 채우기 칸의 규칙: 웹 www/plugins/fill_choice.js 와 같은 답 (tests/test_fill_choice.mjs)
#include <cmath>
#include <string>
#include <vector>

#include "srf_viz/core/fill_choice.hpp"
#include "support/check.hpp"

using srf_viz::core::fill_diameter;
using srf_viz::core::FillChoice;

namespace {
std::vector<std::string> labels(const FillChoice& fill) {
  std::vector<std::string> out;
  for (const auto& [key, label] : fill.choices()) out.push_back(label);
  return out;
}
using Labels = std::vector<std::string>;
}  // namespace

TEST(fill_choice_keeps_what_was_picked_until_the_node_changes) {
  FillChoice fill;
  CHECK(fill.shown() == "full" && (labels(fill) == Labels{"없음", "전부"}));  // 노드가 없다: 저장된 그대로
  CHECK(fill.read("none", "0.3").empty() && fill.shown() == "none");
  CHECK((labels(fill) == Labels{"없음", "작은 구멍만 (설정 파일 값 0.3 m)", "전부"}) && fill.diameter() == "0.3");
  fill.read("");
  fill.picked = "none";
  CHECK(fill.shown() == "none");
  CHECK(fill.read("full") == "none" && fill.shown() == "none");  // 노드가 생겼다: 고른 값을 한 번 보낸다
  CHECK(fill.read("none").empty());
  CHECK(fill.read("0.3").empty() && fill.shown() == "0.3");  // 다른 곳에서 바꿨다 (또는 거절됐다)
  fill.read("");
  CHECK(fill.read("full").empty());  // 옛 고름은 다시 보내지 않는다
  fill.picked = "0.15";
  fill.read("0.15"), fill.read("");
  CHECK(fill.shown() == "none");  // 불러온 면에 지름이 없으면 고를 수 없다
  fill.sizes = true;
  CHECK(fill.shown() == "0.15" && fill.limit() == 0.15 && fill.read("none") == "0.15");
}

TEST(fill_choice_tells_what_the_loaded_map_was_saved_with) {
  FillChoice old;
  old.filled = true;  // 옛 지도: 채운 면이 있다는 것만 안다
  CHECK((labels(old) == Labels{"없음", "전부 (저장된 그대로)"}));
  CHECK(old.faces_text(2778260, 3908100) == "채운 면 278만 / 391만");
  CHECK(old.saved_text() == "불러온 지도는 채워서 저장됐다 (채운 값은 지도에 적혀 있지 않다)");
  old.saved = "full";
  CHECK((labels(old) == Labels{"없음", "전부 (저장된 값)"}));
  old.saved.clear(), old.filled = false, old.picked = "full";
  CHECK((labels(old) == Labels{"채운 면 없이 저장됨"}) && old.shown() == "none" && old.limit() == 0.0);
  FillChoice part;
  part.filled = true, part.saved = "0.3", part.sizes = true;
  CHECK((labels(part) == Labels{"없음", "작은 구멍만 (저장된 값 0.3 m)"}) && part.shown() == "0.3" && std::isinf(part.limit()));
  part.picked = "0.1";
  CHECK(part.limit() == 0.1);
  part.read("none", "none");
  CHECK(part.saved_text() == "불러온 지도는 0.3 m 까지 채워서 저장됐다" && part.faces_text(900, 1000) == "불러온 지도 채운 면 900 / 1000");
}

TEST(fill_diameter_refuses_what_is_not_a_hole) {
  std::string error;
  CHECK(fill_diameter(" 0.30 ", error) == "0.3");
  for (const char* wrong : {"", "abc", "0", "-1", "11", "1e999", "0.1m"}) CHECK((error.clear(), !fill_diameter(wrong, error)) && !error.empty());
}
