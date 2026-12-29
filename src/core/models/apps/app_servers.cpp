#include "srf_viz/core/models/apps/app_servers.hpp"

#include <fstream>
#include <iterator>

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

}  // namespace srf_viz::core
