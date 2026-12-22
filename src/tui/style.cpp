#include "srf_viz/tui/style.hpp"

namespace srf_viz::tui {

using namespace ftxui;

Decorator tone_style(core::Tone tone) {
  switch (tone) {
    case core::Tone::Normal: return nothing;
    case core::Tone::Dim: return dim;
    case core::Tone::Good:
    case core::Tone::Info:
    case core::Tone::Warn: return color(tone_color(tone));
    case core::Tone::Error:
    case core::Tone::Accent: return color(tone_color(tone)) | bold;
  }
  return nothing;
}

Color tone_color(core::Tone tone) {
  switch (tone) {
    case core::Tone::Good: return Color::Green;
    case core::Tone::Info:
    case core::Tone::Accent: return Color::Cyan;
    case core::Tone::Warn: return Color::Yellow;
    case core::Tone::Error: return Color::Red;
    default: return Color::Default;
  }
}

Element render_line(const Line& line) {
  Element e = text(line.text) | tone_style(line.tone);
  return line.bold ? e | bold : e;
}

Color to_color(const core::Color& c) { return Color::RGB(c.r, c.g, c.b); }

}  // namespace srf_viz::tui
