#include "srf_viz/qt/topic_echo.hpp"
#include "srf_viz/core/i18n.hpp"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <string_view>

namespace srf_viz::qt {

namespace {

std::string with_commas(std::size_t value) {
  std::string digits = std::to_string(value);
  for (int at = static_cast<int>(digits.size()) - 3; at > 0; at -= 3) {
    digits.insert(static_cast<std::size_t>(at), ",");
  }
  return digits;
}

// compact JSON 을 읽으며 다시 쓴다 (키 순서를 지키려고 직접 읽는다). 틀린 JSON 이면 ok = false
class Reformatter {
 public:
  Reformatter(const std::string& text, bool shorten) : text_(text), shorten_(shorten) {}

  bool run(std::string& out) {
    skip();
    if (!value(out, 0)) return false;
    skip();
    return at_ == text_.size();
  }

  // 글자 토큰 하나를 풀어 (escape 없앤) 돌려준다 — {"data": "..."} 안의 JSON 을 꺼내려고
  static std::optional<std::string> unescape(const std::string& quoted) {
    if (quoted.size() < 2 || quoted.front() != '"' || quoted.back() != '"') return std::nullopt;
    std::string out;
    for (std::size_t i = 1; i + 1 < quoted.size(); ++i) {
      char c = quoted[i];
      if (c != '\\') {
        out += c;
        continue;
      }
      if (++i + 1 > quoted.size() - 1) return std::nullopt;
      c = quoted[i];
      switch (c) {
        case 'n': out += '\n'; break;
        case 't': out += '\t'; break;
        case 'r': out += '\r'; break;
        case 'b': out += '\b'; break;
        case 'f': out += '\f'; break;
        case 'u': {
          if (i + 4 >= quoted.size()) return std::nullopt;
          const unsigned code = static_cast<unsigned>(std::strtoul(quoted.substr(i + 1, 4).c_str(), nullptr, 16));
          i += 4;
          if (code < 0x80) {
            out += static_cast<char>(code);
          } else if (code < 0x800) {
            out += static_cast<char>(0xC0 | (code >> 6));
            out += static_cast<char>(0x80 | (code & 0x3F));
          } else {  // shortcut: 서로게이트 쌍은 풀지 않는다 — String 토픽 JSON 에 BMP 밖 글자가 오면 고친다
            out += static_cast<char>(0xE0 | (code >> 12));
            out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (code & 0x3F));
          }
          break;
        }
        default: out += c; break;  // \" \\ \/
      }
    }
    return out;
  }

  // 맨 위가 {"data": "<글>"} 하나뿐이면 그 글 토큰
  static std::optional<std::string> lone_data_string(const std::string& text) {
    Reformatter reader(text, false);
    reader.skip();
    if (!reader.eat('{')) return std::nullopt;
    reader.skip();
    std::string key;
    if (!reader.string_token(key) || key != "\"data\"") return std::nullopt;
    reader.skip();
    if (!reader.eat(':')) return std::nullopt;
    reader.skip();
    std::string value;
    if (!reader.string_token(value)) return std::nullopt;
    reader.skip();
    if (!reader.eat('}')) return std::nullopt;
    reader.skip();
    return reader.at_ == text.size() ? std::optional<std::string>(value) : std::nullopt;
  }

 private:
  void skip() {
    while (at_ < text_.size() && std::isspace(static_cast<unsigned char>(text_[at_])) != 0) ++at_;
  }
  bool eat(char c) {
    if (at_ < text_.size() && text_[at_] == c) {
      ++at_;
      return true;
    }
    return false;
  }
  static void newline(std::string& out, int depth) {
    out += '\n';
    out.append(static_cast<std::size_t>(depth) * 2, ' ');
  }

