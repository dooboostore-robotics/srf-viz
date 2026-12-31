#pragma once
// 서비스 부르기: 작업 스레드에서 부르고 답은 Task 로 화면 스레드에 온다. 받을 App 은 부르는 때에 정해진다. 화면 스레드에서
//   services.call_service<TriggerRequest, TriggerResponse>("map_save", {}).then(lifetime_.guard(), [](const auto& r) { ... });
#include <functional>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "srf_engine/context.hpp"
#include "srf_engine/net/app_filter.hpp"
#include "srf_viz/core/dispatcher.hpp"
#include "srf_viz/core/robots.hpp"
#include "srf_viz/core/services/target_reply.hpp"
#include "srf_viz/core/task.hpp"
#include "srf_viz/core/worker.hpp"

namespace srf_viz::core {

class ServiceService {
 public:
  struct Options {
    std::optional<srf_engine::net::AppFilter> app{};  // 없으면 기준 ★ (App 이 하나도 없으면 아무 App)
  };

  ServiceService(srf_engine::Context& context, Dispatcher& dispatcher, Robots& apps, Worker& worker)
      : context_(context), dispatcher_(dispatcher), apps_(apps), worker_(worker) {}
  ServiceService(const ServiceService&) = delete;
  ServiceService& operator=(const ServiceService&) = delete;

  // read: 답을 화면이 쓸 값으로 (작업 스레드에서 돈다). 로봇이 거절했으면 던진다: 까닭이 Task 의 오류가 된다. 없으면 답 그대로
  template <class Req, class Res, class Read = std::identity>
  auto call_service(std::string service, Req request, Read read = {}, const Options& options = {std::nullopt}) {
    return worker_.run(dispatcher_, [&context = context_, service = std::move(service), request = std::move(request), read = std::move(read), to = options.app.value_or(apps_.target())]() -> std::decay_t<std::invoke_result_t<const Read&, Res>> {
      return read(context.services().call<Req, Res>(service, request, to));
    });
  }

  // 대상 모두에게 차례로 (작업 하나)
  template <class Req, class Res>
  Task<std::vector<TargetReply<Res>>> call_service_to_targets(std::string service, Req request) {
    apps_.commanded();
    return worker_.run(dispatcher_, [&context = context_, service = std::move(service), request = std::move(request), targets = apps_.target_filters()] {
      return ask_each<Res>(targets, [&](const auto& to) { return context.services().call<Req, Res>(service, request, to); });
    });
  }

 private:
  srf_engine::Context& context_;
  Dispatcher& dispatcher_;
  Robots& apps_;
  Worker& worker_;
};

}  // namespace srf_viz::core
