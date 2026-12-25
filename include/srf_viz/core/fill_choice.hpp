#pragma once
// 구멍 채우기 칸 (3D 지도의 "보기" · 지도 패널의 "저장할 때" 가 같이 쓴다) 의 규칙 — 웹 artifacts/web/src/plugin-parts/fill_choice.ts 와 같다. 값은 노드의 파라미터와 같은 글: "none" · 지름 m · "full"
//   노드의 칸: 칸 = 노드의 값. 여기서 고른 값은 노드가 다시 뜰 때 한 번 노드에 보낸다 (말없이 뒤집히지 않게). 다른 곳에서 노드 값을 바꾸면 그 값을 따른다.
//   불러온 지도의 칸 (full = false): 노드가 없다. value 는 이 화면이 갖는다.
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace srf_viz::core {

// 사람이 적은 지름 (m) → 값. 못 쓰면 nullopt 와 까닭
[[nodiscard]] std::optional<std::string> fill_diameter(const std::string& text, std::string& error);

class FillChoice {
 public:
  std::string value;    // 지금 값. "" = 노드가 없다
  std::string initial;  // 노드가 켜질 때의 값 (설정 파일). "" = 모른다
  std::string picked;   // 이 화면에서 고른 값. "" = 안 골랐다
  bool full = true;     // "전부" 를 고를 수 있다 (카메라가 비었다고 본 공간이 있어야 한다: 노드만)

  // 노드에서 읽은 값 ("" = 없다) → 노드에 보낼 값 ("" = 없다)
  std::string read(const std::string& now, const std::string& at_start = {});
  [[nodiscard]] std::string diameter() const;
  // {none · small · full, 글}. 노드가 켜질 때의 값에는 그렇다고 적는다
  [[nodiscard]] std::vector<std::pair<std::string, std::string>> choices() const;
  [[nodiscard]] static std::string key(const std::string& value);  // 값 → 고를 것
};

}  // namespace srf_viz::core
