#pragma once
// 오른쪽 칸의 화면들: 메인 (개요) 위에 쌓인다. 맨 위의 것이 보인다
#include <algorithm>
#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace srf_viz::core {

template <class Page>
class PageStack {
 public:
  explicit PageStack(Page& main_page) : main_(main_page) {}  // 메인은 Window 가 가지고, 이것보다 오래 산다

  [[nodiscard]] Page& main() const { return main_; }
  [[nodiscard]] Page& top() const { return stack_.empty() ? main_ : *stack_.back(); }
  [[nodiscard]] bool empty() const { return stack_.empty(); }  // 메인만 있다
  [[nodiscard]] std::size_t depth() const { return stack_.size(); }
  // "메인 › 카운터 › …" (머리 줄)
  [[nodiscard]] std::string path() const {
    std::string out = main_.title();
    for (const auto& p : stack_) out += " › " + p->title();
    return out;
  }
  [[nodiscard]] bool has(const Page* page) const {
    return page == &main_ || std::any_of(stack_.begin(), stack_.end(), [&](const auto& p) { return p.get() == page; });
  }
  // 큰 보기를 가진 화면 전부, 쌓인 차례
  [[nodiscard]] std::vector<Page*> with_view() const {
    std::vector<Page*> out;
    if (main_.main_view() != nullptr) out.push_back(&main_);
    for (const auto& p : stack_) {
      if (p->main_view() != nullptr) out.push_back(p.get());
    }
    return out;
  }

  void push(std::unique_ptr<Page> page) { stack_.push_back(std::move(page)); }
  void pop() { stack_.pop_back(); }
  void clear() { stack_.clear(); }

 private:
  Page& main_;
  std::vector<std::unique_ptr<Page>> stack_;
};

}  // namespace srf_viz::core
