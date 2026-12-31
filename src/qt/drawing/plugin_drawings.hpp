#pragma once

#include <QPainter>

#include <memory>
#include <utility>
#include <vector>

namespace srf_viz::qt::drawing {

// What plugins draw in a view. Another view can show it too, as long as this one lives
template <class Draw>
class PluginDrawings {
 public:
  void add(Draw draw) {
    if (draw) own_->push_back(std::move(draw));
  }
  void show_those_of(const PluginDrawings& other) { shown_ = other.own_; }

  template <class... Args>
  void draw(QPainter& painter, const Args&... args) const {
    for (const auto& drawings : {shown_.lock(), own_}) {
      if (!drawings) continue;
      for (const auto& one : *drawings) draw_one(one, painter, args...);
    }
  }
  template <class... Args>
  static void draw_one(const Draw& one, QPainter& painter, const Args&... args) {  // it may leave the painter as it likes
    painter.save();
    one(painter, args...);
    painter.restore();
  }

 private:
  std::shared_ptr<std::vector<Draw>> own_ = std::make_shared<std::vector<Draw>>();
  std::weak_ptr<std::vector<Draw>> shown_;
};

}  // namespace srf_viz::qt::drawing
