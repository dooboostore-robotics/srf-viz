#include "srf_viz/tui/launch/command_line.hpp"

#include <charconv>
#include <sstream>
#include <string_view>

#include "srf_engine/net/net_peer.hpp"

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
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--help" || arg == "-h") {
      r.help = true;
      return r;
    }
    if (i + 1 >= argc) {
      r.error = arg + " 뒤에 값이 없습니다";
      return r;
    }
    const std::string value = argv[++i];
    if (arg == "--robot") {
      const auto colon = value.rfind(':');
      const std::string host = colon == std::string::npos ? value : value.substr(0, colon);
      const auto port = colon == std::string::npos ? std::optional<std::uint16_t>(9000) : port_of(std::string_view(value).substr(colon + 1));
      if (host.empty() || !port) {
        r.error = "--robot 값이 잘못됐습니다 (HOST[:PORT]): " + value;
        return r;
      }
      r.options.robots.push_back(host + ":" + std::to_string(*port));
    } else if (arg == "--token-file" || arg == "--peer-token-file") {
      try {
        (arg == "--token-file" ? r.options.token : r.options.peer_token) = srf_engine::net::read_token_file(value);
      } catch (const std::exception& error) {
        r.error = error.what();
        return r;
      }
    } else if (arg == "--peer-port") {
      const auto port = port_of(value);
      if (!port) {
        r.error = "--peer-port 값이 잘못됐습니다: " + value;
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
      r.error = "모르는 옵션: " + arg;
      return r;
    }
  }
  return r;
}

std::string CommandLine::usage(const std::string& program) {
  return "usage: " + program +
         " [--robot HOST[:PORT]]... [--token-file FILE] [--peer-port PORT] [--peer-token-file FILE] [--plugins a,b] [--title T] [--fixed-frame F]\n"
         "  --robot 을 여러 번 주면 로봇 여러 대에 같이 붙는다 (기본 127.0.0.1:9000)\n";
}

}  // namespace srf_viz::tui
