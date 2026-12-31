#pragma once
// Observer: 화면 스레드 안에서만 쓰는 신호. connect 가 돌려준 Connection 이 사라지면 끊긴다 (RAII).
//   core::Connection c = store.topic<msgs::OccupancyGrid>("map").changed.connect([this] { redraw(); });
#include <cstdint>
#include <functional>
#include <memory>
#include <utility>
#include <vector>

#include "srf_viz/core/connection.hpp"

namespace srf_viz::core {

template <class... Args>
class Signal {
 public:
  using Slot = std::function<void(Args...)>;

  Signal() = default;
  Signal(const Signal&) = delete;
  Signal& operator=(const Signal&) = delete;

  [[nodiscard]] Connection connect(Slot slot) {
    auto entry = std::make_shared<Entry>(Entry{std::move(slot), true});
    entries_->push_back(entry);
    std::weak_ptr<Entries> weak = entries_;
    return Connection([weak, entry] {
      entry->alive = false;  // fire 도중에 끊겨도 그 뒤로는 부르지 않는다
      if (auto entries = weak.lock()) std::erase(*entries, entry);
    });
  }

  void fire(Args... args) const {
    const Entries snapshot = *entries_;  // 슬롯이 connect/disconnect 해도 안전하게
    for (const auto& entry : snapshot) {
      if (entry->alive) entry->slot(args...);
    }
  }

  [[nodiscard]] std::size_t size() const { return entries_->size(); }

 private:
  struct Entry {
    Slot slot;
    bool alive;
  };
  using Entries = std::vector<std::shared_ptr<Entry>>;
  std::shared_ptr<Entries> entries_ = std::make_shared<Entries>();
};

}  // namespace srf_viz::core
