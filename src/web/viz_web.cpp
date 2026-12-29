#include "srf_viz/web/viz_web.hpp"

#include <arpa/inet.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <unistd.h>

#include <filesystem>
#include <map>

#include "srf_engine/app_config.hpp"
#include "srf_engine/net/keys.hpp"
#include "srf_engine/net/net_peer.hpp"
#include "srf_viz/core/models/apps/app_servers.hpp"
#include "srf_viz/core/models/topics/stats_text.hpp"
#include "srf_viz/core/models/topics/topic_detail.hpp"

#include <algorithm>
#include <csignal>
#include <set>

#include <chrono>
#include <cstdio>
#include <thread>
#include <utility>

#include "srf_engine/msgs.hpp"
#include "srf_engine/net/net_protocol.hpp"
#include "srf_engine/net/app_filter.hpp"
#include "srf_engine/util/json.hpp"
#include "srf_viz/web/http_server.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::web {

namespace {

std::atomic<bool> g_stop{false};

void stop_handler(int) { g_stop.store(true); }

std::vector<ContextLink::TopicSpec> default_forward_topics() {
  using srf_engine::net::Kind;
  // 코어가 쓰는 것만: TF 버퍼 · URDF (로봇 모델 · MoveIt 등 패널이 같이 쓴다) · 진단 · 로그.
  // 지도 · costmap · 경로 · odom · scan … 은 그것을 그리는 플러그인이 configure() 에서 add_topic 으로 더한다.
  std::vector<ContextLink::TopicSpec> topics{
      {"tf", Kind::TF, srf_engine::QOS_TF},
      {"tf_static", Kind::TF, srf_engine::QOS_TF_STATIC},
      {"robot_description", Kind::String, srf_engine::QOS_LATCHED},
      {"joint_states", Kind::JointState, srf_engine::QOS_DEFAULT},
      {"diagnostics", Kind::Diagnostics, srf_engine::QOS_DIAGNOSTICS},
      {"rosout", Kind::Log, srf_engine::QOS_DEFAULT},
  };
  return topics;
}

srf_engine::QoS qos_from_name(const std::string& name) {
  if (name == "sensor" || name == "sensor_data") return srf_engine::QOS_SENSOR_DATA;
  if (name == "latched" || name == "transient_local") return srf_engine::QOS_LATCHED;
  if (name == "command") return srf_engine::QOS_COMMAND;
  if (name == "keep_all") return srf_engine::QOS_KEEP_ALL;  // 나눠 오는 메시 (nvblox_msgs/Mesh) 처럼 하나도 빠지면 안 되는 것
  return srf_engine::QOS_DEFAULT;
}

std::string qos_name(const srf_engine::QoS& qos) {
  if (qos.durability == srf_engine::Durability::TransientLocal) return "latched";
  if (!qos.depth) return "keep_all";
  if (qos.depth.has_value() && *qos.depth == 5) return "sensor";
  if (qos.depth.has_value() && *qos.depth == 1) return "command";
  return "default";
}

}  // namespace

VizWeb::VizWeb(VizWebOptions options, VizWebPluginRegistry registry, srf_engine::Context& context)
    : options_(std::move(options)), registry_(std::move(registry)), context_(&context),
      e_stop_(context), rpc_(std::make_unique<WebRpc>(context)) {
  register_default_web_rpc(*rpc_, context);
  register_topic_rpc();
  register_e_stop_rpc();
}

VizWeb::~VizWeb() { shutdown(); }

