#pragma once
// Qt 의 tr("…") 도 artifacts/lang/*.yaml 의 키를 받게 한다 (Qt 의 자리표 %1 도 된다). VizWindow 가 처음에 한 번 넣는다.
// 언어는 도중에 바뀐다 (웹의 utils/i18n.ts 와 같은 이름 · 같은 뜻):
//   say(new QLabel(parent), "키")          칸에 글을 쓰고 키를 적어 둔다. 언어가 바뀌면 그 글을 다시 쓴다
//   say(button, "키", "toolTip")           글이 아닌 자리 (Qt 의 property 이름)
//   on_language(owner, [=] { … })          그 밖의 것 (탭 · 머리 · 고르는 칸 · 값이 든 글): 지금, 그리고 바뀔 때마다 부른다
// 그릴 때마다 tr() 을 부르는 글은 아무것도 안 해도 된다
#include <QCoreApplication>
#include <QPointer>
#include <QTranslator>
#include <QVariantMap>

#include <functional>
#include <utility>

#include "srf_viz/core/i18n.hpp"
#include "srf_engine/util/i18n/language.hpp"

namespace srf_viz::qt {

class Translator : public QTranslator {
  Q_OBJECT
 public:
  static Translator& instance() {
    static QPointer<Translator> one;  // 앱과 함께 사라진다
    if (!one) one = new Translator(qApp);
    return *one;
  }
  static void install() {
    if (qApp->property("srf_translator").toBool()) return;
    QCoreApplication::installTranslator(&instance());
    qApp->setProperty("srf_translator", true);
  }
  void set_language(const i18n::Language& language);
  [[nodiscard]] QString translate(const char*, const char* text, const char*, int) const override {
    const char* found = i18n::tr(text);
    return found == text ? QString() : QString::fromUtf8(found);
  }
  [[nodiscard]] bool isEmpty() const override { return false; }

 signals:
  void language_changed();

 private:
  using QTranslator::QTranslator;
};

inline constexpr const char* kSaid = "srf_said";  // 자리 → [키, 쓴 글]

template <class T>
T* say(T* node, const QString& key, const char* shown = "text") {
  const QString text = QObject::tr(key.toUtf8());
  node->setProperty(shown, text);
  QVariantMap said = node->property(kSaid).toMap();
  said[shown] = QStringList{key, text};
  node->setProperty(kSaid, said);
  return node;
}

// owner 가 사라지면 그만둔다
inline void on_language(QObject* owner, std::function<void()> write) {
  write();
  QObject::connect(&Translator::instance(), &Translator::language_changed, owner, std::move(write));
}

}  // namespace srf_viz::qt
