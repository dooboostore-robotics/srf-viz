#include "srf_viz/core/models/apps/apps_model.hpp"

#include <algorithm>
#include <exception>
#include <set>
#include <utility>

#include "srf_engine/net/origin_state.hpp"
#include "srf_viz/core/worker.hpp"
#include "srf_viz/core/robots.hpp"
#include "srf_viz/core/store.hpp"
#include "srf_engine/util/i18n/error.hpp"

namespace srf_viz::core {

namespace {
// srf/apps/<id> 의 id 는 16 자리 hex — 아니면 부르지 않는다 (서비스 이름에 엉뚱한 글이 들어가지 않게)
bool valid_id(const std::string& id) { return id.size() == 16 && id.find_first_not_of("0123456789abcdef") == std::string::npos; }
}  // namespace

AppsModel::AppsModel(Store& store, Worker& worker)
    : context_(store.context()),
      attached_(store.robots()),
      dispatcher_(store.dispatcher()),
      worker_(worker),
      connect_to_me_(context_),
      inbox_(store.topic<srf_engine::msgs::String>(kTopic)),
      inbox_changed_(inbox_.slot().changed.connect([this] { collect(); })) {}

AppsModel::~AppsModel() { *closing_ = true; }

void AppsModel::collect() {
  const auto now = Clock::now();
  for (const auto& letter : inbox_.drain()) {
    auto card = AppCard::parse(letter.message->data);
    if (!card) continue;
    // srf/apps 로 알린 App 도 로봇 — peer 를 거쳐 오거나 이 App 안에서 낸 보고라 출처가 비어도 머리 줄 · 개요와 Apps 가 같게 (나 자신은 빼고)
    if (card->app != context_.name()) attached_.seen(card->app);
    attached_.receives(card->app, card->receives);
    attached_.identify(card->app, card->id);  // 모든 목록의 "이름#id" 꼴
    history_.record(*card);
    const std::string id = card->id;  // 대입은 오른쪽이 먼저 — 옮기기 전에 열쇠를 떼어 둔다
    apps_[id] = Heard{std::move(*card), now};
  }
  changed.fire();
}

std::vector<AppCard> AppsModel::cards(Clock::time_point now) {
  const auto age_of = [now](const Heard& heard) { return std::chrono::duration<double>(now - heard.at).count(); };
  std::set<std::string> live;  // 지금 들리는 App 이름
  for (const auto& [id, heard] : apps_) {
    if (age_of(heard) <= kStaleSec) live.insert(heard.card.app);
  }
  const auto clocks = AppClock::known(context_);
  std::vector<AppCard> out;
  for (auto it = apps_.begin(); it != apps_.end();) {
    const double age = age_of(it->second);
    // 잊는다: 오래 안 들림 · 또는 다시 켠 App 의 옛 id (같은 이름이 새 id 로 들린다)
    if (age > kForgetSec || (age > kStaleSec && live.count(it->second.card.app) != 0)) {
      history_.forget(it->first);
      it = apps_.erase(it);
      continue;
    }
    AppCard card = it->second.card;
    card.age_sec = age;
    card.stale = age > kStaleSec;
    card.fade = card.stale ? std::max(0.25, 1.0 - (age - kStaleSec) / (kForgetSec - kStaleSec) * 0.75) : 1.0;
    history_.fill(card);
    card.clock = AppClock::find(context_, clocks, card.id);
    out.push_back(std::move(card));
    ++it;
  }
  std::sort(out.begin(), out.end(), [](const AppCard& a, const AppCard& b) { return a.label() < b.label(); });
  return out;
}

Task<AppDetail> AppsModel::detail(const std::string& id) {
  std::vector<std::string> ids;  // 화면 스레드에서 지금 보이는 App 들을 찍어 둔다
  for (const auto& [app_id, heard] : apps_) {
    if (valid_id(app_id)) ids.push_back(app_id);
  }
  srf_engine::Context& context = context_;
  return worker_.run(dispatcher_, [&context, ids = std::move(ids), id, closing = closing_] {
    srf_engine::net::detail::call_stop() = closing.get();  // an App that does not answer holds up nobody who closes
    std::map<std::string, AppInterfaces> replies;
    std::string error;
    for (const auto& app_id : ids) {
      try {
        const auto reply = context.services().call<srf_engine::msgs::Empty, srf_engine::msgs::String>(
            std::string(kDetailService) + app_id, srf_engine::msgs::Empty{});
        if (auto parsed = AppInterfaces::parse(app_id, reply.data)) replies.emplace(app_id, std::move(*parsed));
      } catch (const std::exception& e) {
        if (app_id == id) error = srf_engine::i18n::local_message(e);
      }
    }
    srf_engine::net::detail::call_stop() = nullptr;
    return AppDetail::compose(id, replies, error);
  });
}

}  // namespace srf_viz::core

namespace srf_viz::core {

Task<std::vector<srf_engine::net::DiscoveredPeer>> AppsModel::discover() {
  return worker_.run(dispatcher_, [self = context_.name()] {
    std::vector<srf_engine::net::DiscoveredPeer> out;
    for (auto& peer : srf_engine::net::discover(1.5)) {
      if (peer.name != self) out.push_back(std::move(peer));
    }
    return out;
  });
}

std::vector<srf_engine::net::DiscoveredPeer> AppsModel::unheard(std::vector<srf_engine::net::DiscoveredPeer> found) {
  std::set<std::string> heard;
  for (const auto& card : cards()) if (!card.stale) heard.insert(card.app);
  std::erase_if(found, [&](const auto& peer) { return heard.count(peer.name) != 0; });
  return found;
}

Task<std::vector<ConnectToMe::Target>> AppsModel::find_to_ask() {
  return worker_.run(dispatcher_, [asks = connect_to_me_] { return asks.targets(); });
}

Task<std::string> AppsModel::ask_to_connect(srf_engine::net::PeerServer app) {
  return worker_.run(dispatcher_, [asks = connect_to_me_, app = std::move(app)]() mutable { return asks.ask(std::move(app)); });
}

}  // namespace srf_viz::core
