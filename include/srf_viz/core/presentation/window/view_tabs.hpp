#pragma once
// 가운데 큰 보기의 탭: 지도 (nullptr, 열려 있으면 늘 처음) + 쌓인 화면 중 큰 보기를 가진 것. 닫은 것은 그 화면이 쌓여 있는 동안 기억한다
#include <algorithm>
#include <vector>

#include "srf_viz/core/presentation/window/next_in.hpp"
#include "srf_viz/core/presentation/window/page_stack.hpp"

namespace srf_viz::core {

template <class Page>
class ViewTabs {
 public:
  explicit ViewTabs(const PageStack<Page>& pages) : pages_(pages) {}  // 이것보다 오래 산다

  [[nodiscard]] Page* shown() const { return shown_; }
  [[nodiscard]] std::vector<Page*> open() const { return those(false); }
  [[nodiscard]] std::vector<Page*> closed() const { return those(true); }
  [[nodiscard]] bool is_closed(const Page* page) const { return page == nullptr ? map_closed_ : std::find(closed_.begin(), closed_.end(), page) != closed_.end(); }

  void show(Page* page) {
    const auto list = open();
    if (std::find(list.begin(), list.end(), page) != list.end()) shown_ = page;
  }
  void show_map() { map_closed_ = false, shown_ = nullptr; }  // 닫혀 있었으면 다시 연다
  void cycle(int step) { shown_ = next_in(open(), shown_, step); }

  // 지도도 닫힌다. 마지막 하나는 남긴다 (false). 보이던 것이면 남은 맨 위 보기로, 지도가 닫혀 있으면 남은 첫 보기로
  bool close(Page* page) {
    const auto list = open();
    if (list.size() <= 1 || std::find(list.begin(), list.end(), page) == list.end()) return false;
    if (page == nullptr) map_closed_ = true;
    else closed_.push_back(page);
    if (shown_ == page) {
      Page* next = topmost();
      const auto now = open();
      shown_ = std::find(now.begin(), now.end(), next) != now.end() ? next : now.front();
    }
    return true;
  }
  void reopen(Page* page) {
    if (page != nullptr && !is_closed(page)) return;
    if (page == nullptr) map_closed_ = false;
    else std::erase(closed_, page);
    shown_ = page;
  }

  // 오른쪽 맨 위 화면이 바뀌었다. pushed: 새로 열렸다 (큰 보기가 있으면 가운데를 그것으로)
  void entered(Page& top, bool pushed) {
    if (pushed && top.main_view() != nullptr) shown_ = &top;
    else if (pushed && top.focus_main_on_enter()) show_map();  // 지도에서 일하는 화면
    else if (shown_ != nullptr && !pages_.has(shown_)) shown_ = topmost();
  }
  // 걷힌 화면은 잊는다: 새 화면이 같은 주소를 받을 수 있다
  void forget_gone() {
    std::erase_if(closed_, [this](const Page* page) { return !pages_.has(page); });
  }

 private:
  [[nodiscard]] std::vector<Page*> those(bool closed) const {
    std::vector<Page*> out;
    if (map_closed_ == closed) out.push_back(nullptr);
    for (Page* page : pages_.with_view()) {
      if (is_closed(page) == closed) out.push_back(page);
    }
    return out;
  }
  Page* topmost() {
    const auto list = pages_.with_view();
    const auto it = std::find_if(list.rbegin(), list.rend(), [this](const Page* page) { return !is_closed(page); });
    if (it != list.rend()) return *it;
    map_closed_ = false;  // 남은 큰 보기가 없다: 지도를 다시 보인다
    return nullptr;
  }

  const PageStack<Page>& pages_;
  Page* shown_ = nullptr;
  std::vector<Page*> closed_;  // 쌓인 화면만
  bool map_closed_ = false;
};

}  // namespace srf_viz::core
