#include "srf_viz/tui/launch/command_line.hpp"

#include <charconv>
#include <sstream>
#include <string_view>

#include "srf_engine/net/keys.hpp"
#include "srf_engine/util/args.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::tui {

namespace {
std::optional<std::uint16_t> port_of(std::string_view text) {
  int value = 0;
  const auto [end, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (ec != std::errc() || end != text.data() + text.size() || value <= 0 || value > 65535) return std::nullopt;
  return static_cast<std::uint16_t>(value);
}

std::vector<std::string> split(const std::string& text, char sep) {
  std::vector<std::string> out;
  std::stringstream in(text);
  for (std::string part; std::getline(in, part, sep);) {
    if (!part.empty()) out.push_back(part);
  }
  return out;
}
}  // namespace

CommandLine::Result CommandLine::parse(int argc, const char* const* argv) {
  Result r;
  try {  // 언어부터: 뒤의 오류와 도움말이 그 언어로 나오게
    i18n::set_language(i18n::choose_language(srf_engine::Args(argc, argv).get("--lang", std::string())));
  } catch (const std::exception& error) {
    r.error = srf_viz::i18n::local_message(error);
    return r;
  }
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--help" || arg == "-h") {
      r.help = true;
      return r;
    }
    if (i + 1 >= argc) {
      r.error = i18n::text("A value is missing after %s", arg.c_str());
      return r;
    }
    const std::string value = argv[++i];
    if (arg == "--lang") continue;  // 위에서 봤다
    if (arg == "--security") {
      try {
        r.options.security = srf_engine::net::security_argument(srf_engine::Args({arg, value}));
      } catch (const std::exception& error) {
        r.error = srf_viz::i18n::local_message(error);
        return r;
      }
    } else if (arg == "--server") {
      const auto colon = value.rfind(':');
      const std::string host = colon == std::string::npos ? value : value.substr(0, colon);
      const auto port = colon == std::string::npos ? std::optional<std::uint16_t>(9000) : port_of(std::string_view(value).substr(colon + 1));
      if (host.empty() || !port) {
        r.error = i18n::text("--server takes HOST[:PORT], got %s", value.c_str());
        return r;
      }
      r.options.servers.push_back(host + ":" + std::to_string(*port));
    } else if (arg == "--key-file" || arg == "--token" || arg == "--token-file" || arg == "--peer-token-file") {
      try {
        r.options.secret_key = srf_engine::net::key_argument(srf_engine::Args({arg, value}));  // 없앤 토큰 옵션이면 까닭을 말한다
      } catch (const std::exception& error) {
        r.error = srf_viz::i18n::local_message(error);
        return r;
      }
    } else if (arg == "--server-key") {
      r.options.server_key = value;
    } else if (arg == "--config") {
      r.options.config = value;
    } else if (arg == "--peer-port") {
      const auto port = port_of(value);
      if (!port) {
        r.error = i18n::text("--peer-port takes a port (1 to 65535), got %s", value.c_str());
        return r;
      }
      r.options.peer_port = *port;
    } else if (arg == "--plugins") {
      r.options.plugins = split(value, ',');
    } else if (arg == "--title") {
      r.options.title = value;
    } else if (arg == "--fixed-frame") {
      r.options.fixed_frame = value;
    } else {
      r.error = i18n::text("Unknown option: %s", arg.c_str());
      return r;
    }
  }
  if (!r.options.server_key.empty() && r.options.servers.size() > 1) r.error = tr("--server-key is the public key of one app. For several apps, write one for each in network.servers of --config");
  return r;
}

std::string CommandLine::usage(const std::string& program) {
  return "usage: " + program +
         " [--server HOST[:PORT]]... [--key-file FILE] [--server-key KEY] [--security on|off] [--config APP_YAML] [--peer-port PORT] [--plugins a,b] [--title T] [--fixed-frame F] [--lang en|ko]\n"
         "  " + tr("--server  App to connect to, port 9000 when left out (as in --server pak.local:9000). Without it: 127.0.0.1:9000") + "\n  " + tr("Repeat --server to connect to several apps") + "\n";
}

}  // namespace srf_viz::tui
