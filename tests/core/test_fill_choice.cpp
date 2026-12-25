// 구멍 채우기 칸의 규칙: 웹 artifacts/web/src/plugin-parts/fill_choice.ts 와 같은 답 (tests/test_fill_choice.mjs)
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
  CHECK(fill.read("none", "0.3").empty() && fill.value == "none");
  CHECK((labels(fill) == Labels{"None", "Small holes only 0.3 m (from the settings file)", "All of it"}) && fill.diameter() == "0.3");
  fill.picked = "none";
  fill.read("");
  CHECK(fill.read("full") == "none" && fill.value == "none");  // 노드가 다시 떴다: 고른 값을 한 번 보낸다
  CHECK(fill.read("none").empty());
  CHECK(fill.read("0.3").empty() && fill.value == "0.3");  // 다른 곳에서 바꿨다 (또는 거절됐다)
  fill.read("");
  CHECK(fill.read("full").empty());  // 옛 고름은 다시 보내지 않는다
}

TEST(fill_choice_of_a_loaded_map_has_no_full) {
  FillChoice loaded;
  loaded.full = false, loaded.value = "0.3";
  CHECK((labels(loaded) == Labels{"None", "Diameter"}) && loaded.diameter() == "0.3");
}

TEST(fill_diameter_refuses_what_is_not_a_hole) {
  std::string error;
  CHECK(fill_diameter(" 0.30 ", error) == "0.3");
  for (const char* wrong : {"", "abc", "0", "-1", "11", "1e999", "0.1m"}) CHECK((error.clear(), !fill_diameter(wrong, error)) && !error.empty());
}
