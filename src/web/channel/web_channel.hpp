#pragma once

#include <memory>
#include <string>

#include "web/channel/web_page.hpp"

namespace srf_viz::web {

class WebSocketSession;

// 브라우저와 오가는 길 하나 = 주소 하나 (/ws/topic · /ws/service · /ws/action)
class WebChannel {
 public:
  virtual ~WebChannel() = default;
  [[nodiscard]] virtual std::string path() const = 0;
  [[nodiscard]] virtual WebPage::Line line() const = 0;
  // 소켓 하나가 붙어 있는 동안, 그 소켓의 스레드에서
  virtual void run(const std::shared_ptr<WebSocketSession>& session, WebPage& page) = 0;
};

}  // namespace srf_viz::web
