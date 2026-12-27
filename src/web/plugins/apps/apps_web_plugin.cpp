#include "apps_web_plugin.hpp"

#include <cstdio>
#include <stdexcept>
#include <string>

#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/net/net_peer.hpp"
#include "srf_engine/net/net_protocol.hpp"
#include "srf_engine/qos.hpp"
#include "srf_engine/util/json.hpp"
#include "srf_viz/web/web_rpc.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::web {

AppsWebPlugin::AppsWebPlugin() : VizWebPlugin({"apps", "Apps", "/plugins/apps.js"}) {}

void AppsWebPlugin::configure(VizWebHost& host) {
  host.add_topic({"srf/apps", srf_engine::net::Kind::String, srf_engine::QOS_DEFAULT});
  auto& context = host.context();
  host.rpc().add("apps/detail", [&context](const srf_engine::Json& params, const WebRpc::Notify&) {
    const std::string id = params["id"].as_string();
    if (id.size() != 16 || id.find_first_not_of("0123456789abcdef") != std::string::npos) {
      throw std::runtime_error("apps/detail: the id has 16 hex digits");  // 서비스 이름에 그대로 들어간다
    }
    const auto reply =
        context.services().call<srf_engine::msgs::Empty, srf_engine::msgs::String>("srf/apps/" + id, {});
    auto json = srf_engine::Json::parse(reply.data);
    if (!json) throw std::runtime_error("apps/detail: the answer is not JSON");
    return *json;
  });
  // 로봇 찾기 (Apps 탭): 같은 네트워크에서 알림 (UDP 비콘) 을 보내는 SRF App — 이 viz 에 아직 안 붙은 로봇도 보인다.
  //   port = 로봇이 붙어 오는 이 viz 의 자리 (--peer-port, 듣지 않으면 0) — 안내 글에 쓴다. seconds 0 = 찾지 않고 port 만
  host.rpc().add("apps/discover", [&context](const srf_engine::Json& params, const WebRpc::Notify&) {
    srf_engine::Json out = srf_engine::Json::object();
    const auto* network = context.peer_network();
    out["port"] = static_cast<double>(network != nullptr ? network->port() : 0);
    out["self"] = context.name();
    char id[17];  // 이 viz App 의 id — 그 srf/apps 에 실린 시계 차이가 화면의 기준이다
    std::snprintf(id, sizeof(id), "%016llx", static_cast<unsigned long long>(context.id()));
    out["self_id"] = std::string(id);
    srf_engine::Json list = srf_engine::Json::array();
    const double seconds = params["seconds"].as_double(1.5);
    if (seconds > 0.0) {
      for (const auto& found : srf_engine::net::discover(seconds < 5.0 ? seconds : 5.0)) {
        srf_engine::Json entry = srf_engine::Json::object();
        entry["name"] = found.name;
        entry["host"] = found.host;
        entry["port"] = static_cast<double>(found.port);
        entry["auth"] = found.auth;
        std::snprintf(id, sizeof(id), "%016llx", static_cast<unsigned long long>(found.id));
        entry["id"] = std::string(id);
        list.push(std::move(entry));
      }
    }
    out["apps"] = std::move(list);
    return out;
  });
}

}  // namespace srf_viz::web
