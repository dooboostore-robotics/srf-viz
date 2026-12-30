#include "srf_viz/web/web_rpc.hpp"
#include "srf_viz/web/context_link.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <optional>
#include <set>
#include <stdexcept>
#include <thread>
#include <utility>

#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/net/net_protocol.hpp"
#include "srf_engine/msgs/rcl_interfaces.hpp"
#include "srf_engine/parameter_rpc.hpp"
#include "srf_engine/msgs/controller_manager_msgs.hpp"
#include "srf_engine/util/i18n/in_language.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::web {

namespace {

srf_engine::Json parameter_value_json(const srf_engine::msgs::rcl_interfaces::ParameterValue& value) {
  using Type = srf_engine::msgs::rcl_interfaces::ParameterType;
  switch (static_cast<Type>(value.type)) {
    case Type::Bool:
      return srf_engine::Json(value.bool_value);
    case Type::Integer:
      return srf_engine::Json(value.integer_value);
    case Type::Double:
      return srf_engine::Json(value.double_value);
    case Type::String:
      return srf_engine::Json(value.string_value);
    case Type::BoolArray: {
      srf_engine::Json array = srf_engine::Json::array();
      for (const bool item : value.bool_array_value) {
        array.push(srf_engine::Json(item));
      }
      return array;
    }
    case Type::IntegerArray: {
      srf_engine::Json array = srf_engine::Json::array();
      for (const std::int64_t item : value.integer_array_value) {
        array.push(srf_engine::Json(item));
      }
      return array;
    }
    case Type::DoubleArray: {
      srf_engine::Json array = srf_engine::Json::array();
      for (const double item : value.double_array_value) {
        array.push(srf_engine::Json(item));
      }
      return array;
    }
    case Type::StringArray: {
      srf_engine::Json array = srf_engine::Json::array();
      for (const auto& item : value.string_array_value) {
        array.push(srf_engine::Json(item));
      }
      return array;
    }
    case Type::NotSet:
    default:
      return srf_engine::Json();
  }
}

srf_engine::msgs::rcl_interfaces::ParameterValue json_parameter_value(const srf_engine::Json& value,
                                                          std::uint8_t hint) {
  using Type = srf_engine::msgs::rcl_interfaces::ParameterType;
  srf_engine::msgs::rcl_interfaces::ParameterValue result;
  Type type = static_cast<Type>(hint);
  if (type == Type::NotSet) {
    if (value.is_bool()) {
      type = Type::Bool;
    } else if (value.is_number()) {
      type = std::floor(value.as_double()) == value.as_double() ? Type::Integer : Type::Double;
    } else if (value.is_string()) {
      type = Type::String;
    } else if (value.is_array()) {
      const auto& items = value.as_array();
      if (!items.empty() && items.front().is_bool()) {
        type = Type::BoolArray;
      } else if (!items.empty() && items.front().is_string()) {
        type = Type::StringArray;
      } else if (!items.empty() && items.front().is_number() &&
                 std::floor(items.front().as_double()) == items.front().as_double()) {
        type = Type::IntegerArray;
      } else {
        type = Type::DoubleArray;
      }
    }
  }
  result.type = static_cast<std::uint8_t>(type);
  switch (type) {
    case Type::Bool:
      result.bool_value = value.as_bool();
      break;
    case Type::Integer:
      result.integer_value = value.as_int();
      break;
    case Type::Double:
      result.double_value = value.as_double();
      break;
    case Type::String:
      result.string_value = value.as_string();
      break;
    case Type::BoolArray:
      for (const auto& item : value.as_array()) {
        result.bool_array_value.push_back(item.as_bool());
      }
      break;
    case Type::IntegerArray:
      for (const auto& item : value.as_array()) {
        result.integer_array_value.push_back(item.as_int());
      }
      break;
    case Type::DoubleArray:
      for (const auto& item : value.as_array()) {
        result.double_array_value.push_back(item.as_double());
      }
      break;
    case Type::StringArray:
      for (const auto& item : value.as_array()) {
        result.string_array_value.push_back(item.as_string());
      }
      break;
    case Type::NotSet:
    default:
      break;
  }
  return result;
}

std::map<std::string, srf_engine::Json> json_object_map(const srf_engine::Json& value) {
  std::map<std::string, srf_engine::Json> result;
  for (const auto& [key, item] : value.as_object()) {
    result[key] = item;
  }
  return result;
}

}  // namespace

