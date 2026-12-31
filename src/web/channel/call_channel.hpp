#pragma once

#include "web/channel/web_channel.hpp"

namespace srf_viz::web {

// 부르고 답을 받는 길 (서비스 · 액션): 둘 다 WebRpc 의 한 줄로 간다. 답과 진행은 부른 소켓으로 돌아간다
class CallChannel : public WebChannel {
 public:
  explicit CallChannel(WebRpc& rpc) : rpc_(rpc) {}
  void run(const std::shared_ptr<WebSocketSession>& session, WebPage& page) final;

 private:
  WebRpc& rpc_;
};

}  // namespace srf_viz::web
