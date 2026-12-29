#include "srf_viz/core/models/apps/connect_to_me.hpp"

#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <set>
#include <stdexcept>
#include <thread>

#include "srf_engine/msgs.hpp"
#include "srf_engine/net/app_filter.hpp"
#include "srf_engine/util/json.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

namespace {
using srf_engine::Json;
using srf_engine::net::PeerServer;

constexpr auto kKnown = std::chrono::seconds(3);  // 막 붙은 App 의 서비스 목록이 오기까지

std::uint64_t id_of(const Json& link) { return std::strtoull(link["id"].as_string().c_str(), nullptr, 16); }

// 그쪽 (HOST:PORT) 에서 본 이 컴퓨터의 주소: 그리로 가는 길의 내 주소를 OS 에 묻는다 (UDP connect 는 아무것도 보내지 않는다)
//   shortcut: 사이에 NAT 가 있으면 틀린다. 그때는 그 App 이 못 붙고 까닭이 온다 — 필요해지면 주소를 적는 칸을 둔다
std::string my_address_toward(const std::string& endpoint) {
  const auto colon = endpoint.rfind(':');
  std::string host = endpoint.substr(0, colon);
  if (host.size() > 2 && host.front() == '[') host = host.substr(1, host.size() - 2);
  addrinfo hints{}, *found = nullptr;
  hints.ai_socktype = SOCK_DGRAM;
  if (colon == std::string::npos || ::getaddrinfo(host.c_str(), endpoint.substr(colon + 1).c_str(), &hints, &found) != 0) return {};
  std::string out;
  for (const auto* at = found; at != nullptr && out.empty(); at = at->ai_next) {
    const int fd = ::socket(at->ai_family, SOCK_DGRAM, 0);
    if (fd < 0) continue;
    sockaddr_storage mine{};
    socklen_t size = sizeof(mine);
    char text[NI_MAXHOST] = {};
    if (::connect(fd, at->ai_addr, at->ai_addrlen) == 0 && ::getsockname(fd, reinterpret_cast<sockaddr*>(&mine), &size) == 0 &&
        ::getnameinfo(reinterpret_cast<const sockaddr*>(&mine), size, text, sizeof(text), nullptr, 0, NI_NUMERICHOST) == 0) out = text;
    ::close(fd);
  }
  ::freeaddrinfo(found);
  return out;
}
}  // namespace

srf_engine::net::PeerNetwork& ConnectToMe::network() const {
  if (auto* found = context_.peer_network()) return *found;
  throw i18n::Error("srf-viz.viz_web.this_viz_has_no_network");
}

Json ConnectToMe::about_me() const {
  char mine[17];
  std::snprintf(mine, sizeof(mine), "%016llx", static_cast<unsigned long long>(context_.id()));
  const auto about = Json::parse(context_.services().call<srf_engine::msgs::Empty, srf_engine::msgs::String>("srf/apps/" + std::string(mine), {}).data);
  return about ? *about : Json::object();
}

std::vector<ConnectToMe::Place> ConnectToMe::places(const Json& about) {
  std::vector<Place> out;
  for (const auto& server : about["servers"].as_array()) {
    Place place{server["name"].as_string(), server["address"].as_string(), server["at"].as_string(), server["connect"].as_bool(), 0};
    if (place.connecting)
      for (const auto& link : about["links"].as_array())
        if (link["dir"].as_string() == "out" && link["ready"].as_bool() && link["endpoint"].as_string() == place.at) place.app = id_of(link);
    out.push_back(std::move(place));
  }
  return out;
}

std::vector<ConnectToMe::Place> ConnectToMe::places() const { return places(about_me()); }

std::vector<ConnectToMe::Target> ConnectToMe::targets(double seconds) const {
  std::vector<Target> out;
  const auto about = about_me();
  for (const auto& place : places(about))
    if (place.app != 0) out.push_back({place.name, place.at, true, false});
  if (seconds <= 0.0) return out;
  std::set<std::uint64_t> linked{context_.id()};
  for (const auto& link : about["links"].as_array()) linked.insert(id_of(link));
  for (const auto& app : srf_engine::net::discover(seconds))
    if (linked.insert(app.id).second) out.push_back({app.name, app.host + ":" + std::to_string(app.port), false, app.auth});
  return out;
}

std::string ConnectToMe::ask(PeerServer app) {
  auto& mine = network();
  // 주소가 있으면 주소로만 찾는다: 이름이 같은 다른 App 에게 부탁하지 않는다
  const auto find = [&](const auto& all) { return std::find_if(all.begin(), all.end(), [&](const Place& place) { return app.address.empty() ? place.name == app.name : place.address == app.address || place.at == app.address; }); };
  auto all = places(about_me());
  auto place = find(all);
  const bool known = place != all.end();
  if (known) app.name = place->name;
  else if (app.name.empty() || std::any_of(all.begin(), all.end(), [&](const Place& other) { return other.name == app.name; })) app.name = app.address;
  const bool attached = known && place->app != 0;
  if (known && place->connecting && !attached) throw i18n::Error("srf-viz.app_servers.no_way_to_it", app.name);  // 스스로 붙어 보는 중이다
  if (!attached) {
    app.connect = true;
    if (known) mine.connect_server(app.name);
    else mine.add_server(app);
  }
  const auto leave = [&] { known ? mine.disconnect_server(app.name) : mine.remove_server(app.name); };
  std::string address;
  try {
    all = places(about_me());
    place = find(all);
    if (place == all.end() || place->app == 0) throw i18n::Error("srf-viz.app_servers.no_way_to_it", app.name);
    address = tell(*place);
  } catch (...) {
    if (!attached) {
      try { leave(); } catch (const std::exception&) {}  // 그 사이 사람이 뺐다
    }
    throw;
  }
  try { leave(); } catch (const std::exception&) {}  // 그 App 은 이미 붙어 왔다
  return address;
}

std::string ConnectToMe::tell(const Place& place) {
  auto& mine = network();
  const std::string host = my_address_toward(place.at);
  if (host.empty()) throw i18n::Error("srf-viz.app_servers.no_way_to_it", place.name);
  mine.listen("0.0.0.0");
  srf_engine::msgs::ServerRequest request;
  request.host = host, request.port = mine.port(), request.public_key = mine.public_key();  // 이름은 주지 않는다 (주소가 이름이 된다): 다시 켠 viz 와 이름이 같은 다른 viz 도 부탁할 수 있게
  for (const auto until = std::chrono::steady_clock::now() + kKnown;;) {
    try {
      const auto answer = context_.services().call<srf_engine::msgs::ServerRequest, srf_engine::msgs::TriggerResponse>("app/add_server", request, srf_engine::net::app_id(place.app));
      if (!answer.success) throw std::runtime_error(answer.message);
      return host + ":" + std::to_string(request.port);
    } catch (const srf_engine::ServiceNotFoundError&) {
      if (std::chrono::steady_clock::now() >= until) throw i18n::Error("srf-viz.app_servers.it_does_not_take_requests", place.name);
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
}

}  // namespace srf_viz::core