struct WebRpc::Impl {
  explicit Impl(srf_engine::Context& context_value) : context(context_value) {}
  ~Impl() { shutdown(); }

  srf_engine::Context& context;
  std::mutex methods_mutex;
  std::map<std::string, Handler> methods;
  std::map<std::string, MessageHandler> message_methods;
  std::set<std::string> slow_methods;
  struct Task {
    srf_engine::Json id;
    std::string method;
    srf_engine::Json params;
    std::string app;  // 브라우저가 고른 로봇 (App 이름). 처리기가 부르는 서비스 · 액션 · 발행이 그 App 에게만 간다
    std::string lang;  // 그 브라우저의 언어: 답에 든 글을 그 언어로
    Reply reply;
    Send send;
  };
  std::mutex queue_mutex;
  std::condition_variable queue_cv;
  std::deque<Task> queue, slow_queue;  // 오래 걸리는 것은 따로: 그동안 다른 명령이 기다리지 않게
  std::deque<Task> e_stop_queue;       // "e_stop/…" 은 아무것도 기다리지 않는다
  std::thread worker, slow_worker, e_stop_worker;
  std::atomic<bool> stopping{false};
  bool started = false;

  void start() {
    if (started) {
      return;
    }
    started = true;
    stopping.store(false);
    worker = std::thread([this] { loop(queue); });
    slow_worker = std::thread([this] { loop(slow_queue); });
    e_stop_worker = std::thread([this] { loop(e_stop_queue); });
  }

  void shutdown() {
    {
      std::lock_guard<std::mutex> lock(queue_mutex);
      stopping.store(true);
    }
    queue_cv.notify_all();
    for (auto* thread : {&worker, &slow_worker, &e_stop_worker})
      if (thread->joinable()) thread->join();
  }

  void loop(std::deque<Task>& queue) {
    while (true) {
      Task task;
      {
        std::unique_lock<std::mutex> lock(queue_mutex);
        queue_cv.wait(lock, [&] { return stopping.load() || !queue.empty(); });
        if (queue.empty()) {
          if (stopping.load()) {
            return;
          }
          continue;
        }
        task = std::move(queue.front());
        queue.pop_front();
      }
      if (stopping.load()) {
        return;
      }
      Handler handler;
      MessageHandler message_handler;
      {
        std::lock_guard<std::mutex> lock(methods_mutex);
        if (const auto big = message_methods.find(task.method); big != message_methods.end()) message_handler = big->second;
        const auto found = methods.find(task.method);
        if (found != methods.end()) {
          handler = found->second;
        }
      }
      const i18n::InLanguage language(task.lang);
      srf_engine::Json response = srf_engine::Json::object();
      response["id"] = task.id;
      if (!handler && !message_handler) {
        response["ok"] = false;
        response["error"] = "unknown method: " + task.method;
      } else {
        try {
          const Notify notify = [reply = task.reply](const std::string& event,
                                                     const srf_engine::Json& params) {
            srf_engine::Json message = srf_engine::Json::object();
            message["event"] = event;
            message["params"] = params;
            reply(message.dump());
          };
          std::optional<srf_engine::net::detail::PublishTargetScope> target;
          if (!task.app.empty()) {
            const auto app = srf_engine::net::parse_app(task.app);
            srf_engine::net::refuse_nodes(app, "app");  // 처리하는 동안 내는 것이 모두 이 대상에게 간다: 노드 하나로 좁히면 나머지가 말없이 사라진다
            target.emplace(app);
          }
          if (message_handler) {
            Message message = message_handler(task.params);
            srf_engine::net::RpcWriter id;
            id.u32(static_cast<std::uint32_t>(task.id.as_double()));
            message.payload.insert(message.payload.begin(), id.data.begin(), id.data.end());
            if (!task.app.empty()) message.topic += '\0' + task.app;
            if (task.send) task.send(message.topic, srf_engine::net::encode_body({srf_engine::net::kFrameRpcResponse, message.topic, message.kind, std::move(message.payload)}));
            continue;
          }
          srf_engine::Json result = handler(task.params, notify);
          response["ok"] = true;
          response["result"] = std::move(result);
        } catch (const std::exception& error) {
          response["ok"] = false;
          response["error"] = srf_viz::i18n::local_message(error);
        }
      }
      if (task.reply) {
        task.reply(response.dump());
      }
    }
  }
};

