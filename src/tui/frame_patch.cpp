#include "srf_viz/tui/frame_patch.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <map>

#include <ftxui/screen/string.hpp>

namespace srf_viz::tui {

using ftxui::Pixel;
using ftxui::Screen;

namespace {
// 화면이 쓰는 그림 글자 → 비슷한 ASCII 한 글자. 여기 없는 글자 (한글) 는 그대로 둔다
const std::map<std::string_view, char>& ascii_glyphs() {
  static const auto* const kGlyphs = [] {
    auto* glyphs = new std::map<std::string_view, char>;
    const auto add = [glyphs](std::initializer_list<std::string_view> from, char to) {
      for (const auto glyph : from) (*glyphs)[glyph] = to;
    };
    add({"█", "▉", "▊", "▋", "▌", "▓", "▀", "▐", "▛", "▜", "▙", "▟", "▞", "▚", "▘", "▝", "▖", "▗"}, '#');
    add({"▍", "▎", "▏", "─", "━", "–", "—", "―", "╌", "┄"}, '-');
    add({"▒", "▆"}, '*');
    add({"░", "▃"}, ':');
    add({"·", "…"}, '.');
    add({"▁"}, '_'), add({"▂"}, '-'), add({"▄"}, '='), add({"▅"}, '+'), add({"▇"}, '%');
    add({"│", "┃"}, '|');
    add({"┌", "┐", "└", "┘", "├", "┤", "┬", "┴", "┼", "╭", "╮", "╯", "╰"}, '+');
    add({"●", "★", "◆", "☑"}, '*');
    add({"○", "◇", "☐"}, 'o');
    add({"❯", "›", "▸", "▶", "→"}, '>');
    add({"◀", "←"}, '<');
    add({"▾", "▼", "↓"}, 'v'), add({"▲", "↑"}, '^');
    add({"◐"}, '|'), add({"◓"}, '/'), add({"◑"}, '-'), add({"◒"}, '\\');
    add({"×", "✗"}, 'x'), add({"✓"}, 'v'), add({"⚠"}, '!'), add({"°"}, '\''), add({"±"}, '~'), add({"−"}, '-');
    return glyphs;
  }();
  return *kGlyphs;
}

std::string_view ascii(std::string_view glyph) {
  if (glyph.size() == 3 && glyph[0] == '\xE2' && glyph[1] >= '\xA0' && glyph[1] <= '\xA3') return ".";  // 점자 (지도의 스캔 점 · 길)
  const auto found = ascii_glyphs().find(glyph);
  return found == ascii_glyphs().end() ? glyph : std::string_view(&found->second, 1);
}

// 칸에 찍을 글자. 두 칸 글자의 뒤 칸이면 ""
std::string_view glyph_at(const Screen& screen, int x, int y) {
  if (x > 0 && ftxui::string_width(screen.PixelAt(x - 1, y).character) == 2) return {};
  const std::string& glyph = screen.PixelAt(x, y).character;
  if (x + 1 == screen.dimx() && ftxui::string_width(glyph) == 2) return " ";  // 한 칸 남은 줄 끝의 두 칸 글자는 반이 잘려 앞 칸이나 다음 줄을 덮는다
  return glyph.empty() ? std::string_view(" ") : std::string_view(glyph);
}

bool same_style(const Pixel& a, const Pixel& b) {
  return a.bold == b.bold && a.dim == b.dim && a.inverted == b.inverted && a.underlined == b.underlined && a.italic == b.italic &&
         a.foreground_color == b.foreground_color && a.background_color == b.background_color;
}

std::string style_code(const Pixel& p, bool color) {
  std::string code = "\x1b[0";
  if (p.bold) code += ";1";
  if (p.dim) code += ";2";
  if (p.italic) code += ";3";
  if (p.underlined) code += ";4";
  if (p.inverted) code += ";7";
  if (color && p.foreground_color != ftxui::Color()) code += ";" + p.foreground_color.Print(false);
  if (color && p.background_color != ftxui::Color()) code += ";" + p.background_color.Print(true);
  return code + "m";
}
}  // namespace

TerminalLook TerminalLook::of(std::string_view term, std::string_view locale) {
  std::string name(locale);
  std::erase(name, '-');
  std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  const bool dumb = term == "dumb";
  // 로캘이 비었으면 (ssh 에서 흔하다) UTF-8 로 본다 — LANG=C 처럼 분명히 아니라고 할 때만 ASCII
  return {.ascii = dumb || (!name.empty() && name.find("utf8") == std::string::npos),
          .color = !dumb && !term.starts_with("vt") && !term.ends_with("-mono") && !term.ends_with("-m")};
}

TerminalLook TerminalLook::of_environment() {
  const auto value = [](const char* name) {
    const char* text = std::getenv(name);
    return std::string_view(text == nullptr ? "" : text);
  };
  std::string_view locale = value("LC_ALL");
  if (locale.empty()) locale = value("LC_CTYPE");
  if (locale.empty()) locale = value("LANG");
  return of(value("TERM"), locale);
}

std::string frame_patch(const Screen* before, const Screen& after, TerminalLook look) {
  std::string out = before == nullptr ? "\x1b[?25l\x1b[0m\x1b[2J" : "";
  const Pixel plain;
  const Pixel* style = &plain;  // 지금 터미널의 꾸밈
  for (int y = 0; y < after.dimy(); ++y) {
    int cursor = -1;  // 이 줄에서 커서가 있는 칸 (-1 = 모름)
    for (int x = 0; x < after.dimx(); ++x) {
      const std::string_view glyph = glyph_at(after, x, y);
      if (glyph.empty()) continue;
      const int cells = ftxui::string_width(std::string(glyph)) == 2 ? 2 : 1;
      const Pixel& pixel = after.PixelAt(x, y);
      if (before == nullptr ? glyph == " " && same_style(pixel, plain)
                            : glyph == glyph_at(*before, x, y) && same_style(pixel, before->PixelAt(x, y))) {
        continue;
      }
      if (cursor != x) out += "\x1b[" + std::to_string(y + 1) + ";" + std::to_string(x + 1) + "H";
      if (!same_style(pixel, *style)) {
        out += style_code(pixel, look.color);
        style = &pixel;
      }
      if (look.ascii) out += ascii(glyph);
      else out += glyph;
      cursor = x + cells;
    }
  }
  if (!same_style(*style, plain)) out += "\x1b[0m";
  return out;
}

}  // namespace srf_viz::tui
