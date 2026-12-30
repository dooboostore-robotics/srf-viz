#include "srf_viz/web/viz_web_cli.hpp"

#include <cstdio>
#include <stdexcept>
#include <string>

#include "srf_engine/net/keys.hpp"
#include "srf_engine/util/args.hpp"
#include "srf_engine/util/strings.hpp"
#include "srf_engine/util/i18n/error.hpp"
#include "srf_engine/util/i18n/language.hpp"
#include "srf_viz/core/i18n.hpp"
#include "web/tls/certificate_folder.hpp"

namespace srf_viz::web {

namespace {

void print_usage(const std::string& program) {
  std::printf(
      "usage: %s [--server HOST:PORT] [--secret-key-file FILE] [--server-public-key KEY] [--security on|off] [--port PORT] [--bind ADDRESS] [--peer-port PORT] [--www DIR] [--config APP_YAML] [--https FOLDER] [--lang en|ko]\n       %s --make-certificate FOLDER [--name NAME_OR_IP]...\n  %s\n",
      program.c_str(), program.c_str(), i18n::tr("srf-viz.common.server_app_to_connect_to"));
}

// 안 줬으면 "". 줬는데 비었으면 오류: 켜라 한 HTTPS 가 말없이 HTTP 가 되지 않게
std::string folder_argument(const srf_engine::Args& args, const char* name) {
  const auto folder = args.value(name);
  if (folder ? folder->empty() : args.flag(name)) throw i18n::Error("srf-viz.tls.takes_a_folder", name);
  return folder.value_or(std::string());
}

void make_certificate(const std::string& path, const std::vector<std::string>& names) {
  const CertificateFolder folder(path);
  const std::string fingerprint = folder.make(names);
  std::fputs(i18n::text("srf-viz.tls.made", folder.authority(), fingerprint, folder.server_key(), path).c_str(), stdout);
}

void parse_server(const std::string& text, VizWebOptions& options) {
  const std::size_t colon = text.rfind(':');
  if (colon == std::string::npos) {
    options.robot_host = text;
    return;
  }
  options.robot_host = text.substr(0, colon);
  const long long port = srf_engine::strings::to_int(text.substr(colon + 1)).value_or(0);
  options.robot_port = port > 0 && port <= 65535 ? static_cast<std::uint16_t>(port) : 9000;
}

}  // namespace

bool parse_viz_web_options(int argc, char** argv, VizWebOptions& options, bool& done,
                           std::string& error) {
  done = false;
  error.clear();

  std::string program = argc > 0 && argv[0] != nullptr ? argv[0] : "srf_viz_web";
  const std::size_t slash = program.find_last_of('/');
  if (slash != std::string::npos) {
    program = program.substr(slash + 1);
  }

  try {
    const srf_engine::Args args(argc, argv);
    i18n::set_language(i18n::choose_language(args.get("--lang", std::string())));
    if (args.help()) {
      print_usage(program);
      done = true;
      return true;
    }
    options.https_folder = folder_argument(args, "--https");
    const std::string certificate = folder_argument(args, "--make-certificate");
    const auto names = certificate.empty() ? std::vector<std::string>() : args.values("--name");
    options.secret_key = srf_engine::net::secret_key_argument(args);
    options.security = srf_engine::net::security_argument(args);
    options.server_public_key = args.get("--server-public-key", options.server_public_key);
    if (const auto app = args.value("--server")) parse_server(*app, options);
    const int port = args.get("--port", static_cast<int>(options.port));
    if (port <= 0 || port > 65535) {
      error = i18n::text("srf-viz.viz_web_cli.port_takes_a_port_1", port);
      return false;
    }
    options.port = static_cast<std::uint16_t>(port);
    options.bind_address = args.get("--bind", options.bind_address);
    const int peer_port = args.get("--peer-port", static_cast<int>(options.peer_port));
    if (peer_port < 0 || peer_port > 65535) {
      error = i18n::text("srf-viz.common.peer_port_takes_a_port", peer_port);
      return false;
    }
    options.peer_port = static_cast<std::uint16_t>(peer_port);
    options.www_root = args.get("--www", options.www_root);
    options.config = args.get("--config", options.config);
    if (const auto unknown = args.unknown(); !unknown.empty()) {
      error = i18n::text("srf-viz.common.unknown_option", unknown.front().c_str());
      return false;
    }
    if (const auto extra = args.positional(); !extra.empty()) {
      error = i18n::text("srf-viz.common.unknown_option", extra.front().c_str());
      return false;
    }
    if (!certificate.empty()) {
      make_certificate(certificate, names);
      done = true;
    }
  } catch (const std::exception& exception) {  // 틀린 숫자 · 못 읽는 열쇠 파일 · 없앤 옵션
    error = srf_viz::i18n::local_message(exception);
    return false;
  }
  return true;
}

}  // namespace srf_viz::web
