#pragma once
#include <QPointer>
#include <QTabWidget>

#include <vector>

class QMenu;

namespace srf_viz::qt {

// 가운데 보기 탭 (웹 <srf-viz-view-tabs>). × · Ctrl+W 로 닫으면 탭만 빠지고 위젯은 산다: 탭 줄 끝 "+ ▾" (Ctrl+T) 에서 다시 연다. 마지막 하나는 남긴다. 닫힘은 QSettings (closed_views) 에 기억한다
class ViewTabs final : public QTabWidget {
  Q_OBJECT
 public:
  explicit ViewTabs(QWidget* parent);
  // title: 이름 (--tab · 닫은 보기의 기억) 이라 영어 그대로 두고, 보이는 글만 옮긴다. 지난번에 닫아 둔 보기는 닫힌 채로
  void add_view(QWidget* page, const QString& title);
  [[nodiscard]] bool has_view(const QWidget* page) const;
  void open_view(QWidget* page);            // 닫혔으면 등록 차례 자리에 다시 끼우고, 그 탭을 보인다
  [[nodiscard]] QWidget* find_view(const QString& title) const;  // 닫힌 것도. 없으면 nullptr

 signals:
  void said(const QString& text);  // 알릴 말

 private:
  struct View {
    QPointer<QWidget> page;
    QString title;
  };
  void add_close_button(int index);
  void close_view(int index);
  void fill_menu();
  void remember_closed();
  std::vector<View> views_;  // 등록 차례 (닫힌 것도) — 다시 열 때 이 차례 자리에 끼운다
  QMenu* closed_ = nullptr;
};

}  // namespace srf_viz::qt