bool VizWeb::initialize(std::string& error) {
  if (initialized_) {
    return true;
  }
  if (context_ == nullptr) {
    error = "no Context";
    return false;
  }
  // 플러그인을 만들고 configure() — 토픽·RPC·www 폴더가 서비스 시작 전에 자리 잡는다.
  plugins_.clear();
  plugin_www_.clear();
  for (const auto& id : registry_.ids()) {
    auto plugin = registry_.create(id);
    if (!plugin) {
      continue;
    }
    plugin->configure(*this);
    plugins_.push_back(std::move(plugin));
  }
  manifest_ = manifest_json(plugins_);
  link_ = std::make_unique<ContextLink>(*context_);
  rpc_->start();
  std::vector<std::string> roots;
  if (!options_.overlay_root.empty()) {
    roots.push_back(options_.overlay_root);
  }
  roots.insert(roots.end(), plugin_www_.begin(), plugin_www_.end());
  roots.push_back(options_.www_root);
  server_ = std::make_unique<HttpServer>(
      options_.bind_address, options_.port, std::move(roots),
      [this](const srf_engine::net::Frame& frame) {
        if (link_) {
          (void)link_->send(frame);
        }
      },
      [this] { return manifest_; },
      [this](const std::string& text, HttpServer::TextReply reply, HttpServer::BinaryReply send) {
        rpc_->handle(text, std::move(reply), std::move(send));
      });
  {
    srf_engine::Json views = srf_engine::Json::array();
    for (const auto& id : options_.builtin_views) views.push(id);
    server_->set_builtin_views(views.dump());
  }
  server_->set_packages(context_->packages());  // /package/<패키지>/… — URDF 메시 (App 이 Context::Options::packages 로 준 표)
  link_->set_frame_handler([this](const srf_engine::net::Frame& frame) {
    server_->broadcast_binary(srf_engine::net::encode_body(frame));
  });
  link_->set_status_handler([this](bool connected) {
    app_connected_.store(connected);
    std::printf("[viz-web] robot %s: %s\n", connected ? "connected" : "disconnected",
                link_->endpoint().c_str());
    std::fflush(stdout);
    if (!connected) {
      // 늦게 접속한 브라우저가 끊기기 전 지도를 다시 받지 않게 한다.
      server_->clear_cache();
    }
    server_->broadcast_text(std::string("{\"type\":\"robot\",\"connected\":") +
                            (connected ? "true" : "false") + "}");
  });
  link_->set_incoming_handler([this](const std::vector<srf_engine::net::IncomingMessage>& incoming) {
    srf_engine::Json message = srf_engine::Json::object();
    message["type"] = std::string("incoming");
    srf_engine::Json items = srf_engine::Json::array();
    for (const auto& one : incoming) {
      srf_engine::Json item = srf_engine::Json::object();
      item["topic"] = one.topic;
      item["origin"] = srf_engine::net::app_tag(one.app, one.id, 16);
      item["part"] = static_cast<double>(one.received) / static_cast<double>(std::max<std::size_t>(one.total, 1));
      items.push(std::move(item));
    }
    message["items"] = std::move(items);
    server_->broadcast_text(message.dump());
  });
  // 늦게 붙은 브라우저도 현재 로봇 연결 상태를 바로 받는다.
  server_->set_text_on_connect([this] {
    return std::string("{\"type\":\"robot\",\"connected\":") +
           (app_connected_.load() ? "true" : "false") + "}";
  });
  try {
    server_->start();
    auto topics = default_forward_topics();
    for (const auto& extra : options_.forward_topics) {
      const auto found = std::find_if(topics.begin(), topics.end(),
                                      [&](const ContextLink::TopicSpec& topic) {
                                        return topic.name == extra.name;
                                      });
      if (found == topics.end()) {
        topics.push_back(extra);
      } else {
        *found = extra;
      }
    }
    std::set<std::string> extra_names;
    for (const auto& extra : options_.forward_topics) {
      extra_names.insert(extra.name);
    }
    for (const auto& topic : topics) {
      const std::string source = extra_names.count(topic.name) != 0 ? "project" : "core";
      std::printf("[viz-web] forward %s (kind=%u, source=%s)\n", topic.name.c_str(),
                  static_cast<unsigned>(topic.kind), source.c_str());
      std::string topic_error;
      if (!register_topic(topic, source, true, topic_error)) {
        std::fputs(i18n::text("srf-viz.viz_web.viz_web_cannot_subscribe_to", topic.name, topic_error).c_str(), stderr);
      }
    }
    link_->start();
  } catch (const std::exception& exception) {
    error = srf_viz::i18n::local_message(exception);
    link_->shutdown();
    server_.reset();
    link_.reset();
    return false;
  }
  initialized_ = true;
  error.clear();
  return true;
}

