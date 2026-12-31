#pragma once

#include "web/channel/call_channel.hpp"

namespace srf_viz::web {

// 부르면 답 하나
class ServiceChannel final : public CallChannel {
 public:
  using CallChannel::CallChannel;
  [[nodiscard]] std::string path() const override { return "/ws/service"; }
  [[nodiscard]] WebPage::Line line() const override { return WebPage::Line::Service; }
};

}  // namespace srf_viz::web
