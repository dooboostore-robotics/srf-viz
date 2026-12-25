#pragma once
// 서비스 호출처럼 막힐 수 있는 일을 작업 스레드에서 돌리고, 끝나면 결과를 GUI 스레드에서 받는다 (원격 로봇이 늦게 답해도 화면이 멈추지 않게).
//   run_in_background(this, [=] { return node.call_service<Req, Res>(...); },
//                     [this](std::optional<Res> res, const std::string& error) { ... });  // error 가 비면 성공
//   owner (보통 플러그인 위젯) 가 먼저 사라지면 done 은 불리지 않는다.
// shortcut: 작업 스레드는 떼어 둔다 (끝날 때 기다리지 않는다) — 서비스 호출은 RPC 시간 제한 안에 끝나지만, 그 사이 앱이 닫혀 노드가 사라지면
//   위험하다. 닫을 때 기다려야 하면 플러그인 shutdown 에서 진행 중인 수를 세어 기다리게 바꾼다.
#include <QCoreApplication>
#include <QMetaObject>
#include <QObject>
#include <QPointer>

#include <exception>
#include <optional>
#include <string>
#include <thread>
#include <utility>

#include "srf_viz/core/i18n.hpp"

namespace srf_viz::qt {

template <class Work, class Done>
void run_in_background(QObject* owner, Work work, Done done) {
  using Result = decltype(work());
  QPointer<QObject> guard(owner);
  std::thread([guard, work = std::move(work), done = std::move(done)]() mutable {
    std::optional<Result> result;
    std::string error;
    try {
      result = work();
    } catch (const std::exception& e) {
      error = srf_engine::i18n::local_message(e);
      if (error.empty()) error = i18n::tr("srf-viz.common.failed");
    }
    QMetaObject::invokeMethod(
        QCoreApplication::instance(),
        [guard, done = std::move(done), result = std::move(result), error = std::move(error)]() mutable {
          if (guard) done(std::move(result), error);
        },
        Qt::QueuedConnection);
  }).detach();
}

}  // namespace srf_viz::qt
