#pragma once
// 떠 있는 창들: 맨 위 창만 키를 받는다
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

namespace srf_viz::core {

template <class Dialog>
class DialogStack {
 public:
  using Id = std::uint64_t;

  Id open(std::unique_ptr<Dialog> dialog) {
    open_.push_back({next_, std::move(dialog)});
    return next_++;
  }
  void close(Id id) {
    std::erase_if(open_, [id](const Open& one) { return one.id == id; });
  }
  void tick() {
    for (auto& one : open_) one.dialog->on_tick();
  }

  [[nodiscard]] bool empty() const { return open_.empty(); }
  [[nodiscard]] Dialog* top() const { return open_.empty() ? nullptr : open_.back().dialog.get(); }
  [[nodiscard]] Id top_id() const { return open_.empty() ? 0 : open_.back().id; }
  [[nodiscard]] Dialog* find(Id id) const {
    for (const auto& one : open_) {
      if (one.id == id) return one.dialog.get();
    }
    return nullptr;
  }

 private:
  struct Open {
    Id id;
    std::unique_ptr<Dialog> dialog;
  };
  std::vector<Open> open_;
  Id next_ = 1;
};

}  // namespace srf_viz::core
