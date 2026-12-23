#pragma once

class QKeyEvent;

namespace srf_viz::qt {

// 한글 두벌식 레이아웃에서도 W/A/S/D/Q/Z/F/C가 같은 물리키로 동작하게 한다.
// QKeyEvent::key()가 Qt::Key_unknown이거나 자모(U+314x)로 들어와도 text()를 QWERTY로 되돌린다.
int qwerty_key(const QKeyEvent* event);

// 키 릴리즈는 text()가 비어 있을 수 있으므로, 물리키(스캔코드)별로 누른 키를 기억한다.
int physical_key(const QKeyEvent* event);

}  // namespace srf_viz::qt
