#include "srf_viz/tui/views/figure_view.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include <ftxui/screen/string.hpp>

#include "srf_viz/tui/views/charts.hpp"

namespace srf_viz::tui {

using namespace ftxui;
using core::Tone;

namespace {
constexpr int kGap = 2;

std::string repeat(const char* glyph, int count) {
  std::string out;
  for (int i = 0; i < count; ++i) out += glyph;
  return out;
}

// 폭에 넘치면 자른다 (… 표시). 한글은 두 칸
std::string cut(const std::string& text, int width) {
  if (string_width(text) <= width) return text;
  std::string out;
  int used = 0;
  for (const auto& glyph : Utf8ToGlyphs(text)) {
    const int w = string_width(glyph);
    if (used + w > width - 1) break;
    out += glyph;
    used += w;
  }
  return width > 0 ? out + "…" : out;
}

std::string spaces(int count) { return std::string(static_cast<std::size_t>(std::max(0, count)), ' '); }

struct Painter {
  int width;
  Tone tone;
  FigureClock::time_point now;

  Lines operator()(std::monostate) const { return {}; }

  Lines operator()(const core::Progress& p) const {
    static constexpr std::array<const char*, 8> kPart = {"", "▏", "▎", "▍", "▌", "▋", "▊", "▉"};
    int eighths = std::isnan(p.ratio) ? 0 : static_cast<int>(std::lround(std::clamp(p.ratio, 0.0, 1.0) * width * 8));
    if (p.ratio > 0.0 && eighths == 0) eighths = 1;                          // 시작했으면 보인다
    if (p.ratio < 1.0 && eighths == width * 8) --eighths;                    // 끝나기 전에는 가득 차지 않는다
    const int part = eighths % 8;
    return {{repeat("█", eighths / 8) + kPart[static_cast<std::size_t>(part)], tone},
            {repeat("·", width - eighths / 8 - (part > 0 ? 1 : 0)), Tone::Dim}};
  }

  // 꼬리가 옅어지는 덩어리 하나가 한 칸씩 지나간다
  Lines operator()(core::Flow) const {
    static constexpr std::array<const char*, 5> kBlock = {"░", "▒", "▓", "█", "█"};
    const auto step = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() / 100;
    const int span = width + static_cast<int>(kBlock.size());
    const int tail = static_cast<int>(step % span) - static_cast<int>(kBlock.size()) + 1;
    std::string body;
    for (int i = 0; i < static_cast<int>(kBlock.size()); ++i) {
      if (tail + i >= 0 && tail + i < width) body += kBlock[static_cast<std::size_t>(i)];
    }
    const int before = std::clamp(tail, 0, width);
    return {{repeat("·", before), Tone::Dim}, {body, tone}, {repeat("·", width - before - string_width(body)), Tone::Dim}};
  }

  Lines operator()(const core::Wave& w) const {
    const std::string line = core::spark(w.values, static_cast<std::size_t>(width), w.top);
    return {{repeat("·", width - string_width(line)), Tone::Dim}, {line, tone}};
  }

  Lines operator()(const core::Graph&) const { return {}; }  // 글 조각이 아니다: render_figure 가 그린다

  Lines operator()(const core::Lights& l) const {
    const int count = static_cast<int>(l.lamps.size());
    const bool spaced = count * 2 - 1 <= width;
    const int shown = count <= width ? count : width - 1;
    Lines out;
    for (int i = 0; i < shown; ++i) {
      const Tone lamp = l.lamps[static_cast<std::size_t>(i)];
      out.push_back({std::string(lamp == Tone::Dim ? "○" : "●") + (spaced && i + 1 < shown ? " " : ""), lamp});
    }
    if (shown < count) out.push_back({"…", Tone::Dim});
    return out;
  }

