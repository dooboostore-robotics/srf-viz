// 실행 옵션: 로봇 여러 대 · 잘못된 값
#include <filesystem>
#include <fstream>

#include "srf_viz/tui/launch/command_line.hpp"
#include "srf_viz/tui/plugin_registry.hpp"
#include "support/check.hpp"

using srf_viz::tui::CommandLine;

TEST(command_line_multiple_robots_and_errors) {
  const std::string token_file = (std::filesystem::temp_directory_path() / "srf_viz_test_token").string();  // 토큰은 파일로만 받는다
  std::ofstream(token_file) << std::string(40, 's') << "\n";
  const char* ok[] = {"viz", "--robot", "pak.local", "--robot", "10.0.0.2:9100", "--plugins", "map,teleop_drone", "--token-file", token_file.c_str()};
  const auto r = CommandLine::parse(9, ok);
  CHECK(r.error.empty() && !r.help);
  CHECK(r.options.robots.size() == 2 && r.options.robots[0] == "pak.local:9000" && r.options.robots[1] == "10.0.0.2:9100");
  CHECK(r.options.plugins.size() == 2 && r.options.plugins[1] == "teleop_drone" && r.options.token == std::string(40, 's'));
  const char* bad_port[] = {"viz", "--robot", "a:99999"};
  CHECK(!CommandLine::parse(3, bad_port).error.empty());
  const char* missing[] = {"viz", "--token-file"};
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
