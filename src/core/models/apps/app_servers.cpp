#include "srf_viz/core/models/apps/app_servers.hpp"

#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <fstream>
#include <iterator>

#include "srf_engine/msgs.hpp"
#include "srf_engine/net/app_filter.hpp"
#include "srf_engine/util/yaml.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

namespace {
// 이 파일에 적힌 그대로 (extends 를 풀지 않는다: 물려받은 값이 이 파일에 적히지 않게)
srf_engine::Json written(const std::string& config) {
  std::ifstream file(config, std::ios::binary);
  if (!file) throw i18n::Error("srf-viz.app_servers.cannot_read", config);
  auto root = srf_engine::yaml::parse(std::string(std::istreambuf_iterator<char>(file), {}));
  return root.is_object() ? root : srf_engine::Json::object();
}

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

void keep_server(const std::string& config, const srf_engine::net::PeerServer& server) {
  auto root = written(config);
  const auto colon = server.address.rfind(':');
  auto& entry = root["network"]["servers"][server.name.empty() ? server.address : server.name];
  entry["host"] = server.address.substr(0, colon);
  entry["port"] = std::stoi(server.address.substr(colon + 1));
  if (!server.public_key.empty()) entry["public_key"] = server.public_key;
  entry["connect"] = true;  // 지금 꺼져 있어도 다음에 켤 때는 붙어 본다
  srf_engine::yaml::save_update(root, config, config);
}

bool forget_server(const std::string& config, const std::string& name) {
  auto root = written(config);
  if (!root["network"]["servers"].contains(name)) return false;
  auto left = srf_engine::Json::object();
  for (const auto& [other, server] : root["network"]["servers"].as_object())
    if (other != name) left[other] = server;
  root["network"]["servers"] = left;
  srf_engine::yaml::save_update(root, config, config);
  return true;
}

std::string ask_to_connect(srf_engine::Context& context, const std::string& app, const std::string& public_key) {
  auto* network = context.peer_network();
  if (network == nullptr || network->port() == 0) throw i18n::Error("srf-viz.app_servers.this_viz_is_not_open");
  if (!network->security()) throw i18n::Error("srf-viz.app_servers.only_with_security");
  const auto target = srf_engine::net::parse_app(app);
  const auto hash = app.rfind('#');
  const auto id = hash == std::string::npos ? 0 : std::strtoull(app.c_str() + hash + 1, nullptr, 16);
  const auto peers = network->peers();
  auto direct = std::find_if(peers.begin(), peers.end(), [&](const auto& peer) { return peer.id == id; });
  if (direct == peers.end()) direct = peers.begin();  // 다른 App 을 거쳐 닿는다: 그 App 으로 가는 길의 주소
  const std::string host = direct == peers.end() ? "" : my_address_toward(direct->endpoint);
  if (host.empty()) throw i18n::Error("srf-viz.app_servers.no_way_to_it", app);
  srf_engine::msgs::ServerRequest request;
  request.host = host, request.port = network->port(), request.public_key = public_key, request.name = context.name();
  try {
    const auto answer = context.services().call<srf_engine::msgs::ServerRequest, srf_engine::msgs::TriggerResponse>("app/add_server", request, target);
    if (!answer.success) throw std::runtime_error(answer.message);
  } catch (const srf_engine::ServiceNotFoundError&) {
    throw i18n::Error("srf-viz.app_servers.it_does_not_take_requests", app);
  }
  // 이쪽에서 붙어 가던 자리: srf/apps 의 소개에서 그 App 으로 나간 연결의 서버
  char mine[17];
  std::snprintf(mine, sizeof(mine), "%016llx", static_cast<unsigned long long>(context.id()));
  const auto about = srf_engine::Json::parse(context.services().call<srf_engine::msgs::Empty, srf_engine::msgs::String>("srf/apps/" + std::string(mine), {}).data);
  if (about) {
    for (const auto& link : (*about)["links"].as_array()) {
      if (link["dir"].as_string() != "out" || std::strtoull(link["id"].as_string().c_str(), nullptr, 16) != id) continue;
      for (const auto& server : (*about)["servers"].as_array())
        if (server["connect"].as_bool() && server["at"].as_string() == link["endpoint"].as_string()) network->disconnect_server(server["name"].as_string());
    }
  }
  return host + ":" + std::to_string(request.port);
}

}  // namespace srf_viz::core