  // 지나온 길 ━ · 로봇 ●▸ · 남은 길 ─ · 목표 ○ (닿으면 로봇이 목표 자리에)
  Lines operator()(const core::Journey& j) const {
    if (std::isnan(j.ratio)) return {{repeat("─", width - 1) + "○", Tone::Dim}};
    if (j.ratio >= 1.0) return {{repeat("━", width - 1) + "●", tone}};
    const int behind = static_cast<int>(std::max(0.0, j.ratio) * (width - 3));
    return {{repeat("━", behind) + "●▸", tone}, {repeat("─", width - behind - 3) + "○", Tone::Dim}};
  }
};
}  // namespace

Lines figure_spans(const core::Figure& figure, int width, Tone tone, FigureClock::time_point now) {
  if (width < LineColumns::kMinFigure) return {};
  return std::visit(Painter{width, tone, now}, figure);
}

Element render_figure(const core::Figure& figure, int width, Tone tone) {
  if (const auto* graph = std::get_if<core::Graph>(&figure)) return trace(graph->values, width, graph->rows, tone, 0.0, graph->row);
  Elements spans;
  for (const auto& span : figure_spans(figure, width, tone)) spans.push_back(render_line(span));
  return hbox(std::move(spans));
}

LineColumns::LineColumns(const Lines& lines, bool side) : side_(side) {
  for (const auto& line : lines) {
    const bool drawn = line.figure.index() != 0;
    // 기다리는 줄 (Flow) 은 보통 문장이다 — 다른 줄의 라벨 칸을 넓히지 않는다
    if (std::holds_alternative<core::Flow>(line.figure) || (!drawn && line.value.empty())) continue;
    label_ = std::max(label_, string_width(line.text));
    if (!drawn) continue;
    value_ = std::max(value_, string_width(line.value));
    note_ = std::max(note_, string_width(line.note));
  }
}

Element LineColumns::render(const Line& line, int width) const {
  const bool drawn = line.figure.index() != 0;
  if (!drawn && line.value.empty()) return render_line(line);
  // 넘치는 글은 우리가 자른다 (FTXUI 의 hbox 는 넘치면 모든 칸을 같이 줄여 값이 사라진다)
  int left = width;
  Elements cells;
  const auto put = [&](const std::string& content, const Decorator& style) {
    std::string shown = cut(content, left);
    left -= string_width(shown);
    cells.push_back(text(std::move(shown)) | style);
  };
  const int own = string_width(line.text), value = std::max(drawn ? value_ : 0, string_width(line.value));
  int label = 0, figure = 0;
  if (side_) {  // 이름이 먼저: 값은 오른쪽 끝, 그림은 이름이 다 들어간 줄에만
    const int room = width - value - kGap;
    figure = own <= room - kSideFigure - kGap ? kSideFigure : 0;
    label = std::max(0, figure > 0 ? room - figure - kGap : room);
  } else {
    // 좁으면 그림이 줄고, 덧글이 잘리고, 라벨이 줄고, 그래도 모자라면 그림을 뺀다. 라벨 칸은 모든 줄이 같다 (기다리는 문장만 따로)
    const bool sentence = std::holds_alternative<core::Flow>(line.figure);
    const int wanted = sentence ? std::max(label_, own) : label_;
    label = std::clamp(width - kGap * 2 - kMinFigure - (sentence ? value : value_), std::min(wanted, 8), wanted);
    const int room = width - label - value - kGap * 2;
    // 덧글 자리를 내주되 그림은 kMinFigure 의 두 배까지만 준다 (그 뒤로는 덧글이 잘린다)
    figure = std::min({kMaxFigure, room, std::max(kMinFigure * 2, room - (note_ > 0 ? note_ + kGap : 0))});
  }
  const std::string name = cut(line.text, label);
  put(name + spaces(label - string_width(name) + kGap), dim);
  if (drawn && figure >= kMinFigure) {
    cells.push_back(render_figure(line.figure, figure, line.tone) | size(WIDTH, EQUAL, figure));
    left -= figure;
    put(spaces(kGap), nothing);
  }
  put(drawn ? spaces(value - string_width(line.value)) + line.value : line.value, line.bold ? tone_style(line.tone) | bold : tone_style(line.tone));
  constexpr int kShortNote = 8;  // 이보다 짧게 잘린 덧글은 읽을 수 없다 — 다 들어가거나 이만큼은 보일 때만
  if (!line.note.empty() && left - kGap >= std::min(string_width(line.note), kShortNote)) put(spaces(kGap) + line.note, dim);
  return hbox(std::move(cells));
}

}  // namespace srf_viz::tui