void VizWeb::add_topic(const ContextLink::TopicSpec& topic) {
  for (auto& existing : options_.forward_topics) {
    if (existing.name == topic.name) {
      existing = topic;
      return;
    }
  }
  options_.forward_topics.push_back(topic);
}

void VizWeb::add_www(const std::string& folder) {
  if (std::find(plugin_www_.begin(), plugin_www_.end(), folder) == plugin_www_.end()) {
    plugin_www_.push_back(folder);
  }
}

// 대상 고르기 층의 E-STOP: press {id, level} 는 그 로봇, press {all: true, level} 는 붙어 있는 로봇 모두, reset {id, press}. level 은 토픽과 같은 글 ("0" · "1", 걸리지 않았으면 ""). 바로 답한다 (로봇의 답은 다음 state 에). 브라우저가 0.5 초마다 state 를 묻는다
void VizWeb::register_e_stop_rpc() {
  using EStop = core::EStopModel::EStop;
  const auto state = [this] {
    const auto rows = e_stop_.rows();
    srf_engine::Json out = srf_engine::Json::object();
    out["tooltip"] = core::EStopModel::what_it_stops(rows);
    out["pause_tooltip"] = core::EStopModel::what_it_stops(rows, EStop::HoldTorque);
    auto list = srf_engine::Json::array();
    for (const auto& row : rows) {
      srf_engine::Json one = srf_engine::Json::object();
      one["id"] = srf_engine::net::app_tag("", row.id, 16).substr(1);
      one["label"] = row.label;
      one["text"] = row.text;
      one["tooltip"] = row.reachable ? core::EStopModel::what_it_stops({row}) : row.text;
      one["pause_tooltip"] = row.reachable ? core::EStopModel::what_it_stops({row}, EStop::HoldTorque) : row.text;
      one["press"] = row.press;
      one["level"] = row.level ? srf_engine::hardware::to_number(*row.level) : "";
      one["on"] = row.on;
      one["alarm"] = row.alarm;
      one["reachable"] = row.reachable;
      one["none"] = row.none;
      one["unknown"] = row.unknown;
      one["resettable"] = row.resettable;
      list.push(std::move(one));
    }
    out["robots"] = std::move(list);
    return out;
  };
  const auto id = [](const srf_engine::Json& params) { return std::strtoull(params["id"].as_string().c_str(), nullptr, 16); };
  rpc_->add("e_stop/state", [state](const srf_engine::Json&, const WebRpc::Notify&) { return state(); });
  rpc_->add("e_stop/press", [this, state, id](const srf_engine::Json& params, const WebRpc::Notify&) {
    const EStop level = srf_engine::hardware::e_stop_from(params["level"].as_string());
    if (params["all"].as_bool()) e_stop_.press_all(level);
    else if (!e_stop_.press(id(params), level)) throw srf_engine::i18n::Error("srf-viz.e_stop.gone");
    return state();
  });
  rpc_->add("e_stop/reset", [this, state, id](const srf_engine::Json& params, const WebRpc::Notify&) {
    if (!e_stop_.reset(id(params), params["press"].as_string())) throw srf_engine::i18n::Error("srf-viz.e_stop.gone");
    return state();
  });
}

