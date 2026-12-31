// 실행 옵션: 로봇 여러 대 · 잘못된 값
#include <unistd.h>

#include <filesystem>

#include "srf_engine/net/keys.hpp"
#include "srf_viz/tui/launch/command_line.hpp"
#include "srf_viz/tui/plugin_registry.hpp"
#include "support/check.hpp"

using srf_viz::tui::CommandLine;

TEST(command_line_multiple_apps_and_errors) {
  const std::string secret_key_file = (std::filesystem::temp_directory_path() / ("srf_viz_test_" + std::to_string(::getpid()) + ".key")).string();  // 비밀키는 파일로만 받는다
  std::filesystem::remove(secret_key_file);
  const std::string open = srf_engine::net::create_secret_key_file(secret_key_file);
  const char* ok[] = {"viz", "--server", "pak.local", "--server", "10.0.0.2:9100", "--plugins", "map,teleop_drone", "--secret-key-file", secret_key_file.c_str(), "--config", "app.yaml"};
  const auto r = CommandLine::parse(11, ok);
  CHECK(r.error.empty() && !r.help);
  CHECK(r.options.servers.size() == 2 && r.options.servers[0] == "pak.local:9000" && r.options.servers[1] == "10.0.0.2:9100");
  CHECK(r.options.plugins.size() == 2 && r.options.plugins[1] == "teleop_drone" && srf_engine::net::public_key_of(r.options.secret_key) == open && r.options.config == "app.yaml");
  const char* one[] = {"viz", "--server", "pak.local", "--server-public-key", open.c_str()};
  CHECK(CommandLine::parse(5, one).options.server_public_key == open);
  const char* both[] = {"viz", "--server", "a", "--server", "b", "--server-public-key", open.c_str()};  // 어느 App 의 것인지 모른다
  CHECK(!CommandLine::parse(7, both).error.empty());
  for (const char* gone : {"--token-file", "--peer-token-file", "--token"}) {
    const char* old[] = {"viz", gone, "x"};
    CHECK(CommandLine::parse(3, old).error.find("--secret-key-file") != std::string::npos);
  }
  const char* bad_port[] = {"viz", "--server", "a:99999"};
  CHECK(!CommandLine::parse(3, bad_port).error.empty());
  const char* missing[] = {"viz", "--secret-key-file"};
  CHECK(!CommandLine::parse(2, missing).error.empty());
  const char* unknown[] = {"viz", "--nope", "1"};
  CHECK(!CommandLine::parse(3, unknown).error.empty());
  const char* help[] = {"viz", "--help"};
  CHECK(CommandLine::parse(2, help).help);
}

TEST(plugin_registry_default_ids_skip_opt_in) {
  srf_viz::tui::PluginRegistry registry;
  registry.add("map", [] { return nullptr; });
  registry.add("teleop_drone", [] { return nullptr; }, false);
  CHECK(registry.default_ids() == std::vector<std::string>({"map"}));
  CHECK(registry.has("teleop_drone") && !registry.has("x"));
}
