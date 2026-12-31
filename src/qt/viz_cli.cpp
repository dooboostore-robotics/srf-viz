#include "srf_viz/qt/viz_cli.hpp"

#include <QSettings>

#include <algorithm>
#include <cstdio>
#include <vector>

#include "srf_engine/net/keys.hpp"
#include "srf_engine/util/args.hpp"
#include "srf_engine/util/strings.hpp"
#include "srf_engine/util/i18n/language.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/qt/translator.hpp"

namespace srf_viz::qt {

namespace {

std::vector<std::string> split_list(const std::string& text) {
  std::vector<std::string> result;
  for (const auto& item : srf_engine::strings::split(text, ',')) {
    if (const auto name = srf_engine::strings::trim(item); !name.empty()) result.push_back(name);
  }
  return result;
}

void ensure_plugin(std::vector<std::string>& plugins, const std::string& id) {
  if (std::find(plugins.begin(), plugins.end(), id) == plugins.end()) {
    plugins.push_back(id);
  }
}

void remove_plugin(std::vector<std::string>& plugins, const std::string& id) {
  plugins.erase(std::remove(plugins.begin(), plugins.end(), id), plugins.end());
}

constexpr const char* kUsage =
      "usage: %s [--server HOST[:PORT]] [--secret-key-file FILE] [--server-public-key KEY] [--security on|off] [--fixed-frame FRAME] [--tab 2d|3d|moveit]\n"
      "       [--plugins a,b,...] [--manual|--teleop|--manipulator|--no-manual] [--no-plugins]\n"
      "       [--distance M] [--screenshot PATH] [--duration SEC] [--peer-port PORT] [--config APP_YAML] [--lang en|ko]%s\n  %s\n";

void print_usage(const std::string& program, const VizCliDefaults& defaults) {
  std::printf(kUsage, program.c_str(),
      defaults.usage_extra.empty() ? "" : ("\n       " + defaults.usage_extra).c_str(),
      i18n::tr("srf-viz.viz_cli.server_app_to_connect_to"));
}

}  // namespace

bool parse_viz_options(int argc, char** argv, const VizCliDefaults& defaults, VizOptions& options,
                       bool& help, std::string& error) {
  options = VizOptions{};
  options.fixed_frame = defaults.fixed_frame;
  options.tab = defaults.tab;
  std::string plugins_text = defaults.plugins;
  bool teleop = false;
  bool manipulator = false;
  bool no_manual = false;
  help = false;
  error.clear();

  std::string program = argc > 0 && argv[0] != nullptr ? argv[0] : "viz";
  const std::size_t slash = program.find_last_of('/');
  if (slash != std::string::npos) {
    program = program.substr(slash + 1);
  }

  try {
    const srf_engine::Args args(argc, argv);
    i18n::set_language(i18n::choose_language(args.get("--lang", std::string()), QSettings("srf", "viz").value("language").toString().toStdString()));
    if (args.flag("--help")) {
      print_usage(program, defaults);
      help = true;
      return true;
    }
    if (const auto unknown = args.not_in(kUsage + defaults.usage_extra); !unknown.empty()) {  // 앱 전용 옵션은 usage_extra 에 적힌 것이고 그 앱이 읽는다
      error = i18n::text("srf-viz.common.unknown_option", unknown.front().c_str());
      return false;
    }
    options.screenshot = args.get("--screenshot", options.screenshot);
    options.duration = args.get("--duration", options.duration);
    options.secret_key = srf_engine::net::secret_key_argument(args);  // 없앤 토큰 옵션이면 오류다 (모르는 인자로 넘기지 않는다)
    options.security = srf_engine::net::security_argument(args);
    options.server_public_key = args.get("--server-public-key", options.server_public_key);
    options.config = args.get("--config", options.config);
    options.server = args.get("--server", options.server);
    options.fixed_frame = args.get("--fixed-frame", options.fixed_frame);
    options.tab = args.get("--tab", options.tab);
    options.open_tab = !args.get("--tab", std::string()).empty();
    plugins_text = args.get("--plugins", plugins_text);
    options.distance = args.get("--distance", options.distance);
    const int peer_port = args.get("--peer-port", 0);
    if (peer_port < 0 || peer_port > 65535) {
      error = i18n::text("srf-viz.common.peer_port_takes_a_port", peer_port);
      return false;
    }
    options.peer_port = static_cast<std::uint16_t>(peer_port);
    if (args.flag("--manual")) teleop = manipulator = true;
    teleop = args.flag("--teleop") || teleop;
    manipulator = args.flag("--manipulator") || manipulator;
    no_manual = args.flag("--no-manual");
    if (args.flag("--no-plugins")) plugins_text.clear();
  } catch (const std::exception& exception) {  // 틀린 숫자 · 못 읽는 열쇠 파일 · 없앤 옵션
    error = srf_viz::i18n::local_message(exception);
    return false;
  }

  options.plugins = split_list(plugins_text);
  if (teleop) {
    ensure_plugin(options.plugins, "teleop");
  }
  if (manipulator) {
    ensure_plugin(options.plugins, "manipulator");
  }
  if (no_manual) {
    remove_plugin(options.plugins, "teleop");
    remove_plugin(options.plugins, "manipulator");
  }
  return true;
}

}  // namespace srf_viz::qt
