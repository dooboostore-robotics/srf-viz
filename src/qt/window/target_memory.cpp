#include "window/target_memory.hpp"

#include <QSettings>
#include <QStringList>

#include "srf_viz/qt/viz_model.hpp"

namespace srf_viz::qt {

TargetMemory::TargetMemory(VizModel& model) : model_(model) {
  const QSettings settings("srf", "viz");
  std::vector<std::string> wanted;
  for (const auto& name : settings.value("targets").toStringList()) wanted.push_back(name.toStdString());
  model_.prefer_targets(std::move(wanted), settings.value("target_reference").toString().toStdString());
}

void TargetMemory::keep() {
  const auto targets = model_.targets();
  if (targets.empty()) return;
  QStringList names;
  for (const auto& name : targets) names << QString::fromStdString(name);
  QSettings settings("srf", "viz");
  const auto keep = [&settings](const char* key, const QVariant& value) {
    if (settings.value(key) != value) settings.setValue(key, value);  // 1 초마다 온다: 바뀐 때만. 쓰면 창이 디스크를 기다린다
  };
  keep("targets", names.size() == 1 ? QVariant(names.front()) : QVariant(names));  // 하나뿐인 목록은 파일에서 글로 읽힌다
  keep("target_reference", QString::fromStdString(model_.focus_robot()));
}

}  // namespace srf_viz::qt
