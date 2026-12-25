#include "srf_viz/core/models/map/map_layer_set.hpp"

#include "srf_engine/msgs.hpp"
#include "srf_engine/qos.hpp"
#include "srf_viz/core/frames.hpp"
#include "srf_viz/core/map/layers/frame_layer.hpp"
#include "srf_viz/core/map/layers/grid_layer.hpp"
#include "srf_viz/core/map/layers/scan_layer.hpp"
#include "srf_viz/core/map/map_scene.hpp"
#include "srf_viz/core/store.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

void MapLayerSet::install(MapScene& scene, Store& store, const Frames& frames) const {
  namespace msgs = srf_engine::msgs;
  scene.add_layer<GridLayer>("map", tr("Occupancy map"), store.topic<msgs::OccupancyGrid>(options_.map_topic, srf_engine::QOS_LATCHED));
  scene.add_layer<ScanLayer>("scan", tr("Laser scan"), store.topic<msgs::LaserScan>(options_.scan_topic, srf_engine::QOS_SENSOR_DATA), frames,
                             palette::kScan);
  scene.add_layer<FrameLayer>("map_origin", tr("Origin of map (M)"), frames, options_.map_frame, palette::kMapFrame, "M", false);
  scene.add_layer<FrameLayer>("odom_origin", tr("Origin of odom (O)"), frames, options_.odom_frame, palette::kOdomFrame, "O", false);
  scene.add_layer<FrameLayer>("robot", tr("Robot"), frames, options_.robot_frame, palette::kRobot);
  scene.set_anchor_layer("robot");
}

}  // namespace srf_viz::core
