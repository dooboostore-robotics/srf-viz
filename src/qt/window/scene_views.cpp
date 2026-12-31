#include "window/scene_views.hpp"

#include <QAction>
#include <QTimer>
#include <QVBoxLayout>

#include "app_layers_table.hpp"
#include "point_size.hpp"
#include "srf_viz/qt/app_overlays.hpp"
#include "srf_viz/qt/display_tools.hpp"
#include "srf_viz/qt/map_view.hpp"
#include "srf_viz/qt/scene_view.hpp"
#include "srf_viz/qt/tool_line.hpp"
#include "srf_viz/qt/translator.hpp"
#include "srf_viz/qt/viz_model.hpp"
#include "window/follow_switch.hpp"
#include "window/view_foot.hpp"
#include "window/view_tabs.hpp"

namespace srf_viz::qt {

namespace {

// 가운데 탭 한 칸: 도구 줄 (그 보기의 버튼 — 탭 줄 바로 아래) + 보기. 도구가 없는 보기 (플러그인 탭) 는 감싸지 않는다
QWidget* page_of(QWidget* view, ToolLine* tools) {
  auto* page = new QWidget();
  auto* layout = new QVBoxLayout(page);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);
  layout->addWidget(tools);
  layout->addWidget(view, 1);
  return page;
}

}  // namespace

SceneViews::SceneViews(VizModel& model, ViewTabs& tabs, bool builtin)
    : tabs_(tabs), scene_(new SceneView(model, &tabs)), map_(new MapView2D(model, &tabs)), overlays_(std::make_unique<AppOverlays>(model)) {
  scene_->setObjectName("scene");
  // 도구 줄 맨 앞: Fit (보기 되돌리기) · follow (F — 기준 ★ 로봇 따라가기). 헤더 · 왼쪽 칸에는 두지 않는다 (웹과 같다)
  auto* map_tools = tools([this, &model] {
    map_->fit_map();
    if (model.map()) map_->set_follow(false);  // the whole map is to be seen
  });
  auto* scene_tools = tools([this] { scene_->reset_camera(); });
  new FollowSwitch(*scene_, *map_, {map_tools, scene_tools});
  displays_ = std::make_unique<DisplayTools>(*scene_, *map_, std::vector<ToolLine*>{scene_tools, map_tools});
  displays_->add("grid");
  point_size_ = new PointSize(*scene_);
  map_page_ = page_of(map_, map_tools);
  scene_page_ = page_of(scene_, scene_tools);
  if (builtin) tabs_.add_view(map_page_, "2D"), tabs_.add_view(scene_page_, "3D");

  overlays_->install(*map_, *scene_);
  for (QWidget* view : {static_cast<QWidget*>(map_), static_cast<QWidget*>(scene_)}) tables_.push_back(new AppLayersTable(model, *overlays_, *scene_, view));
  feet_ = {new ViewFoot(*map_, "srf-viz.common.drag_pan_wheel_zoom_click", tables_[0]), new ViewFoot(*scene_, "srf-viz.viewer.left_drag_orbit_right_shift", tables_[1], point_size_)};

  auto* paint = new QTimer(this);
  connect(paint, &QTimer::timeout, this, [this] {
    scene_->update();
    map_->update();  // 지도가 늦게 와도 탭 전환 없이 바로 그린다
  });
  paint->start(33);
  connect(&tabs_, &QTabWidget::currentChanged, this, [this](int index) {
    if (tabs_.widget(index) == map_page_) map_->setFocus(Qt::OtherFocusReason);
    else if (tabs_.widget(index) == scene_page_) scene_->setFocus(Qt::OtherFocusReason);
  });
}

SceneViews::~SceneViews() { delete scene_; }  // before the model: it draws from it

ToolLine* SceneViews::tools(const std::function<void()>& fit) {
  auto* line = new ToolLine();
  auto* action = say(new QAction(line), "srf-viz.common.fit");
  connect(action, &QAction::triggered, this, fit);
  line->add(action);
  return line;
}

void SceneViews::add_tabs() {
  if (tabs_.has_view(map_page_)) return;
  tabs_.add_view(map_page_, i18n::english("srf-viz.common.2d_map"));
  tabs_.add_view(scene_page_, i18n::english("srf-viz.viewer.3d_map"));
}

void SceneViews::refresh() {
  for (auto* table : tables_) table->refresh();
}

void SceneViews::add_display_tool(const std::string& key, const QString& label) { displays_->add(key, label); }

void SceneViews::add_help(const QString& text) {
  for (auto* foot : feet_) foot->add_help(text);
}

void SceneViews::add_box(const std::function<QWidget*(QWidget* view)>& make) {
  for (auto* foot : feet_) foot->add_box(make(foot->parentWidget()));
}

void SceneViews::add_3d_control(QWidget* control) { point_size_->add(control); }

}  // namespace srf_viz::qt
