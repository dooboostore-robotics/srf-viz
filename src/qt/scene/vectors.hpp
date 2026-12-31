#pragma once

#include <QVector3D>

#include "srf_engine/msgs.hpp"

namespace srf_viz::qt::scene {

inline QVector3D vector_of(const srf_engine::msgs::Vector3& p) {
  return {static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z)};
}

inline srf_engine::msgs::Transform transform_of(const srf_engine::msgs::Pose& pose) {
  return {{pose.position.x, pose.position.y, pose.position.z}, pose.orientation};
}

}  // namespace srf_viz::qt::scene
