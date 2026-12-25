#pragma once
// Qt 의 tr("…") 도 artifacts/lang/*.yaml 의 키를 받게 한다 (Qt 의 자리표 %1 도 된다). VizWindow 가 처음에 한 번 넣는다
#include <QCoreApplication>
#include <QTranslator>

#include "srf_viz/core/i18n.hpp"

namespace srf_viz::qt {

class Translator : public QTranslator {
 public:
  static void install() {
    if (qApp->property("srf_translator").toBool()) return;
    QCoreApplication::installTranslator(new Translator(qApp));
    qApp->setProperty("srf_translator", true);
  }
  [[nodiscard]] QString translate(const char*, const char* text, const char*, int) const override {
    const char* found = i18n::tr(text);
    return found == text ? QString() : QString::fromUtf8(found);
  }
  [[nodiscard]] bool isEmpty() const override { return false; }

 private:
  using QTranslator::QTranslator;
};

}  // namespace srf_viz::qt