void VizWeb::register_topic_rpc() {
  rpc_->add("topic/list", [this](const srf_engine::Json&, const WebRpc::Notify&) { return topic_list_json(); });
  // 토픽 하나의 발행자 · 구독자: App · 노드 · 진짜 QoS · 그 App 이 센 받음 · 버림 (브라우저가 토픽 창을 열어 둔 동안만 묻는다)
  rpc_->add("topic/detail", [this](const srf_engine::Json& params, const WebRpc::Notify&) {
    return core::TopicDetail::ask(*context_, params["name"].as_string()).json();
  });
  // App 하나의 전체 소개 (내는 토픽 · 구독 · 서비스 · 직접 연결): 그 App 의 srf/apps/<id> 서비스 (srf/apps 토픽은 가볍게 목록을 뺀다).
  //   app = 꼬리표 "이름#id" (id 16 자리) — App 목록에서 그 App 이 내는 토픽을 보인다
  rpc_->add("app/info", [this](const srf_engine::Json& params, const WebRpc::Notify&) {
    const std::string tag = params["app"].as_string();
    srf_engine::Json out = srf_engine::Json::object();
    try {
      const auto app = srf_engine::net::parse_app(tag);
      if (app.entries().front().id_digits != 16) throw std::invalid_argument("app takes name#id (all 16 digits)");
      const std::string hex = tag.substr(tag.find('#') + 1);
      const auto reply = context_->services().call<srf_engine::msgs::Empty, srf_engine::msgs::String>("srf/apps/" + hex, srf_engine::msgs::Empty{},
                                                                                                      app);
      if (const auto parsed = srf_engine::Json::parse(reply.data)) return *parsed;
      out["error"] = "the answer is not JSON";
    } catch (const std::exception& error) {
      out["error"] = srf_viz::i18n::local_message(error);
    }
    return out;
  });
  const auto public_key = [this] {
    srf_engine::net::PeerNetworkOptions mine;
    mine.secret_key = options_.secret_key;
    if (!options_.config.empty()) srf_engine::AppConfig::load(options_.config).add_tool_network(mine, options_.peer_port != 0, options_.security);
    return srf_engine::net::public_key_of(mine.secret_key);
  };
  // 이 viz 자신의 App (이름 · id): 브라우저가 viz 가 낸 것 (출처 없는 메시지) 을 이 App 의 것으로 보고, App 목록 · 패널 대상에 넣는다
  rpc_->add("viz/self", [this, public_key](const srf_engine::Json&, const WebRpc::Notify&) {
    srf_engine::Json out = srf_engine::Json::object();
    char id[17];
    std::snprintf(id, sizeof(id), "%016llx", static_cast<unsigned long long>(context_->id()));
    out["name"] = context_->name();
    out["id"] = std::string(id);
    // App 더하기 창: 열쇠를 물을지, 상대에게 줄 이 viz 의 공개키, 남길 설정 파일의 이름 (폴더는 말하지 않는다)
    const auto* network = context_->peer_network();
    out["security"] = network != nullptr && network->security();
    if (out["security"].as_bool()) {
      try {
        out["public_key"] = public_key();
      } catch (const std::exception&) {  // 켠 뒤에 파일이 달라졌다: 공개키를 보이지 않을 뿐이다
      }
    }
    out["port"] = static_cast<int>(network != nullptr ? network->port() : 0);  // 다른 App 이 이 viz 로 붙어 오는 자리 (0 = 열지 않았다)
    out["config"] = std::filesystem::path(options_.config).filename().string();
    return out;
  });
  // 켜진 채로 이 viz 가 붙어 가는 서버를 바꾼다 (PeerNetwork 의 같은 이름). 붙을 때까지 3 초를 기다리니 slow
  //   keep: 설정 파일에도 남긴다. 붙은 뒤에 파일을 못 고쳤으면 답의 not_kept 에 까닭 (서버는 더해졌다)
  const auto network = [this]() -> srf_engine::net::PeerNetwork& {
    if (auto* found = context_->peer_network()) return *found;
    throw i18n::Error("srf-viz.viz_web.this_viz_has_no_network");
  };
  const auto in_file = [this](srf_engine::Json& out, const auto& change) {
    if (options_.config.empty()) return;
    try {
      change();
    } catch (const std::exception& error) {
      out["not_kept"] = i18n::local_message(error);
    }
  };
  rpc_->add("app/add_server", [this, network, in_file](const srf_engine::Json& params, const WebRpc::Notify&) {
    std::string address = params["address"].as_string();
    if (!address.empty() && address.find(':') == std::string::npos) address += ":9000";
    srf_engine::net::PeerServer server(address, params["public_key"].as_string());
    server.name = params["name"].as_string();
    server.connect = params["connect"].as_bool(true);
    if (server.name.size() > 255 || address.size() > 262) throw i18n::Error("srf-viz.viz_web.too_long");
    network().add_server(server);
    srf_engine::Json out = srf_engine::Json::object();
    if (params["keep"].as_bool()) in_file(out, [&] { core::keep_server(options_.config, server); });
    return out;
  }, true);
  rpc_->add("app/remove_server", [this, network, in_file](const srf_engine::Json& params, const WebRpc::Notify&) {
    const std::string name = params["name"].as_string();
    network().remove_server(name);
    srf_engine::Json out = srf_engine::Json::object();
    in_file(out, [&] { (void)core::forget_server(options_.config, name); });
    return out;
  }, true);
  rpc_->add("app/connect_server", [network](const srf_engine::Json& params, const WebRpc::Notify&) {
    network().connect_server(params["name"].as_string());
    return srf_engine::Json::object();
  }, true);
  rpc_->add("app/disconnect_server", [network](const srf_engine::Json& params, const WebRpc::Notify&) {
    network().disconnect_server(params["name"].as_string());
    return srf_engine::Json::object();
  }, true);

  // "나에게 붙어 줘": params.app = 꼬리표 "이름#id"
  rpc_->add("app/ask_to_connect", [this, public_key](const srf_engine::Json& params, const WebRpc::Notify&) {
    const auto* own = context_->peer_network();
    srf_engine::Json out = srf_engine::Json::object();
    out["address"] = core::ask_to_connect(*context_, params["app"].as_string(), own != nullptr && own->security() ? public_key() : std::string());
    return out;
  }, true);

  rpc_->add("topic/register", [this](const srf_engine::Json& params, const WebRpc::Notify&) {
    ContextLink::TopicSpec spec;
    spec.name = params["name"].as_string();
    spec.kind = static_cast<srf_engine::net::Kind>(params["kind"].as_int(static_cast<int>(srf_engine::net::Kind::String)));
    spec.qos = qos_from_name(params["qos"].as_string("default"));
    const std::string source = params["source"].as_string("plugin");
    const bool subscribe = params["subscribe"].as_bool(true);
    std::string error;
    if (params["on_demand"].as_bool(false) && server_) server_->set_on_demand(spec.name);  // 듣는다고 알린 브라우저에게만 (http_server.hpp)
    const bool ok = register_topic(spec, source, subscribe, error);
    srf_engine::Json result = srf_engine::Json::object();
    result["ok"] = ok;
    result["subscribed"] = ok && subscribe;
    if (!error.empty()) {
      result["error"] = error;
    }
    return result;
  });

  // app 을 주면 그 App 의 것만 (App 단위 구독 — 끈 App 의 것은 브라우저로 넘기지 않는다). 안 주면 토픽 전체 (네트워크 구독)
  rpc_->add("topic/subscribe", [this](const srf_engine::Json& params, const WebRpc::Notify&) {
    std::string error;
    const std::string app = params["app"].as_string();
    const bool ok = set_topic_subscription(params["name"].as_string(), true, error);
    if (ok && !app.empty()) link_->set_app_muted(params["name"].as_string(), app, false);
    srf_engine::Json result = srf_engine::Json::object();
    result["ok"] = ok;
    if (!error.empty()) {
      result["error"] = error;
    }
    return result;
  });

  rpc_->add("topic/unsubscribe", [this](const srf_engine::Json& params, const WebRpc::Notify&) {
    std::string error;
    const std::string app = params["app"].as_string();
    bool ok = true;
    if (app.empty()) ok = set_topic_subscription(params["name"].as_string(), false, error);
    else if (link_) link_->set_app_muted(params["name"].as_string(), app, true);  // 그 App 만 끈다 (다른 App 의 것은 계속)
    srf_engine::Json result = srf_engine::Json::object();
    result["ok"] = ok;
    if (!error.empty()) {
      result["error"] = error;
    }
    return result;
  });
}

