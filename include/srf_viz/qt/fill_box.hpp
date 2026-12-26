#pragma once
// 구멍 채우기 칸: 고르기 + 지름 (m) + 곁의 글 (3D 지도의 "보기" · 지도 패널의 "저장할 때") — 규칙은 core/fill_choice.hpp, 웹 fill_choice.js 의 fillControl 과 같다
#include <QWidget>

#include <functional>
#include <optional>
#include <string>

#include "srf_viz/core/fill_choice.hpp"

class QComboBox;
class QLabel;
class QLineEdit;

namespace srf_viz::qt {

class FillBox final : public QWidget {
 public:
  // pick(값) 은 사람이 고른 때만 불린다 (못 쓰는 지름이면 까닭을 적고 안 부른다)
  FillBox(const QString& label, const QString& help, std::function<void(std::string)> pick, QWidget* parent = nullptr);
  void render(const core::FillChoice& fill, const QString& text = {}, const QString& text_help = {});
  void set_busy(bool on);  // 노드의 답을 기다리는 동안
  [[nodiscard]] bool busy() const;
  void reset();  // 다른 로봇: 적다 만 것과 거절 글을 버린다

 private:
  void chosen();
  std::function<void(std::string)> pick_;
  QComboBox* list_;
  QWidget* metres_;
  QLineEdit* size_;
  QLabel* note_;
  std::string drawn_;  // 지금 칸에 그려진 것
  std::optional<core::FillChoice> last_;
  QString wrong_;      // 못 쓰는 지름이면 까닭
};

}  // namespace srf_viz::qt
