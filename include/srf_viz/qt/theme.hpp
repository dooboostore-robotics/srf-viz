#pragma once
#include <QProxyStyle>

namespace srf_viz::qt {

// The look of the window: the colours, sizes and boxes of the web viewer (src/web/front/assets/style.css). The web is the reference: what changes there changes here
class Theme final : public QProxyStyle {
  Q_OBJECT
 public:
  static void install();  // once per QApplication
  [[nodiscard]] static const char* sheet();

  void drawPrimitive(PrimitiveElement element, const QStyleOption* option, QPainter* painter, const QWidget* widget) const override;
  [[nodiscard]] int pixelMetric(PixelMetric metric, const QStyleOption* option, const QWidget* widget) const override;

 private:
  Theme();
};

}  // namespace srf_viz::qt