  bool string_token(std::string& out) {
    if (at_ >= text_.size() || text_[at_] != '"') return false;
    const std::size_t start = at_++;
    while (at_ < text_.size() && text_[at_] != '"') {
      at_ += text_[at_] == '\\' ? 2 : 1;
    }
    if (at_ >= text_.size()) return false;
    ++at_;
    out += text_.substr(start, at_ - start);
    return true;
  }

  bool number_token(std::string& out) {
    const std::size_t start = at_;
    while (at_ < text_.size() && (std::isdigit(static_cast<unsigned char>(text_[at_])) != 0 ||
                                  std::string_view("+-.eE").find(text_[at_]) != std::string_view::npos)) {
      ++at_;
    }
    if (at_ == start) return false;
    const std::string token = text_.substr(start, at_ - start);
    if (shorten_ && token.find_first_of(".eE") != std::string::npos) {
      char buffer[32];
      std::snprintf(buffer, sizeof(buffer), "%.6g", std::strtod(token.c_str(), nullptr));
      out += buffer;
    } else {
      out += token;
    }
    return true;
  }

  bool value(std::string& out, int depth) {
    if (at_ >= text_.size()) return false;
    const char c = text_[at_];
    if (c == '{' || c == '[') return container(out, depth, c == '{');
    if (c == '"') return string_token(out);
    for (const char* word : {"true", "false", "null"}) {
      const std::string_view literal(word);
      if (text_.compare(at_, literal.size(), literal) == 0) {
        out += literal;
        at_ += literal.size();
        return true;
      }
    }
    return number_token(out);
  }

  bool container(std::string& out, int depth, bool object) {
    const char close = object ? '}' : ']';
    ++at_;
    skip();
    out += object ? '{' : '[';
    if (eat(close)) {
      out += close;
      return true;
    }
    std::size_t count = 0;
    std::string hidden;  // 32 개 뒤는 버릴 곳에 쓴다 (개수만 센다)
    while (true) {
      skip();
      std::string& target = (!object && shorten_ && count >= 32) ? hidden : out;
      if (&target == &out) {
        if (count > 0) out += ',';
        newline(out, depth + 1);
      }
      if (object) {
        if (!string_token(target)) return false;
        skip();
        if (!eat(':')) return false;
        target += ": ";
        skip();
      }
      if (!value(target, depth + 1)) return false;
      ++count;
      hidden.clear();
      skip();
      if (eat(',')) continue;
      if (eat(close)) break;
      return false;
    }
    if (!object && shorten_ && count > 32) {
      out += ',';
      newline(out, depth + 1);
      out += "\"" + i18n::text("srf-viz.common.in_total", with_commas(count).c_str()) + "\"";
    }
    newline(out, depth);
    out += close;
    return true;
  }

  const std::string& text_;
  bool shorten_;
  std::size_t at_ = 0;
};

}  // namespace

std::string echo_text(const std::optional<std::string>& json, bool decodable, std::size_t limit) {
  if (!decodable) return tr("srf-viz.topic_echo.viz_cannot_decode_this_type");
  if (!json) return tr("srf-viz.common.no_message_yet_they_arrive");
  const bool shorten = limit != kEchoNoLimit;
  std::string text;
  if (const auto data = Reformatter::lone_data_string(*json)) {  // String 토픽의 JSON 은 풀어서
    if (const auto inner = Reformatter::unescape(*data)) {
      std::string formatted;
      if (Reformatter(*inner, shorten).run(formatted)) {
        std::string indented;
        for (const char c : formatted) {
          indented += c;
          if (c == '\n') indented += "  ";
        }
        text = "{\n  \"data\": " + indented + "\n}";
      }
    }
  }
  if (text.empty() && !Reformatter(*json, shorten).run(text)) {
    text = *json;  // JSON 이 아니면 그대로
  }
  if (text.size() > limit) {
    return text.substr(0, limit) + "\n… " + i18n::text("srf-viz.common.only_the_start_of_characters", with_commas(text.size()).c_str());
  }
  return text;
}

}  // namespace srf_viz::qt
