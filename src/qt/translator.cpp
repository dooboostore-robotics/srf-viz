#include "srf_viz/qt/translator.hpp"

#include <QApplication>
#include <QSet>
#include <QWidget>
#include "srf_engine/util/i18n/language.hpp"

namespace srf_viz::qt {

void Translator::set_language(const i18n::Language& language) {
  i18n::set_language(language);
  QSet<QObject*> nodes;
  for (QWidget* widget : QApplication::allWidgets()) {
    nodes.insert(widget);
    for (QObject* child : widget->findChildren<QObject*>(Qt::FindDirectChildrenOnly)) nodes.insert(child);  // QAction
  }
  for (QObject* node : std::as_const(nodes)) {
    const QVariantMap said = node->property(kSaid).toMap();
    for (auto it = said.begin(); it != said.end(); ++it) {
      const QByteArray shown = it.key().toUtf8();
      const QStringList kept = it.value().toStringList();
      if (node->property(shown).toString() == kept[1]) say(node, kept[0], shown);  // 그 사이 다른 글을 썼으면 그대로
    }
  }
  emit language_changed();
  for (QWidget* widget : QApplication::allWidgets()) widget->update();  // 그리면서 옮기는 글
}

}  // namespace srf_viz::qt
