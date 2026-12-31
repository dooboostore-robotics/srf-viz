#include "web/channel/call_channel.hpp"

#include <algorithm>
#include <utility>

#include "srf_viz/core/i18n.hpp"
#include "srf_engine/util/i18n/in_language.hpp"
#include "web/channel/topic_rules.hpp"
#include "web/channel/web_socket_session.hpp"

namespace srf_viz::web {

namespace {

WebPage::Counts sent_before(const srf_engine::Json& sent) {
  WebPage::Counts counts{};
  if (!sent.is_array()) return counts;
  const auto& said = sent.as_array();
  for (std::size_t i = 0; i < std::min(counts.size(), said.size()); ++i)
    if (const double count = said[i].as_double(); count > 0 && count < 1e15) counts[i] = static_cast<std::uint64_t>(count);
  return counts;
}

}  // namespace

void CallChannel::run(const std::shared_ptr<WebSocketSession>& session, WebPage& page) {
  const std::weak_ptr<WebSocketSession> caller = session;  // 답이 오기 전에 떠날 수 있다
  const WebRpc::Reply reply = [caller](std::string text) {
    if (const auto to = caller.lock()) to->send_text(text);
  };
  const WebRpc::Reply feedback = [caller](std::string text) {
    if (const auto to = caller.lock()) to->send_text(text, false);
  };
  const WebRpc::Send send = [caller](const std::string& topic, std::vector<std::uint8_t> body) {
    if (const auto to = caller.lock()) to->send_binary(std::make_shared<const std::vector<std::uint8_t>>(std::move(body)), topic_rules::delivery(topic, true));
  };
  while (const auto message = session->receive()) {
    const auto read = WebRpc::read({message->payload.begin(), message->payload.end()}, reply);
    if (!read) {
      page.skip(line());
      continue;
    }
    const auto request = std::make_shared<const srf_engine::Json>(*read);
    const auto turn = rpc_.turn_of((*request)["method"].as_string());
    page.call(line(), {.turn = turn,
                       .sent = sent_before((*request)["sent"]),
                       .run = [this, request, reply, feedback, send, calm = rpc_.until_e_stop()](const WebRpc::Still& still) {
                         rpc_.handle(*request, reply, send, [calm, still] { return calm() && (!still || still()); }, feedback);
                       },
                       .refuse = [request, reply](const char* why) {
                         const i18n::InLanguage language((*request)["lang"].as_string());
                         WebRpc::refuse((*request)["id"], tr(why), reply);
                       },
                       .what = turn == WebRpc::Turn::Stop ? WebRpc::what(*request) : std::string()});
  }
}

}  // namespace srf_viz::web
