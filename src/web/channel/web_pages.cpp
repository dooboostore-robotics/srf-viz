#include "web/channel/web_pages.hpp"

namespace srf_viz::web {

std::shared_ptr<WebPage> WebPages::enter(const std::string& id, WebPage::Line line) {
  if (id.size() != 32 || id.find_first_not_of("0123456789abcdef") != std::string::npos) return nullptr;
  const std::lock_guard<std::mutex> lock(mutex_);
  auto& page = pages_[id];
  if (!page) page = std::make_shared<WebPage>();
  return page->take(line) ? page : nullptr;
}

void WebPages::leave(const std::string& id, const std::shared_ptr<WebPage>& page, WebPage::Line line) {
  {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (const auto found = pages_.find(id); found != pages_.end() && found->second == page) pages_.erase(found);
  }
  page->leave(line);
}

}  // namespace srf_viz::web
