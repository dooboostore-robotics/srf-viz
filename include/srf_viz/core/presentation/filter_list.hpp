#pragma once
// 치면 걸러지는 목록 (토픽 · 지도 · App): 글자 = 거르기 (빈칸으로 나눈 낱말이 모두 든 것) · ↑↓ PgUp PgDn = 고르기 · Backspace · Ctrl+U = 지우기.
// Enter · Esc 는 받지 않는다 (창이 정한다).
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "srf_viz/core/key.hpp"

namespace srf_viz::core {

class FilterList {
 public:
  static constexpr int kPage = 10;

  // 목록이 바뀌어도 고른 항목은 그대로 (사라졌으면 그 자리)
  void set_items(std::vector<std::string> items);
  void set_query(std::string query);
  bool on_key(const Key& key);

  [[nodiscard]] const std::string& query() const { return query_; }
  [[nodiscard]] std::size_t size() const { return items_.size(); }
  // 걸러진 것 (원래 차례)
  [[nodiscard]] const std::vector<std::string>& shown() const { return shown_; }
  [[nodiscard]] std::size_t index() const { return index_; }
  // 고른 항목 ("" = 맞는 것 없음)
  [[nodiscard]] std::string selected() const { return shown_.empty() ? std::string() : shown_[index_]; }
  // item 에서 맞은 자리들 (바이트 [처음, 끝), 겹치지 않게 차례로)
  [[nodiscard]] std::vector<std::pair<std::size_t, std::size_t>> matches(const std::string& item) const;

 private:
  void refilter(const std::string& keep);

  std::vector<std::string> items_, shown_;
  std::string query_;
  std::size_t index_ = 0;
};

}  // namespace srf_viz::core
