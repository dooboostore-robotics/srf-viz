#include "gallery_view.hpp"

#include <algorithm>
#include <cmath>
#include <csetjmp>
#include <cstdio>  // jpeglib.h 보다 먼저
#include <cstring>

#include <jpeglib.h>

#include "map_score.hpp"
#include "srf_viz/core/map/layers/costmap_layer.hpp"
#include "srf_viz/core/map/layers/path_layer.hpp"
#include "srf_viz/core/models/map/map_layer_set.hpp"
#include "srf_viz/tui/painter/color_cell.hpp"
#include "srf_viz/tui/painter/tui_map_painter.hpp"
#include "srf_viz/tui/views/big_number.hpp"
#include "srf_viz/tui/views/charts.hpp"
#include "srf_viz/tui/views/figure_view.hpp"
#include "srf_viz/tui/views/list_views.hpp"
#include "srf_viz/tui/views/panel.hpp"
#include "srf_viz/tui/views/spinner.hpp"

namespace srf_viz::gallery {

using namespace ftxui;
namespace msgs = srf_engine::msgs;
using core::Tone;

namespace {
constexpr const char* kColor = "camera/color/image_raw";
constexpr const char* kDepth = "camera/depth/image_rect_raw";
constexpr const char* kCostmap = "global_costmap/costmap";
const std::vector<std::string> kWatched = {"scan", "odom", "imu", "joint_states", "cmd_vel", "diagnostics"};

std::string number(double value, const char* format = "%.1f") {
  char out[32];
  std::snprintf(out, sizeof(out), format, value);
  return out;
}

Element fixed(Element e, int width, int height) { return e | size(WIDTH, EQUAL, width) | size(HEIGHT, EQUAL, height); }

Element missing(const std::string& what) { return text(" " + what + ": none") | dim; }

// 큰 숫자 + 흐르는 선. 모르면 "-"
Element vital(double value, const std::vector<double>& past, int width, int height, Tone tone, const char* unit, const char* format = "%.1f") {
  const bool known = std::isfinite(value) && value >= 0.0;
  const Tone shown = !known || value == 0.0 ? Tone::Error : tone;
  const std::string digits = known ? number(value, format) : "-";
  const int left = static_cast<int>(digits.size()) * 5 + 1 + static_cast<int>(std::strlen(unit));
  const Element beside = vbox({text(""), text(""), text(""), text(std::string(" ") + unit)});  // 숫자의 밑줄에 붙인다
  return hbox({hbox({vbox({text(""), tui::big_number(digits, shown)}), beside}) | size(WIDTH, EQUAL, left), tui::trace(past, std::max(1, width - 2 - left), std::max(1, height - 2), tone)});
}

struct JpegError {
  jpeg_error_mgr base;
  std::jmp_buf out;
};

// JPEG → rgb8. 깨졌으면 data 가 빈다
msgs::Image rgb_of_jpeg(const msgs::Image& jpeg) {
  msgs::Image image;
  image.encoding = "rgb8";
  jpeg_decompress_struct reader{};
  JpegError error{};
  reader.err = jpeg_std_error(&error.base);
  error.base.error_exit = [](j_common_ptr info) { std::longjmp(reinterpret_cast<JpegError*>(info->err)->out, 1); };
  if (setjmp(error.out) != 0) {
    jpeg_destroy_decompress(&reader);
    image.data.clear();
    return image;
  }
  jpeg_create_decompress(&reader);
  jpeg_mem_src(&reader, jpeg.data.data(), static_cast<unsigned long>(jpeg.data.size()));
  jpeg_read_header(&reader, TRUE);
  reader.out_color_space = JCS_RGB;
  jpeg_start_decompress(&reader);
  image.width = reader.output_width, image.height = reader.output_height, image.step = image.width * 3;
  image.data.resize(std::size_t{image.step} * image.height);
  while (reader.output_scanline < reader.output_height) {
    JSAMPROW row = image.data.data() + std::size_t{reader.output_scanline} * image.step;
    jpeg_read_scanlines(&reader, &row, 1);
  }
  jpeg_finish_decompress(&reader);
  jpeg_destroy_decompress(&reader);
  return image;
}

// 카메라 · 깊이 한 장을 색 점으로 (넓이 평균). 못 읽는 모양이면 nullptr
Element picture(const msgs::Image& image, int cols, int rows) {
  const bool color = image.encoding == "rgb8" || image.encoding == "bgr8", depth = image.encoding == "16UC1" || image.encoding == "mono16";
  const std::size_t bytes = color ? 3 : 2;
  if ((!color && !depth) || image.width == 0 || image.height == 0 || image.step < image.width * bytes || image.data.size() < std::size_t{image.step} * image.height) return nullptr;
  // 색 점은 1:2 (가로:세로). 그림의 꼴을 지킨다
  const double scale = std::max(image.width / (cols * 2.0), image.height / (rows * 4.0));
  const int width = static_cast<int>(image.width / scale), height = static_cast<int>(image.height / scale / 2.0);
  tui::ColorCanvas canvas((width + 1) / 2, (height + 1) / 2);
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const auto x0 = static_cast<std::uint32_t>(x * scale), y0 = static_cast<std::uint32_t>(y * scale * 2.0);
      const auto x1 = std::min(image.width, std::max(x0 + 1, static_cast<std::uint32_t>((x + 1) * scale))), y1 = std::min(image.height, std::max(y0 + 1, static_cast<std::uint32_t>((y + 1) * scale * 2.0)));
      double sum[3] = {0, 0, 0};
      int count = 0;
      for (auto v = y0; v < y1; ++v) {
        for (auto u = x0; u < x1; ++u) {
          const std::uint8_t* p = image.data.data() + std::size_t{v} * image.step + u * bytes;
          if (color) {
            for (int c = 0; c < 3; ++c) sum[c] += p[c];
          } else {
            std::uint16_t mm;
            std::memcpy(&mm, p, sizeof(mm));
            if (mm == 0) continue;  // 못 잰 점
            sum[0] += mm;
          }
          ++count;
        }
      }
      if (count == 0) continue;
      const auto part = [&](int c) { return static_cast<std::uint8_t>(sum[c] / count); };
      if (depth) canvas.dot(x, y, tui::ramp(1.0 - sum[0] / count / 4000.0));  // 가까울수록 밝다, 4 m 에서 끝
      else canvas.dot(x, y, image.encoding == "rgb8" ? core::Color{part(0), part(1), part(2)} : core::Color{part(2), part(1), part(0)});
    }
  }
  return canvas.element();
}
}  // namespace