WebRpc::WebRpc(srf_engine::Context& context) : impl_(std::make_unique<Impl>(context)) {}
WebRpc::~WebRpc() { shutdown(); }

void WebRpc::add(std::string method, Handler handler, bool slow) {
  std::lock_guard<std::mutex> lock(impl_->methods_mutex);
  if (slow) impl_->slow_methods.insert(method);
  impl_->methods[std::move(method)] = std::move(handler);
}

void WebRpc::add_message(std::string method, MessageHandler handler) {
  std::lock_guard<std::mutex> lock(impl_->methods_mutex);
  impl_->slow_methods.insert(method);
  impl_->message_methods[std::move(method)] = std::move(handler);
}

void WebRpc::start() { impl_->start(); }
void WebRpc::shutdown() { impl_->shutdown(); }

void WebRpc::handle(const std::string& text, Reply reply, Send send) {
  if (text.size() > 1024u * 1024u) {
    srf_engine::Json response = srf_engine::Json::object();
    response["ok"] = false;
    response["error"] = "RPC request too large";
    if (reply) {
      reply(response.dump());
    }
    return;
  }
  const auto parsed = srf_engine::Json::parse(text);
  if (!parsed || !parsed->is_object()) {
    srf_engine::Json response = srf_engine::Json::object();
    response["ok"] = false;
    response["error"] = "invalid JSON";
    if (reply) {
      reply(response.dump());
    }
    return;
  }
  Impl::Task task;
  task.id = (*parsed)["id"];
  task.method = (*parsed)["method"].as_string();
  task.params = (*parsed)["params"];
  task.app = (*parsed)["app"].as_string();
  task.lang = (*parsed)["lang"].as_string();
  task.reply = std::move(reply);
  task.send = std::move(send);
  if (task.method.empty()) {
    srf_engine::Json response = srf_engine::Json::object();
    response["id"] = task.id;
    response["ok"] = false;
    response["error"] = "no method";
    if (task.reply) {
      task.reply(response.dump());
    }
    return;
  }
  {
    std::lock_guard<std::mutex> lock(impl_->queue_mutex);
    bool slow = false;
    {
      std::lock_guard<std::mutex> methods(impl_->methods_mutex);
      slow = impl_->slow_methods.count(task.method) != 0;
    }
    auto& queue = task.method.starts_with("e_stop/") ? impl_->e_stop_queue : slow ? impl_->slow_queue : impl_->queue;
    if (queue.size() >= 256) queue.pop_front();
    queue.push_back(std::move(task));
  }
  impl_->queue_cv.notify_all();  // 줄이 셋이다
}

