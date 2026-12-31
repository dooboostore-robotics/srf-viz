#pragma once

#include <QObject>
#include <QSet>
#include <QString>

#include <memory>

#include "srf_viz/qt/viz_plugin.hpp"

class QDockWidget;
class QLabel;
class QTimer;
class QTreeWidget;

namespace srf_viz::core {
class DiagnosticsModel;
}

namespace srf_viz::qt {

// 진단 패널 (웹 진단 칸과 같다): App 마다 전체 상태와 항목 트리. 모으고 나누는 것은 core::DiagnosticsModel.
// 항목을 펼치면 값이 나온다 (노드면 발행·구독·서비스·액션·파라미터).
class DiagnosticsPlugin final : public QObject, public VizPlugin {
  Q_OBJECT

 public:
  DiagnosticsPlugin();
  ~DiagnosticsPlugin() override;

  void initialize(VizHost& host) override;
  void shutdown() override;

 private:
  void refresh();

  std::unique_ptr<core::DiagnosticsModel> model_;
  QDockWidget* dock_ = nullptr;
  QLabel* summary_ = nullptr;
  QTreeWidget* tree_ = nullptr;
  QTimer* timer_ = nullptr;
  QSet<QString> expanded_;  // 1초마다 트리를 다시 그려도 펼친 항목은 그대로
  bool active_ = false;
};

}  // namespace srf_viz::qt
