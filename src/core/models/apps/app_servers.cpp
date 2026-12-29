#include "srf_viz/core/models/apps/app_servers.hpp"

#include <filesystem>
#include <fstream>
#include <iterator>

#include "srf_engine/util/strings.hpp"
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

template <class Change>
std::string in_file(const std::string& config, Change change) {
  if (config.empty()) return {};
  try {
    change();
    return {};
  } catch (const std::exception& error) {
    return i18n::local_message(error);
  }
}
}  // namespace

srf_engine::net::PeerServer AppServers::typed(const std::string& address, const std::string& name, const std::string& public_key) {
  srf_engine::net::PeerServer out(srf_engine::strings::trim(address), srf_engine::strings::trim(public_key));
  if (!out.address.empty() && out.address.find(':') == std::string::npos) out.address += ":9000";
  out.name = srf_engine::strings::trim(name);
  if (out.name.size() > 255 || out.address.size() > 262) throw i18n::Error("srf-viz.viz_web.too_long");
  return out;
}

std::vector<AppServers::Server> AppServers::list() const {
  std::vector<Server> out;
  for (const auto& place : asks_.places()) out.push_back({place.name, place.address, place.at, place.app != 0 ? State::On : place.connecting ? State::Trying : State::Off});
  return out;
}

std::vector<ConnectToMe::Target> AppServers::find(double seconds) const {
  auto out = asks_.targets(seconds);
  std::erase_if(out, [](const auto& app) { return app.attached; });
  return out;
}

std::string AppServers::add(const srf_engine::net::PeerServer& server, bool keep) {
  asks_.network().add_server(server);
  return keep ? in_file(config_, [&] { keep_server(config_, server); }) : std::string();
}

std::string AppServers::remove(const std::string& name) {
  asks_.network().remove_server(name);
  return in_file(config_, [&] { (void)forget_server(config_, name); });
}

std::string AppServers::config_name() const { return std::filesystem::path(config_).filename().string(); }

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

}  // namespace srf_viz::core