GalleryView::GalleryView(tui::App& app)
    : app_(app), apps_(app.store(), app.worker()), model_(app.store()), steps_{{"Connect to the app", core::TaskState::Running}, {"Topic list"}, {"First scan"}, {"First TF"}, {"First map"}} {
  core::MapLayerSet{}.install(scene_, app.store(), app.frames());
  scene_.add_layer<core::PathLayer>("plan", "path", app.store().topic<msgs::Path>("plan"), app.frames(), core::palette::kPlan);
  scene_.set_crosshair(false);
  app.store().topic<msgs::OccupancyGrid>(kCostmap, srf_engine::QOS_LATCHED);
  app.store().topic<msgs::Image>(kColor, srf_engine::QOS_SENSOR_DATA);
  app.store().topic<msgs::Image>(kDepth, srf_engine::QOS_SENSOR_DATA);
}

void GalleryView::step(std::size_t index, bool done, const std::string& note) {
  if (steps_[index].state != core::TaskState::Running) return;
  steps_[index].seconds = std::chrono::duration<double>(Clock::now() - step_started_).count();
  if (!done) return;
  steps_[index].state = core::TaskState::Done;
  steps_[index].note = note;
  if (index + 1 < steps_.size()) steps_[index + 1].state = core::TaskState::Running, step_started_ = Clock::now();
}

void GalleryView::tick() {
  model_.tick();
  std::vector<std::string> names;
  for (const auto& entry : model_.catalog().entries()) {
    if (!entry.remote) continue;
    names.push_back(entry.name);
    if (std::find(kWatched.begin(), kWatched.end(), entry.name) != kWatched.end() && !model_.subscribed(entry.name)) model_.toggle_subscribed(entry.name);
  }
  auto& store = app_.store();
  step(0, !app_.robots().names().empty(), app_.robots().targets_text());
  step(1, !names.empty(), std::to_string(names.size()));
  step(2, store.topic<msgs::LaserScan>("scan", srf_engine::QOS_SENSOR_DATA).latest() != nullptr);
  step(3, app_.frames().pose("base_footprint").has_value());
  step(4, store.topic<msgs::OccupancyGrid>("map", srf_engine::QOS_LATCHED).latest() != nullptr);
  topics_.set_items(std::move(names));
}

