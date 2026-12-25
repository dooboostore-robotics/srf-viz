// 터미널 viz (새 OOP 판): srf-viz 기본 기능만. 프로젝트 viz 는 자기 main 에서 registry 에 플러그인을 더한다.
#include <cstdio>

#include "srf_viz/tui/plugins/default_tui_plugins.hpp"
#include "srf_viz/tui/launch/command_line.hpp"
#include "srf_viz/tui/launch/launcher.hpp"

int main(int argc, char** argv) {
  const auto parsed = srf_viz::tui::CommandLine::parse(argc, argv);
  if (parsed.help) {
    std::fputs(srf_viz::tui::CommandLine::usage(argv[0]).c_str(), stdout);
    return 0;
  }
  if (!parsed.error.empty()) {
    std::fprintf(stderr, "[viz-tui] %s\n%s", parsed.error.c_str(), srf_viz::tui::CommandLine::usage(argv[0]).c_str());
    return 1;
  }
  srf_viz::tui::PluginRegistry registry;
  srf_viz::features::DefaultTuiPlugins::add_to(registry);
  return srf_viz::tui::Launcher(parsed.options, std::move(registry)).run();
}
