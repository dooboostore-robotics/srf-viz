#pragma once
// 구멍 채우기 칸 (3D 지도의 "보기" · SLAM / Map 의 "저장할 때" 가 같이 쓴다) 의 규칙 — 웹 www/plugins/fill_choice.js 와 같다. 값은 노드의 파라미터와 같은 글: "none" · 지름 m · "full"
//   노드가 있으면 칸 = 노드의 값. 없으면 이 화면에서만: 고른 것, 안 골랐으면 저장된 그대로.
//   여기서 고른 값은 노드가 새로 생길 때 한 번 노드에 보낸다 (말없이 뒤집히지 않게). 다른 곳에서 노드 값을 바꾸면 그 값을 따른다.
#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace srf_viz::core {

// 사람이 적은 지름 (m) → 값. 못 쓰면 nullopt 와 까닭
[[nodiscard]] std::optional<std::string> fill_diameter(const std::string& text, std::string& error);

class FillChoice {
 public:
  std::string node;     // 노드의 값. "" = 노드가 없다
  std::string initial;  // 노드가 켜질 때의 값 (설정 파일). "" = 모른다
  std::string picked;   // 이 화면에서 고른 값. "" = 안 골랐다
  std::optional<bool> filled;  // 불러온 지도에 채운 면이 있나. nullopt = 모른다
  std::string saved;           // 그 지도를 저장할 때의 값. "" = 안 적혀 있다
  bool sizes = false;          // 불러온 채운 면에 구멍의 지름이 적혀 있다

  // 노드에서 읽은 값 ("" = 없다) → 노드에 보낼 값 ("" = 없다)
  std::string read(const std::string& value, const std::string& at_start = {});
  [[nodiscard]] std::string shown() const;
  [[nodiscard]] double limit() const;  // 불러온 지도의 채운 조각을 이 지름 (m) 까지 그린다 (무한 = 다)
  [[nodiscard]] std::string diameter() const;
  // {none · small · full, 글}. 본래 값 (노드: 설정 파일, 불러온 지도: 저장된 값) 에는 그렇다고 적는다
  [[nodiscard]] std::vector<std::pair<std::string, std::string>> choices() const;
  [[nodiscard]] static std::string key(const std::string& value);  // 값 → 고를 것
  // 칸 곁의 짧은 글: 불러온 지도의 채운 면 (받은 면의 수, 0 = 아직 안 받았다)
  [[nodiscard]] std::string faces_text(std::size_t filled_faces, std::size_t faces) const;
  [[nodiscard]] std::string saved_text() const;  // 도움말: 불러온 지도가 무엇으로 저장됐나
};

}  // namespace srf_viz::core
