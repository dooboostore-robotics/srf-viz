#pragma once
#include <QSplitter>

namespace srf_viz::qt {

// 왼쪽 · 가운데 보기 · 오른쪽. 폭은 끌어서 바꾸고, 좌 · 우는 접는다 (머리 줄 ◧ ◨ · [ · ] — 웹 · 터미널과 같은 키). 접힘은 QSettings (hide_left · hide_right) 에 기억한다
class SidePanes final : public QSplitter {
  Q_OBJECT
 public:
  explicit SidePanes(QWidget* parent);
  void arrange(QWidget* left, QWidget* views, QWidget* right);  // 오른쪽은 비어 있다: fill_right() 까지 안 보인다
  void fill_right();
  void fold_left();
  void fold_right();
  [[nodiscard]] bool left_folded() const { return left_.folded; }
  [[nodiscard]] bool right_folded() const { return right_.folded; }

 signals:
  void folded(bool left, bool right);

 protected:
  void showEvent(QShowEvent* event) override;

 private:
  struct Side {
    const char* kept;
    QWidget* pane = nullptr;
    bool filled = true;
    bool folded = false;
  };
  void fold(Side& side);
  Side left_{"hide_left"};
  Side right_{"hide_right"};
};

}  // namespace srf_viz::qt