void register_default_web_rpc(WebRpc& rpc, srf_engine::Context& context) {
  rpc.add("params/get", [&context](const srf_engine::Json& params, const WebRpc::Notify&) {
    srf_engine::msgs::rcl_interfaces::GetParametersRequest request;
    for (const auto& name : params["names"].as_array()) {
      request.names.push_back(name.as_string());
    }
    const std::string node_name = params["node"].as_string();
    const auto response = context.services().call<
        srf_engine::msgs::rcl_interfaces::GetParametersRequest,
        srf_engine::msgs::rcl_interfaces::GetParametersResponse>(node_name + "/get_parameters", request);
    srf_engine::Json values = srf_engine::Json::object();
    for (std::size_t i = 0; i < request.names.size() && i < response.values.size(); ++i) {
      values[request.names[i]] = parameter_value_json(response.values[i]);
    }
    srf_engine::Json result = srf_engine::Json::object();
    result["values"] = std::move(values);
    return result;
  }, true);

  // 읽기 전용 · 설명 (ROS 2 describe_parameters) — 화면이 바꿀 수 없는 칸을 잠근다
  rpc.add("params/describe", [&context](const srf_engine::Json& params, const WebRpc::Notify&) {
    srf_engine::msgs::rcl_interfaces::DescribeParametersRequest request;
    for (const auto& name : params["names"].as_array()) request.names.push_back(name.as_string());
    const auto response = context.services().call<srf_engine::msgs::rcl_interfaces::DescribeParametersRequest,
                                                  srf_engine::msgs::rcl_interfaces::DescribeParametersResponse>(
        params["node"].as_string() + "/describe_parameters", request);
    srf_engine::Json descriptors = srf_engine::Json::object();
    for (const auto& d : response.descriptors) {
      srf_engine::Json one = srf_engine::Json::object();
      one["type"] = static_cast<std::int64_t>(d.type);
      one["read_only"] = d.read_only;
      one["description"] = d.description;
      descriptors[d.name] = std::move(one);
    }
    srf_engine::Json result = srf_engine::Json::object();
    result["descriptors"] = std::move(descriptors);
    return result;
  }, true);

  rpc.add("params/set", [&context](const srf_engine::Json& params, const WebRpc::Notify&) {
    const std::string node_name = params["node"].as_string();
    const auto requested = json_object_map(params["parameters"]);
    // 현재 타입을 먼저 읽어 int/double 구분을 보존한다.
    srf_engine::msgs::rcl_interfaces::GetParametersRequest query;
    for (const auto& [name, value] : requested) {
      (void)value;
      query.names.push_back(name);
    }
    std::map<std::string, std::uint8_t> hints;
    try {
      const auto current = context.services().call<
          srf_engine::msgs::rcl_interfaces::GetParametersRequest,
          srf_engine::msgs::rcl_interfaces::GetParametersResponse>(node_name + "/get_parameters", query);
      for (std::size_t i = 0; i < query.names.size() && i < current.values.size(); ++i) {
        hints[query.names[i]] = current.values[i].type;
      }
    } catch (const std::exception&) {
    }
    srf_engine::msgs::rcl_interfaces::SetParametersRequest request;
    for (const auto& [name, value] : requested) {
      srf_engine::msgs::rcl_interfaces::Parameter parameter;
      parameter.name = name;
      parameter.value = json_parameter_value(value, hints.count(name) ? hints[name] : 0);
      request.parameters.push_back(std::move(parameter));
    }
    const auto response = context.services().call<
        srf_engine::msgs::rcl_interfaces::SetParametersRequest,
        srf_engine::msgs::rcl_interfaces::SetParametersResponse>(node_name + "/set_parameters", request);
    srf_engine::Json results = srf_engine::Json::array();
    for (const auto& item : response.results) {
      srf_engine::Json entry = srf_engine::Json::object();
      entry["successful"] = item.successful;
      entry["reason"] = item.reason;
      results.push(std::move(entry));
    }
    srf_engine::Json result = srf_engine::Json::object();
    result["results"] = std::move(results);
    return result;
  }, true);

  rpc.add("controller/switch", [&context](const srf_engine::Json& params, const WebRpc::Notify&) {
    srf_engine::msgs::controller_manager_msgs::SwitchControllerRequest request;
    for (const auto& item : params["start"].as_array()) {
      request.start_controllers.push_back(item.as_string());
    }
    for (const auto& item : params["stop"].as_array()) {
      request.stop_controllers.push_back(item.as_string());
    }
    request.strictness = params["strictness"].as_int(1);
    const auto response = context.services().call<srf_engine::msgs::controller_manager_msgs::SwitchControllerRequest,
                                                  srf_engine::msgs::controller_manager_msgs::SwitchControllerResponse>(
        "controller_manager/switch_controller", request);
    srf_engine::Json result = srf_engine::Json::object();
    result["ok"] = response.ok;
    result["message"] = response.message;
    return result;
  });

  rpc.add("rl/reload", [&context](const srf_engine::Json&, const WebRpc::Notify&) {
    const auto response = context.services().call<srf_engine::msgs::TriggerRequest, srf_engine::msgs::TriggerResponse>(
        "rl_nav_controller/reload", srf_engine::msgs::TriggerRequest{});
    srf_engine::Json result = srf_engine::Json::object();
    result["ok"] = response.success;
    result["message"] = response.message;
    return result;
  });
}

}  // namespace srf_viz::web