Element GalleryView::map(bool dots, int cols, int rows, bool costmap, std::string* score) {
  if (costmap && scene_.layer("costmap") == nullptr) {
    scene_.add_layer<core::CostmapLayer>("costmap", "costmap", app_.store().topic<msgs::OccupancyGrid>(kCostmap, srf_engine::QOS_LATCHED), true);
  }
  // 겹침 차례: 지도 → costmap → 스캔 · 길 · 로봇
  std::vector<const core::Layer*> over;
  for (const auto& layer : scene_.layers()) {
    if (layer->visible() && layer->id() != "map" && layer->id() != "costmap") over.push_back(layer.get());
  }
  const core::Layer* const ground = scene_.layer("map");
  if (!ground->bounds()) return missing("map");
  core::Viewport view;
  view.resize(cols * 2.0, dots ? rows * 4.0 : rows * 2.0);
  view.fit(*ground->bounds());
  const auto paint = [&](auto& painter, int dot_height) {
    ground->draw(painter);
    if (score != nullptr) {
      const auto message = app_.store().topic<msgs::OccupancyGrid>("map", srf_engine::QOS_LATCHED).latest();
      const auto s = tui::map_score(core::MapGrid(*message), view, painter.element(), cols, rows, dot_height);
      char line[300];
      std::snprintf(line, sizeof(line), "wall cells %d, lost %d · free cells %d, cut off %d · unknown cells %d, shown as free %d · wall thickness ×%.2f · color dot %.3f × %.3f m", s.walls, s.lost, s.rooms, s.cut_off, s.unknown, s.hidden, s.ink, view.scale(),
                    view.scale() * dot_height);
      *score = line;
    }
    if (costmap) scene_.layer("costmap")->draw(painter);
    for (const auto* layer : over) layer->draw(painter);
    return painter.element();
  };
  if (!dots) {
    tui::TuiMapPainter painter(view, cols, rows);
    return paint(painter, 1);
  }
  tui::DotMapPainter painter(view, cols, rows);
  return paint(painter, 2);
}

