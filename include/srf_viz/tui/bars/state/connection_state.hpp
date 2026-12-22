#pragma once
// 연결 칸: peer 가 하나라도 붙었나 (peer 없이 도는 App 이면 "로컬"). 값이 들어오는 동안 앞 글자가 돌고, 이 viz 가 받는 메시지 수의
// 물결이 1 초에 한 칸 흐른다 — 멈춘 화면과 조용한 로봇을 가른다.
#include "srf_viz/core/trail.hpp"
#include "srf_viz/tui/bars/state/state.hpp"

namespace srf_engine {
class Context;
}
namespace srf_viz::core {
class Store;
}

namespace srf_viz::tui {

class ConnectionState final : public State {
 public:
  ConnectionState(srf_engine::Context& context, const core::Store& store) : context_(context), store_(store) {}
  [[nodiscard]] std::string text() const override;
  [[nodiscard]] core::Tone tone() const override;
  [[nodiscard]] Lines summary() const override;

 private:
  struct Flowing {
    std::string mark;  // 도는 글자
    double rate;       // 초당 받은 메시지 (1 초마다 바뀐다)
  };
  [[nodiscard]] bool connected() const;
  [[nodiscard]] Flowing flowing() const;

  srf_engine::Context& context_;
  const core::Store& store_;
  mutable core::Trail rates_;  // 그릴 때 1 초에 한 번 담는다
};

}  // namespace srf_viz::tui
