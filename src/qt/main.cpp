#include <QApplication>

#include <cstdio>
#include <string>
#include <utility>

#include "srf_engine/app.hpp"
#include "srf_engine/app_config.hpp"
#include "srf_viz/qt/plugins/registry.hpp"
#include "srf_viz/qt/viz.hpp"
#include "srf_viz/qt/viz_cli.hpp"
#include "srf_viz/core/i18n.hpp"

int main(int argc, char** argv) {
  QApplication application(argc, argv);

  srf_viz::qt::VizCliDefaults defaults;
  defaults.fixed_frame = "odom";
  defaults.tab = "3d";
  defaults.plugins = "diagnostics,apps";

  srf_viz::qt::VizOptions options;
  bool help = false;
  std::string error;
  if (!srf_viz::qt::parse_viz_options(argc, argv, defaults, options, help, error)) {
    std::fprintf(stderr, "[viz] %s\n", error.c_str());
    return 1;
  }
  if (help) {
    return 0;
  }

  srf_viz::qt::VizPluginRegistry registry;
  srf_viz::qt::register_qt_plugins(registry, options.plugins);

  // 원격 Viz도 별도 net::Client 대신 App + PeerNetwork를 쓴다.
  auto network = srf_viz::qt::peer_network_options(options);
  try {
    (options.config.empty() ? srf_engine::AppConfig() : srf_engine::AppConfig::load(options.config)).add_tool_network(network, options.peer_port != 0, options.security);  // security · secret_key_file · clients · servers · apps
  } catch (const std::exception& exception) {
    std::fprintf(stderr, "[viz] %s\n", srf_viz::i18n::local_message(exception).c_str());
    return 1;
  }
  srf_engine::App app(nullptr, network);
  srf_viz::qt::Viz viz(app.context(), std::move(options), std::move(registry));
  if (!viz.initialize(error)) {
    std::fprintf(stderr, "[viz] %s\n", error.c_str());
    return 1;
  }
  return viz.run();
}
