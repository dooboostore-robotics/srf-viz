#pragma once

#include "web/channel/call_channel.hpp"

namespace srf_viz::web {

// 목표 · 취소, 그리고 그 진행
class ActionChannel final : public CallChannel {
 public:
  using CallChannel::CallChannel;
  [[nodiscard]] std::string path() const override { return "/ws/action"; }
  [[nodiscard]] WebPage::Line line() const override { return WebPage::Line::Action; }
};

}  // namespace srf_viz::web
