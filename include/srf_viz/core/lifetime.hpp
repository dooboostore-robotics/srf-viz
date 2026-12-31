#pragma once
// 주인이 살아 있는가. 작업 결과 · 늦게 온 신호를 사라진 부품에 보내지 않으려고 쓴다 (화면 스레드에서 확인).
//   class Page { core::Lifetime lifetime_; ... services.call_service(...).then(lifetime_.guard(), [this](auto& r) { ... }); };
#include <memory>

namespace srf_viz::core {

class Lifetime {
 public:
  class Guard {
   public:
    Guard() = default;
    [[nodiscard]] bool alive() const { return !token_.expired(); }

   private:
    friend class Lifetime;
    explicit Guard(std::weak_ptr<const char> token) : token_(std::move(token)) {}
    std::weak_ptr<const char> token_;
  };

  Lifetime() = default;
  Lifetime(const Lifetime&) = delete;
  Lifetime& operator=(const Lifetime&) = delete;

  [[nodiscard]] Guard guard() const { return Guard(token_); }

 private:
  std::shared_ptr<const char> token_ = std::make_shared<const char>('\0');
};

}  // namespace srf_viz::core