bool VizWeb::register_topic(const ContextLink::TopicSpec& spec, const std::string& source,
                            bool subscribe, std::string& error) {
  if (spec.name.empty()) {
    error = "the topic name is empty";
    return false;
  }
  std::lock_guard<std::mutex> lock(topics_mutex_);
  if (!link_) {
    error = "VizWeb is not initialized";
    return false;
  }
  auto found = topics_.find(spec.name);
  if (found == topics_.end()) {
    TopicEntry entry;
    entry.spec = spec;
    entry.source = source.empty() ? "plugin" : source;
    found = topics_.emplace(spec.name, std::move(entry)).first;
  } else {
    if (found->second.subscribed && found->second.spec.kind != spec.kind) {
      error = tr("srf-viz.viz_web.already_subscribed_with_another_kind");
      return false;
    }
    if (!found->second.subscribed) {
      found->second.spec.kind = spec.kind;
      found->second.spec.qos = spec.qos;
    }
    if (!source.empty()) {
      found->second.source = source;
    }
  }
  if (subscribe && !found->second.subscribed) {
    try {
      if (!link_->subscribe(found->second.spec)) {
        error = tr("srf-viz.viz_web.this_kind_of_message_is");
        return false;
      }
      found->second.subscribed = true;
      // 래치 토픽은 이름 목록이 아니라 QoS로: 늦게 붙은 브라우저도 마지막 값을 받는다
      server_->set_latched(spec.name, found->second.spec.qos.durability == srf_engine::Durability::TransientLocal);
      server_->set_keep_all(spec.name, !found->second.spec.qos.depth);
    } catch (const std::exception& exception) {
      error = srf_viz::i18n::local_message(exception);
      return false;
    }
  }
  return true;
}

