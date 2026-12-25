#pragma once
// 화면에서 토픽 고르기 한 줄 (RViz Display 의 Topic 칸, 웹은 artifacts/web/src/plugin-parts/topic_picker.ts — 같은 규칙):
//   auto* imu = new TopicPicker(model, {"imu", "sensor_msgs/Imu", "imu/data", "iphone.imu"}, panel);
//   subscribe(imu->topic());  connect(imu, &TopicPicker::changed, this, [this](const QString& topic) { subscribe(topic); });   // 구독은 부른 쪽이 (타입마다 다르다)
// 목록 = 기준 ★ 로봇이 내는 같은 타입의 토픽, 직접 적기도 된다. 고른 것은 QSettings 에 남고 기본 이름을 이긴다. 지금 내는 곳이 없으면 그렇다고 적는다.
#include <QString>
#include <QStringList>
#include <QWidget>

#include <optional>
#include <string>

class QComboBox;
class QLabel;

namespace srf_viz::qt {

class VizModel;

struct TopicPickerSpec {
  QString label;     // 줄 이름
  std::string type;  // "sensor_msgs/Imu"
  QString topic;     // 기본 이름 (App 이 준 것)
  QString key;       // 저장 열쇠 — 플러그인마다 다르게 ("iphone.imu")
};

class TopicPicker final : public QWidget {
  Q_OBJECT

 public:
  TopicPicker(VizModel& model, TopicPickerSpec spec, QWidget* parent = nullptr);

  [[nodiscard]] const QString& topic() const { return topic_; }
  [[nodiscard]] std::optional<bool> available() const { return available_; }  // 지금 내는 곳이 있나 (nullopt = 아직 모른다)
  void choose(const QString& topic);                                          // "" = 기본 이름으로
  void refresh();                                                             // 목록을 다시 묻는다 (보이는 동안 5 초마다 저절로)

 signals:
  void changed(const QString& topic);
  void available_changed(std::optional<bool> available);

 private:
  void show_list();
  void set_available(std::optional<bool> available);
  void pick(int index);

  VizModel& model_;
  TopicPickerSpec spec_;
  QString topic_;
  QStringList found_;
  std::optional<bool> available_;
  std::string robot_;  // 목록이 어느 로봇의 것인가
  bool asking_ = false;
  QComboBox* box_ = nullptr;
  QLabel* note_ = nullptr;
};

}  // namespace srf_viz::qt
