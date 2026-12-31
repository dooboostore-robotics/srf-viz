#pragma once

#include <map>
#include <memory>
#include <mutex>
#include <string>

#include "web/channel/web_page.hpp"

namespace srf_viz::web {

// 지금 열려 있는 화면들. id 는 화면이 붙을 때마다 새로 지어 소켓 셋의 주소에 적는다 (?page=, 16 진수 32 자리). 묶는 데만 쓴다: 문은 HttpServer::admit 이 연다
class WebPages {
 public:
  // nullptr = 꼴이 틀렸거나 그 자리가 이미 찼다
  std::shared_ptr<WebPage> enter(const std::string& id, WebPage::Line line);
  // 소켓 하나가 끊겼다
  void leave(const std::string& id, const std::shared_ptr<WebPage>& page, WebPage::Line line);

 private:
  std::mutex mutex_;
  std::map<std::string, std::shared_ptr<WebPage>> pages_;
};

}  // namespace srf_viz::web
