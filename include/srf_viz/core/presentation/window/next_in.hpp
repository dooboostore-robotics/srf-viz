#pragma once
#include <algorithm>
#include <cstddef>
#include <vector>

namespace srf_viz::core {

// 고리에서 now 의 step 칸 옆 (끝에서 처음으로 돈다). now 가 없으면 처음부터 센다. list 는 비어 있지 않다
template <class T>
[[nodiscard]] T next_in(const std::vector<T>& list, const T& now, int step) {
  const auto it = std::find(list.begin(), list.end(), now);
  const int n = static_cast<int>(list.size()), i = it == list.end() ? 0 : static_cast<int>(it - list.begin());
  return list[static_cast<std::size_t>(((i + step) % n + n) % n)];
}

}  // namespace srf_viz::core
