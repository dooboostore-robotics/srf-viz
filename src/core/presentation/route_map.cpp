#include "srf_viz/core/presentation/route_map.hpp"

#include <algorithm>
#include <map>
#include <set>

namespace srf_viz::core {

namespace {
class Drawer {
 public:
  explicit Drawer(const std::vector<RouteStop>& stops) : stops_(stops) {
    for (std::size_t i = 0; i < stops.size(); ++i) index_.emplace(stops[i].id, i);
    for (std::size_t i = 0; i < stops.size(); ++i) {
      if (root(i)) continue;
      children_[index_.at(stops[i].parent)].push_back(i);
    }
  }

  std::vector<RouteRow> run() {
    for (std::size_t i = 0; i < stops_.size(); ++i) {
      if (root(i)) line(i, {}, next_line_++, false);
    }
    for (std::size_t i = 0; i < stops_.size(); ++i) line(i, {}, next_line_, false);  // 남은 것 = 고리 (아무 데서나 한 번)
    return std::move(rows_);
  }

 private:
  bool root(std::size_t i) const {
    const auto parent = index_.find(stops_[i].parent);
    return parent == index_.end() || parent->second == i || index_.at(stops_[i].id) != i;
  }

  int depth(std::size_t i, std::set<std::size_t>& path) const {
    const auto kids = children_.find(i);
    if (kids == children_.end() || !path.insert(i).second) return 1;
    int most = 0;
    for (std::size_t kid : kids->second) most = std::max(most, depth(kid, path));
    path.erase(i);
    return most + 1;
  }

  // at 에서 시작하는 노선 하나를 끝까지. left = 왼쪽에 지나가는 노선들 (칸 그대로), branch = 바로 왼쪽 노선에서 갈라져 나왔다
  void line(std::size_t at, const std::vector<RouteRow::Rail>& left, int number, bool branch) {
    for (bool first = branch;; first = false) {
      if (!seen_.insert(at).second) return;
      auto rails = left;
      if (first) {  // 왼쪽 노선의 │ 를 ├─ 로
        rails[rails.size() - 2].glyph = "├";
        rails.back() = {"─", number};
      }
      rails.push_back({stops_[at].tone == Tone::Dim ? "○" : "●", number});
      rows_.push_back({std::move(rails), stops_[at]});
      const auto kids = children_.find(at);
      if (kids == children_.end()) return;
      auto order = kids->second;  // 얕은 것부터 곁가지로, 가장 깊은 것이 이 노선을 잇는다
      const auto deep = [this](std::size_t i) {
        std::set<std::size_t> path;
        return depth(i, path);
      };
      std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return deep(a) < deep(b); });
      auto beside = left;
      beside.push_back({"│", number});
      beside.push_back({" ", number});
      for (std::size_t i = 0; i + 1 < order.size(); ++i) line(order[i], beside, next_line_++, true);
      at = order.back();
    }
  }

  const std::vector<RouteStop>& stops_;
  std::map<std::string, std::size_t> index_;
  std::map<std::size_t, std::vector<std::size_t>> children_;
  std::set<std::size_t> seen_;
  std::vector<RouteRow> rows_;
  int next_line_ = 0;
};
}  // namespace

std::vector<RouteRow> route_rows(const std::vector<RouteStop>& stops) { return Drawer(stops).run(); }

}  // namespace srf_viz::core