bool VizWeb::set_topic_subscription(const std::string& name, bool subscribe,
                                    std::string& error) {
  std::lock_guard<std::mutex> lock(topics_mutex_);
  if (!link_) {
    error = "VizWeb is not initialized";
    return false;
  }
  auto found = topics_.find(name);
  if (found == topics_.end()) {
    error = tr("srf-viz.viz_web.topic_not_registered");
    return false;
  }
  if (found->second.subscribed == subscribe) {
    return true;
  }
  try {
    if (subscribe) {
      if (!link_->subscribe(found->second.spec)) {
        error = tr("srf-viz.common.subscribing_failed");
        return false;
      }
    } else if (!link_->unsubscribe(name)) {
      error = tr("srf-viz.viz_web.unsubscribing_failed");
      return false;
    }
    if (!subscribe && server_) server_->forget(name);
  } catch (const std::exception& exception) {
    error = srf_viz::i18n::local_message(exception);
    return false;
  }
  found->second.subscribed = subscribe;
  return true;
}

srf_engine::Json VizWeb::topic_list_json() const {
  srf_engine::Json array = srf_engine::Json::array();
  std::map<std::string, srf_engine::SubscriptionStats> counted;  // 이 게이트웨이의 구독들이 센 것
  if (context_) for (const auto& info : context_->topics().topic_info()) counted[info.topic] = info.stats;
  {
    std::lock_guard<std::mutex> lock(topics_mutex_);
    for (const auto& [name, entry] : topics_) {
      srf_engine::Json item = srf_engine::Json::object();
      item["name"] = name;
      item["kind"] = static_cast<int>(entry.spec.kind);
      item["source"] = entry.source;
      item["subscribed"] = entry.subscribed;
      item["qos"] = qos_name(entry.spec.qos);
      item["stats"] = srf_engine::to_string(counted[name]);
      item["stats_short"] = core::short_stats(counted[name]);
      item["attention"] = counted[name].attention();
      srf_engine::Json muted = srf_engine::Json::array();  // App 단위로 끈 App 이름들
      if (link_) for (const auto& app : link_->muted_apps(name)) muted.push(app);
      item["muted"] = std::move(muted);
      array.push(std::move(item));
    }
  }
  srf_engine::Json result = srf_engine::Json::object();
  result["topics"] = std::move(array);
  return result;
}

