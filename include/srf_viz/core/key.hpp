#pragma once
// 키 하나. 세 화면 (TUI · Qt · Web) 이 같은 이름을 쓴다:
//   "up" "down" "left" "right" "enter" "esc" "tab" "shift+tab" "shift+left" "shift+right" "backspace" "delete" "pgup" "pgdn" "home" "end" "space"
//   "ctrl+u" … · 글자 키는 그 글자 (UTF-8 한 글자): "a" "A" "+" "[" "가"
#include <string>
#include <string_view>
#include <utility>

namespace srf_viz::core {

class Key {
 public:
  Key() = default;
  explicit Key(std::string name) : name_(std::move(name)) {}

  [[nodiscard]] const std::string& name() const { return name_; }
  [[nodiscard]] bool empty() const { return name_.empty(); }
  // 글자 키인가 (입력창에 들어가는 키). 이름 붙은 키 ("up" 등) 는 아니다
  [[nodiscard]] bool printable() const;
  // 글자 키면 그 글자, 아니면 "" (space 는 " ")
  [[nodiscard]] std::string text() const;
  [[nodiscard]] bool is_digit() const { return name_.size() == 1 && name_[0] >= '0' && name_[0] <= '9'; }

  friend bool operator==(const Key& a, std::string_view b) { return a.name_ == b; }
  friend bool operator==(const Key& a, const Key& b) { return a.name_ == b.name_; }

 private:
  std::string name_;
};

inline bool Key::printable() const {
  if (name_ == "space") return true;
  if (name_.empty()) return false;
  // UTF-8 한 글자: 첫 바이트가 말하는 길이와 전체 길이가 같다
  const auto lead = static_cast<unsigned char>(name_[0]);
  const std::size_t length = lead < 0x80 ? 1 : (lead >> 5) == 0x6 ? 2 : (lead >> 4) == 0xE ? 3 : (lead >> 3) == 0x1E ? 4 : 0;
  return length != 0 && length == name_.size() && (length > 1 || (lead >= 0x20 && lead != 0x7F));
}

inline std::string Key::text() const {
  if (name_ == "space") return " ";
  return printable() ? name_ : std::string();
}

}  // namespace srf_viz::core
