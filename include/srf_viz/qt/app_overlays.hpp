#pragma once

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>

#include <QPointF>
#include <QString>

class QPainter;

namespace srf_viz::qt {

class MapView2D;
class SceneView;
class VizModel;

// 여러 로봇을 한 화면에 겹쳐 그린다 (웹 robots Map · App 표): 앱마다 무엇을 그릴지를 들고 있고, 그리는 것은 화면이 앱마다 같은 코드로 한다 (AppScope).
// 여기서는 이름표와 목표 원만 그린다.
class AppOverlays {
 public:
  enum Layer : unsigned { kBody = 1, kScan = 2, kPlan = 4, kTrail = 8, kTf = 16, kLocalPlan = 32, kShown = 64, kPoints = 128, kMarkers = 256 };  // kShown: the App at all, the others keep what was chosen

  explicit AppOverlays(VizModel& model);
  void install(MapView2D& map_view, SceneView& scene);

  // What is drawn of an App (all at first), kept on this computer (QSettings robots/<name>/not_drawn). chosen = the check box, draws = the App is shown and the layer is chosen
  [[nodiscard]] bool chosen(const std::string& app, Layer layer) const { return (off(app) & layer) == 0; }
  [[nodiscard]] bool draws(const std::string& app, Layer layer) const { return chosen(app, kShown) && chosen(app, layer); }
  void choose(const std::string& app, Layer layer, bool on);

  // The columns of the table of Apps for what a plugin draws, or what only it switches: TF, scan and the model have theirs with the switch in the tool line
  void add_column(Layer layer) { columns_ |= layer; }
  [[nodiscard]] bool has_column(Layer layer) const { return (columns_ & layer) != 0; }

  // The second line under the name of an App in that table (web setViewAppExtra)
  struct Note {
    QString text;
    QString tone{};  // base · same · other: how it stands to what the others show. "" = nothing to compare
  };
  void set_note(std::function<Note(const std::string& app)> note) { note_ = std::move(note); }
  [[nodiscard]] Note note(const std::string& app) const { return note_ ? note_(app) : Note{}; }

 private:
  [[nodiscard]] unsigned off(const std::string& app) const;
  void draw_names(QPainter& painter, const std::function<bool()>& plan_drawn, const std::function<std::optional<QPointF>(double, double, double)>& at);

  VizModel& model_;
  mutable std::map<std::string, unsigned> off_;
  unsigned columns_ = 0;
  std::function<Note(const std::string&)> note_;
};

}  // namespace srf_viz::qt
