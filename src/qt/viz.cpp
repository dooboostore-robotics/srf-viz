#include "srf_viz/qt/viz.hpp"

#include <QApplication>
#include <QTimer>

#include <cstdio>
#include <utility>

#include "srf_viz/qt/viz_window.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::qt {

namespace {

struct ServerAddress {
  std::string host;
  std::uint16_t port = 9000;
};

ServerAddress parse_server(const std::string& text) {
  ServerAddress address;
  const std::size_t colon = text.rfind(':');
  if (colon == std::string::npos) {
    address.host = text;
    return address;
  }
  address.host = text.substr(0, colon);
  try {
    address.port = static_cast<std::uint16_t>(std::stoi(text.substr(colon + 1)));
  } catch (...) {
    address.port = 9000;
  }
  return address;
}

}  // namespace

srf_engine::net::PeerNetworkOptions peer_network_options(const VizOptions& options) {
  srf_engine::net::PeerNetworkOptions network;
  network.trust_known_apps = true;  // 보기만 하는 App: 이 viz 에 목록 (clients) 이 있어도, 공개키를 아는 로봇의 지도 · 스캔을 받는다
  network.standby = true;  // 붙을 서버 없이 켜도 화면에서 붙고, 다른 App 이 붙어 오게 한다
  network.name = "srf_viz";
  network.secret_key = options.secret_key;
  network.relay.enabled = options.peer_port != 0;  // 다른 앱이 이 Viz 를 거쳐 붙을 때만 중계 — 아니면 로봇끼리 토픽을 넘기는 허브가 된다
  if (!options.server.empty()) {
    const ServerAddress address = parse_server(options.server);
    network.add_server(address.host, address.port, options.server_public_key);
  }
  if (options.peer_port != 0) {  // 다른 srf 앱이 이 Viz 를 거쳐 로봇에 붙는다 (--config 의 network.clients 에 적은 것만, security: false 면 누구나) — 로봇은 한 번만 보낸다
    network.host = "0.0.0.0";
    network.port = options.peer_port;
    network.announce = false;
  }
  return network;
}

Viz::Viz(srf_engine::Context& context, VizOptions options, VizPluginRegistry registry)
    : context_(&context), options_(std::move(options)), registry_(std::move(registry)) {}

Viz::~Viz() {
  if (status_timer_ != nullptr) {
    status_timer_->stop();
  }
  window_.reset();
}

bool Viz::initialize(std::string& error) {
  if (initialized_) {
    return true;
  }
  window_ = std::make_unique<VizWindow>(*context_, nullptr, options_.config, options_.builtin_views);
  window_->set_fixed_frame(options_.fixed_frame);
  window_->load_plugins(registry_, options_.plugins);
  window_->add_scene_views();  // without the plugin "apps" nobody asked for them
  window_->set_tab(options_.tab, options_.open_tab);
  if (options_.distance > 0.0) {
    window_->set_camera_distance(options_.distance);
  }
  update_connection_status();
  window_->show();

  status_timer_ = new QTimer(window_.get());
  QObject::connect(status_timer_, &QTimer::timeout, window_.get(),
                   [this] { update_connection_status(); });
  status_timer_->start(1000);

  if (!options_.screenshot.empty()) {
    QTimer::singleShot(static_cast<int>(options_.duration * 1000.0), window_.get(), [this] {
      const bool saved = window_->save_screenshot(QString::fromStdString(options_.screenshot));
      std::printf("%s%s\n", saved ? "screenshot saved: " : "screenshot failed: ",
                  options_.screenshot.c_str());
      QApplication::exit(saved ? 0 : 2);
    });
  }
  initialized_ = true;
  error.clear();
  return true;
}

void Viz::update_connection_status() {
  if (window_ == nullptr || context_ == nullptr) {
    return;
  }
  bool connected = true;
  std::string endpoint = "local";
  if (const auto* peer = context_->peer_network()) {
    const auto endpoints = peer->peer_endpoints();
    connected = !endpoints.empty();
    if (endpoints.empty()) {
      endpoint = tr("srf-viz.viz.waiting_for_a_connection");
    } else {
      endpoint = "";
      for (std::size_t i = 0; i < endpoints.size(); ++i) {
        if (i != 0) {
          endpoint += ",";
        }
        endpoint += endpoints[i];
      }
    }
  }
  window_->set_connection_status(connected, endpoint);
}

int Viz::run() {
  if (!initialized_) {
    std::string error;
    if (!initialize(error)) {
      std::fprintf(stderr, "[viz] %s\n", error.c_str());
      return 1;
    }
  }
  return QApplication::exec();
}

}  // namespace srf_viz::qt