Element GalleryView::render(const tui::RenderContext& context) {
  const int width = context.width, height = context.height;
  const int quarter = width / 4;
  auto& store = app_.store();
  const auto boxed = [&](int w, int h, tui::PanelLook look, Element body) { return fixed(tui::panel(std::move(look), std::move(body)), w, h); };

  // ── 첫 줄: 지금 값
  const int top = 7;
  const auto hz = [&](const std::string& topic) { return model_.hz(topic).value_or(std::nan("")); };
  const auto cards = apps_.cards();
  const core::AppLink* link = nullptr;
  for (const auto& card : cards) {
    for (const auto& l : card.links) {
      if (l.rtt_ms >= 0.0 && (link == nullptr || l.rx_bytes + l.tx_bytes > link->rx_bytes + link->tx_bytes)) link = &l;
    }
  }
  int done = 0;
  for (const auto& s : steps_) done += s.state == core::TaskState::Done;
  Element first = hbox({
      boxed(quarter, top, {.title = "scan"}, vital(hz("scan"), model_.trail("scan"), quarter, top, Tone::Good, "Hz")),
      boxed(quarter, top, {.title = "delay " + (link != nullptr ? link->app : std::string())},
            vital(link != nullptr ? link->rtt_ms : std::nan(""), link != nullptr ? link->rtt_history : std::vector<double>{}, quarter, top, Tone::Info, "ms", "%.2f")),
      boxed(quarter, top, {.title = "traffic", .note = link != nullptr ? number(link->rate_history.empty() ? 0.0 : link->rate_history.back() / 1e6, "%.2f MB/s") : ""},
            tui::column_chart(link != nullptr ? link->rate_history : std::vector<double>{}, quarter - 2, top - 2, Tone::Info)),
      boxed(width - quarter * 3, top, {.title = "start-up", .note = std::to_string(done) + "/" + std::to_string(steps_.size()), .progress = static_cast<double>(done) / static_cast<double>(steps_.size())},
            tui::task_list(steps_, width - quarter * 3 - 2)),
  });

  // ── 둘째 줄: 이어진 것들
  const int middle = std::max(8, (height - top) * 11 / 20);
  std::vector<core::RouteStop> frames;
  for (const auto& name : app_.frames().names()) frames.push_back({name, app_.frames().parent(name).value_or(""), name});
  std::vector<core::RouteStop> links;
  for (const auto& card : cards) {
    core::RouteStop stop{card.id, "", card.app, {}, card.stale ? Tone::Dim : Tone::Normal};
    for (const auto& l : card.links) {
      if (l.dir != "out") continue;
      stop.parent = l.id;
      stop.note = l.rtt_ms >= 0.0 ? number(l.rtt_ms, "%.2f ms") : "-";
    }
    links.push_back(std::move(stop));
  }
  std::vector<core::Point2> points;
  if (const auto scan = store.topic<msgs::LaserScan>("scan", srf_engine::QOS_SENSOR_DATA).latest()) {
    for (std::size_t i = 0; i < scan->ranges.size(); ++i) {
      const double r = scan->ranges[i], a = scan->angle_min + static_cast<double>(i) * scan->angle_increment;
      if (std::isfinite(r) && r >= scan->range_min && r <= scan->range_max) points.push_back({r * std::cos(a), r * std::sin(a)});
    }
  }
  const int apps_height = std::min(middle / 2, 8);
  Element second = hbox({
      boxed(quarter, middle, {.title = "topics", .focused = context.focused}, tui::filter_list(topics_, quarter - 2, middle - 2, context.focused, "type to filter", "nothing matches")),
      boxed(quarter, middle, {.title = "frames", .note = std::to_string(frames.size())}, frames.empty() ? missing("TF") : tui::route_map(frames, quarter - 2, middle - 2)),
      vbox({boxed(quarter, apps_height, {.title = "apps", .note = std::to_string(cards.size())}, links.empty() ? missing("App") : tui::route_map(links, quarter - 2, apps_height - 2)),
            boxed(quarter, middle - apps_height, {.title = "waiting"},
                  vbox({hbox({text(tui::spinner(tui::Busy::Connecting)) | color(Color::Cyan), text("  connecting")}), hbox({text(tui::spinner(tui::Busy::Searching)) | color(Color::Cyan), text("  searching")}),
                        hbox({text(tui::spinner(tui::Busy::Saving)) | color(Color::Cyan), text("  saving")}), hbox({text(tui::spinner(tui::Busy::Waiting)) | color(Color::Cyan), text("  waiting for the answer")})}))}),
      boxed(width - quarter * 3, middle, {.title = "surroundings", .note = points.empty() ? "-" : std::to_string(points.size()) + "points · rings 1 m"},
            points.empty() ? missing("scan") : tui::radar(points, width - quarter * 3 - 2, middle - 2, 4.0)),
  });

  // ── 셋째 줄: 색
  const int bottom = height - top - middle;
  Elements strips;
  for (const auto& topic : kWatched) {
    const auto& past = model_.trail(topic);
    const double now = hz(topic), most = past.empty() ? 0.0 : *std::max_element(past.begin(), past.end());
    const std::string value = std::isfinite(now) ? number(now) : "-";
    const std::string state = !std::isfinite(now) ? "unknown" : now > 0.0 ? "arriving" : "stopped";
    Element label = text(state) | (glow_.fresh(topic, state) ? inverted : nothing) | color(now > 0.0 ? Color::Green : Color::Red);
    strips.push_back(hbox({text(topic) | size(WIDTH, EQUAL, 13), tui::heat_strip(past, std::max(1, quarter - 27), most), text(value) | align_right | size(WIDTH, EQUAL, 7), text(" "), label}));
  }
  const auto shot = [&](const char* topic) {
    const auto image = store.topic<msgs::Image>(topic, srf_engine::QOS_SENSOR_DATA).latest();
    Element drawn = image ? picture(image->encoding == "jpeg" ? rgb_of_jpeg(*image) : *image, quarter - 2, bottom - 2) : nullptr;
    return drawn ? drawn | hcenter : missing(image ? image->encoding : "picture");
  };
  std::string score;
  Element small = map(true, width - quarter * 3 - 2, bottom - 2, true);
  Element third = hbox({
      boxed(quarter, bottom, {.title = "rate, 1 min", .note = "Hz"}, vbox(std::move(strips))),
      boxed(quarter, bottom, {.title = "color camera"}, shot(kColor)),
      boxed(quarter, bottom, {.title = "depth", .note = "bright 0 → dark 4 m"}, shot(kDepth)),
      boxed(width - quarter * 3, bottom, {.title = "map + costmap"}, small),
  });
  return vbox({first, second, third});
}

}  // namespace srf_viz::gallery