int VizWeb::run() {
  std::string error;
  if (!initialize(error)) {
    std::fprintf(stderr, "srf_viz_web: %s\n", error.c_str());
    return 1;
  }

  g_stop.store(false);
  std::signal(SIGINT, stop_handler);
  std::signal(SIGTERM, stop_handler);
  std::printf("[viz-web] http://%s:%u/  (server %s:%u)\n",
              options_.bind_address == "0.0.0.0" || options_.bind_address == "127.0.0.1" ? "localhost" : options_.bind_address.c_str(),
              static_cast<unsigned>(server_->port()), options_.robot_host.c_str(),
              static_cast<unsigned>(options_.robot_port));
  std::fflush(stdout);
  show_pin();

  while (!stop_.load() && !g_stop.load()) {
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
  }
  shutdown();
  return 0;
}

// PIN 은 켠 터미널에만: stdout 은 실행 스크립트가 로그 파일로 돌리기도 해서 터미널에 바로 쓴다
void VizWeb::show_pin() const {
  const int terminal = ::open("/dev/tty", O_WRONLY | O_NOCTTY | O_CLOEXEC);
  if (terminal < 0) {
    std::printf(tr("srf-viz.viz_web.viz_web_started_without_a"));
    std::fflush(stdout);
    return;
  }
  std::string text = "\n  \033[1;7m PIN " + server_->pin() + " \033[0m  ";
  if (options_.bind_address.rfind("127.", 0) == 0) {
    text += tr("srf-viz.viz_web.open_on_this_pc_only");
  } else {
    text += tr("srf-viz.viz_web.enter_it_on_other_devices");
    std::vector<std::string> addresses{options_.bind_address};
    if (ifaddrs* interfaces = nullptr; options_.bind_address == "0.0.0.0" && ::getifaddrs(&interfaces) == 0) {
      addresses.clear();
      for (const ifaddrs* it = interfaces; it != nullptr; it = it->ifa_next) {
        if (it->ifa_addr == nullptr || it->ifa_addr->sa_family != AF_INET || (it->ifa_flags & IFF_LOOPBACK) != 0) continue;
        char address[INET_ADDRSTRLEN] = {};
        (void)::inet_ntop(AF_INET, &reinterpret_cast<const sockaddr_in*>(it->ifa_addr)->sin_addr, address, sizeof(address));
        addresses.push_back(address);
      }
      ::freeifaddrs(interfaces);
    }
    for (const auto& address : addresses) text += "    http://" + address + ":" + std::to_string(server_->port()) + "/\n";
  }
  text += "\n";
  if (::write(terminal, text.data(), text.size()) < 0) std::printf(tr("srf-viz.viz_web.viz_web_cannot_write_the"));
  ::close(terminal);
}

void VizWeb::stop() { stop_.store(true); }

void VizWeb::shutdown() {
  if (link_) {
    link_->set_frame_handler({});
    link_->set_status_handler({});
    link_->shutdown();
  }
  server_.reset();
  rpc_->shutdown();
  {
    std::lock_guard<std::mutex> lock(topics_mutex_);
    topics_.clear();
  }
  link_.reset();
  initialized_ = false;
}

std::uint16_t VizWeb::port() const { return server_ ? server_->port() : 0; }

bool VizWeb::connected() const { return link_ && link_->connected(); }

}  // namespace srf_viz::web
