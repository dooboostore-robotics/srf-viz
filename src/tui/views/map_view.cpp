#include "srf_viz/tui/views/map_view.hpp"

#include <cstdio>

#include "srf_viz/tui/painter/dot_map_painter.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::tui {

using namespace ftxui;

bool MapView::on_key(const core::Key& key) {
  if (scene_.on_key(key)) return true;
  if (!key.is_digit() || key == "0") return false;
  const auto index = static_cast<std::size_t>(key.name()[0] - '1');
  if (index >= scene_.layers().size()) return false;
  core::Layer& layer = *scene_.layers()[index];
  layer.set_visible(!layer.visible());
  return true;
}

Element MapView::render(const RenderContext& context) {
  const int cols = std::max(4, context.width);
  const int rows = std::max(2, context.height - 2);  // 위 두 줄 = 상태 · 보기 도구
  scene_.viewport().resize(cols * 2.0, rows * 4.0);  // 단위 = 점자 점 (정사각형)
  scene_.update();
  DotMapPainter painter(scene_.viewport(), cols, rows);
  scene_.draw(painter);

  const core::Point2 c = scene_.cursor();
  char status[160];
  std::snprintf(status, sizeof(status), tr(" + %.2f, %.2f · cell %.2f m · %s · %s"), c.x, c.y, scene_.viewport().scale() * 2.0,
                scene_.following() ? tr("following") : tr("fixed"), scene_.tool().title().c_str());
  Element head = text(status) | (context.focused ? color(Color::Cyan) : dim);
  std::string tools;  // 한 줄 글 (칸마다 나누면 좁을 때 FTXUI 가 칸마다 잘라 읽을 수 없다 — 넘치면 끝만 잘린다)
  for (std::size_t i = 0; i < scene_.layers().size(); ++i) {
    const core::Layer& layer = *scene_.layers()[i];
    tools += " " + (i < 9 ? std::to_string(i + 1) : std::string(" ")) + (layer.visible() ? " ● " : " ○ ") + layer.title();
  }
  return vbox({head, text(tools) | dim, painter.element()});
}

}  // namespace srf_viz::tui
