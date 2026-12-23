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
#include <stdexcept>
#include <thread>
#include <utility>

#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/net/origin.hpp"
#include "srf_engine/msgs/rcl_interfaces.hpp"
#include "srf_engine/parameter_rpc.hpp"
#include "srf_engine/msgs/controller_manager_msgs.hpp"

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
  struct Task {
    srf_engine::Json id;
    std::string method;
    srf_engine::Json params;
    std::string app;  // 브라우저가 고른 로봇 (App 이름). 처리기가 부르는 서비스 · 액션 · 발행이 그 App 에게만 간다
    Reply reply;
  };
  std::mutex queue_mutex;
  std::condition_variable queue_cv;
  std::deque<Task> queue;
  std::thread worker;
  std::atomic<bool> stopping{false};
  bool started = false;

  void start() {
    if (started) {
      return;
    }
    started = true;
    stopping.store(false);
    worker = std::thread([this] { loop(); });
  }

  void shutdown() {
    stopping.store(true);
    queue_cv.notify_all();
    if (worker.joinable()) {
      worker.join();
    }
  }

  void loop() {
    while (true) {
      Task task;
      {
        std::unique_lock<std::mutex> lock(queue_mutex);
        queue_cv.wait(lock, [this] { return stopping.load() || !queue.empty(); });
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
      {
        std::lock_guard<std::mutex> lock(methods_mutex);
        const auto found = methods.find(task.method);
        if (found != methods.end()) {
          handler = found->second;
        }
      }
      srf_engine::Json response = srf_engine::Json::object();
      response["id"] = task.id;
      if (!handler) {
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
          if (!task.app.empty()) target.emplace(srf_engine::net::parse_app(task.app));
          srf_engine::Json result = handler(task.params, notify);
          response["ok"] = true;
          response["result"] = std::move(result);
        } catch (const std::exception& error) {
          response["ok"] = false;
          response["error"] = error.what();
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

void WebRpc::add(std::string method, Handler handler) {
  std::lock_guard<std::mutex> lock(impl_->methods_mutex);
  impl_->methods[std::move(method)] = std::move(handler);
}

void WebRpc::start() { impl_->start(); }
void WebRpc::shutdown() { impl_->shutdown(); }

void WebRpc::handle(const std::string& text, Reply reply) {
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
  task.reply = std::move(reply);
  if (task.method.empty()) {
    srf_engine::Json response = srf_engine::Json::object();
    response["id"] = task.id;
    response["ok"] = false;
    response["error"] = "method가 없다";
    if (task.reply) {
      task.reply(response.dump());
    }
    return;
  }
  {
    std::lock_guard<std::mutex> lock(impl_->queue_mutex);
    if (impl_->queue.size() >= 256) {
      impl_->queue.pop_front();
    }
    impl_->queue.push_back(std::move(task));
  }
  impl_->queue_cv.notify_one();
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
  });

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
  });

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
  });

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
