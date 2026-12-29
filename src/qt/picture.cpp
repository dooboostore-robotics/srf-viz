#include "srf_viz/qt/picture.hpp"

#include <QColor>

#include <algorithm>
#include <array>
#include <cmath>

namespace srf_viz::qt {

namespace {

const std::array<QRgb, 256>& depth_colors() {
  static const auto colors = [] {
    std::array<QRgb, 256> out{};
    for (std::size_t i = 0; i < out.size(); ++i) {
      const auto channel = [t = static_cast<double>(i) / 255.0](int peak) { return static_cast<int>(std::lround(std::clamp(1.5 - std::abs(4.0 * t - peak), 0.0, 1.0) * 255.0)); };
      out[i] = qRgb(channel(3), channel(2), channel(1));
    }
    return out;
  }();
  return colors;
}

QImage depth_picture(const srf_engine::msgs::Image& image, bool every_other) {
  const std::size_t width = image.width, height = image.height;
  QImage out(static_cast<int>(width), static_cast<int>(height), QImage::Format_RGB32);
  out.fill(Qt::black);
  const std::size_t step = every_other ? 2 : 1;
  for (std::size_t y = 0; y < height; y += step) {
    auto* line = reinterpret_cast<QRgb*>(out.scanLine(static_cast<int>(y)));
    for (std::size_t x = 0; x < width; x += step) {
      const std::size_t at = (y * width + x) * 2;
      const int mm = image.data[at] | image.data[at + 1] << 8;
      if (mm != 0) line[x] = depth_colors()[static_cast<std::size_t>(std::lround(std::clamp((mm / 1000.0 - 0.2) / 2.8, 0.0, 1.0) * 255.0))];
    }
  }
  return out;
}

}  // namespace

QImage picture_of(const srf_engine::msgs::Image& image, bool every_other) {
  if (image.encoding == "jpeg") return QImage::fromData(image.data.data(), static_cast<int>(image.data.size()), "JPEG");
  const std::size_t width = image.width, height = image.height;
  if (width == 0 || height == 0 || width > 16384 || height > 16384) return {};
  if (image.encoding == "16UC1") return image.data.size() < width * height * 2 ? QImage() : depth_picture(image, every_other);
  if (image.encoding != "rgb8" && image.encoding != "bgr8") return {};
  const std::size_t step = image.step != 0 ? image.step : width * 3;
  if (step < width * 3 || image.data.size() < step * height) return {};
  return QImage(image.data.data(), static_cast<int>(width), static_cast<int>(height), static_cast<int>(step), image.encoding == "rgb8" ? QImage::Format_RGB888 : QImage::Format_BGR888).copy();
}

}  // namespace srf_viz::qt
