// The handle at the tip of an arm, looked at from above: x to the right, y up, 1000 px a metre. The same checks as tests/test_tip_handle.mjs
#include <cmath>
#include <optional>

#include "srf_viz/qt/tip_handle.hpp"
#include "support/check.hpp"

using srf_viz::qt::TipHandle;

TEST(tip_handle_moves_turns_and_opens) {
  const TipHandle::Eye eye{[](const srf_engine::msgs::Vector3& p) { return std::optional(QPointF(1000.0 * p.x, -1000.0 * p.y)); }, {1, 0, 0}, {0, 1, 0}, {0, 0, -1}};
  const srf_engine::msgs::Transform tip{{0.3, 0.0, 0.2}, {}};
  const std::optional<TipHandle::Grip> grip = TipHandle::Grip{0.01, 0.027, ""};
  TipHandle handle;
  handle.size = 0.1, handle.turns = {false, false, true};
  using Kind = TipHandle::Kind;
  const auto near = [](double a, double b) { return std::abs(a - b) < 1e-9; };
  const auto at = [&](const srf_engine::msgs::Transform& pose, double x, double y, double z) { return near(pose.translation.x, x) && near(pose.translation.y, y) && near(pose.translation.z, z); };

  CHECK(handle.pick(eye, tip, grip, {300, 0}) == TipHandle::Part({Kind::Ball, 0}));
  CHECK(handle.pick(eye, tip, grip, {300, -90}) == TipHandle::Part({Kind::Arrow, 1}));
  CHECK(handle.pick(eye, tip, grip, {340, -22}) == TipHandle::Part({Kind::Finger, 1}));
  CHECK(handle.pick(eye, tip, grip, {340, 22}) == TipHandle::Part({Kind::Finger, -1}));
  CHECK(handle.pick(eye, tip, grip, {255, -45}) == TipHandle::Part({Kind::Ring, 2}));
  CHECK(!handle.pick(eye, tip, grip, {200, 200}));
  handle.turns = {false, false, false};
  CHECK(!handle.pick(eye, tip, grip, {255, -45}));  // an arm that cannot turn that way

  CHECK(at(handle.drag(eye, tip, {Kind::Ball, 0}, {300, 0}, {320, -30}), 0.32, 0.03, 0.2));
  CHECK(at(handle.drag(eye, tip, {Kind::Arrow, 0}, {390, 0}, {400, -30}), 0.31, 0.0, 0.2));
  CHECK(at(handle.drag(eye, tip, {Kind::Arrow, 2}, {300, 0}, {400, -30}), 0.3, 0.0, 0.2));  // that arrow points at the eye
  const auto turned = handle.drag(eye, tip, {Kind::Ring, 2}, {364, 0}, {300, -64});           // a quarter to the left
  CHECK(at(turned, 0.3, 0.0, 0.2) && near(turned.rotation.z, std::sqrt(0.5)) && near(turned.rotation.w, std::sqrt(0.5)));
  CHECK(near(handle.open(eye, tip, *grip, 1, {50, -5}), 0.015) && near(handle.open(eye, tip, *grip, -1, {0, 5}), 0.015));  // both fingers open outwards
  CHECK(near(handle.open(eye, tip, *grip, 1, {0, -500}), 0.027) && near(handle.open(eye, tip, *grip, 1, {0, 500}), 0.0));
}
