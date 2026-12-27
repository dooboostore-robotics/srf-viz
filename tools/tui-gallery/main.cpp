// 터미널 표현 부품 보기 (개발용).
//   srf_viz_tui_gallery --server 127.0.0.1:9000                 화면에서 (v = 부품 화면)
//   srf_viz_tui_gallery --server ... --dump DIR [--seconds 40]  창 없이: 화면마다 터미널로 갈 바이트를 DIR/<이름>.ansi 로, 잰 값을 stdout 으로 (vte_shot.py 가 PNG 로 그린다)
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <thread>

#include <ftxui/screen/screen.hpp>
#include <ftxui/screen/terminal.hpp>

#include "srf_viz/tui/plugins/default_tui_plugins.hpp"
#include "gallery_view.hpp"
#include "srf_engine/app.hpp"
#include "srf_viz/tui/frame_patch.hpp"
#include "srf_viz/tui/launch/command_line.hpp"
#include "srf_viz/tui/launch/launcher.hpp"
#include "srf_viz/tui/menus/go_menu.hpp"

using namespace srf_viz;
using namespace std::chrono_literals;

namespace {
class GalleryPage final : public tui::Page {
 public:
  explicit GalleryPage(tui::App& app) : Page("Parts"), view_(app) {}
  tui::Component* main_view() override { return &view_; }
  bool focus_main_on_enter() const override { return true; }
  void tick() override { view_.tick(); }

 private:
  gallery::GalleryView view_;
};

class GalleryPlugin final : public tui::Plugin {
 public:
  tui::PluginInfo info() const override { return {"gallery", "Parts"}; }
  void install(tui::App& app) override {
    app.navigator().route("gallery", [&app](const core::Params&) { return std::make_unique<GalleryPage>(app); });
    app.window().main_menu().add<tui::GoMenu>("v", "Parts", app.window(), [&app] { return app.navigator().make("gallery"); });
  }
};

ftxui::Screen draw(int width, int height, const ftxui::Element& element) {
  ftxui::Screen screen(width, height);
  ftxui::Render(screen, element);
  return screen;
}

// 화면의 한 네모만 (부품마다 바이트를 따로 재려고)
ftxui::Screen crop(const ftxui::Screen& from, int x0, int y0, int width, int height) {
  ftxui::Screen part(width, height);
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) part.PixelAt(x, y) = from.PixelAt(x0 + x, y0 + y);
  }
  return part;
}

int dump(const tui::LaunchOptions& options, const std::filesystem::path& dir, double seconds) {
  constexpr int kWidth = 160, kHeight = 48;
  constexpr double kMeasure = 10.0;  // 마지막 몇 초 동안 바이트를 센다
  std::filesystem::create_directories(dir);
  ftxui::Terminal::SetColorSupport(ftxui::Terminal::Color::TrueColor);
  srf_engine::net::PeerNetworkOptions network;
  network.name = "tui_gallery";
  network.relay.enabled = false;
  for (const auto& server : options.servers) network.servers.emplace_back(server, "");
  srf_engine::App engine(nullptr, network);
  tui::App app(engine.context(), {.title = "srf viz"});
  tui::PluginRegistry registry;
  features::DefaultTuiPlugins::add_to(registry);
  for (const auto& id : registry.default_ids()) app.install(registry.create(id));
  gallery::GalleryView view(app);

  struct Page {
    const char* name;
    std::function<ftxui::Element()> render;
    std::optional<ftxui::Screen> shown;
    std::size_t bytes = 0;
  };
  std::vector<Page> pages;
  pages.push_back({"before", [&] { return app.window().render(kWidth, kHeight); }, {}, 0});
  pages.push_back({"parts", [&] { return view.render({kWidth, kHeight, true, false}); }, {}, 0});
  struct Part {
    const char* name;
    int x, y, width, height;
    std::size_t bytes = 0;
  };
  // gallery_view.cpp 의 배치: 줄 0 · 7 · 29, 칸 40
  std::vector<Part> areas = {{"big number + line (Hz)", 0, 0, 40, 7}, {"big number + line (delay)", 40, 0, 40, 7}, {"bars", 80, 0, 40, 7}, {"steps", 120, 0, 40, 7}, {"Topic list", 0, 7, 40, 22}, {"TF lines", 40, 7, 40, 22},
                             {"app · spinners", 80, 7, 40, 22}, {"surroundings", 120, 7, 40, 22}, {"heat strips", 0, 29, 40, 19}, {"color camera", 40, 29, 40, 19}, {"depth", 80, 29, 40, 19}, {"map + costmap", 120, 29, 40, 19}};
  const auto start = std::chrono::steady_clock::now();
  const auto elapsed = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(); };
  while (elapsed() < seconds) {
    app.tick();
    view.tick();
    if (elapsed() > seconds - kMeasure) {
      for (auto& page : pages) {
        auto frame = draw(kWidth, kHeight, page.render());
        for (auto& a : areas) {
          if (page.shown && &page == &pages.back()) {
            const auto was = crop(*page.shown, a.x, a.y, a.width, a.height);
            a.bytes += tui::frame_patch(&was, crop(frame, a.x, a.y, a.width, a.height)).size();
          }
        }
        if (page.shown) page.bytes += tui::frame_patch(&*page.shown, frame).size();
        page.shown = std::move(frame);
      }
    }
    std::this_thread::sleep_for(100ms);
  }
  for (const auto& page : pages) std::printf("%s: bytes written for changed cells only %.0f B/s\n", page.name, static_cast<double>(page.bytes) / kMeasure);
  for (const auto& a : areas) std::printf("  %s: %.0f B/s\n", a.name, static_cast<double>(a.bytes) / kMeasure);

  const auto save = [&](const std::string& name, const ftxui::Screen& screen, tui::TerminalLook look = {}) {
    std::ofstream(dir / (name + "." + std::to_string(screen.dimx()) + "x" + std::to_string(screen.dimy()) + ".ansi"), std::ios::binary) << tui::frame_patch(nullptr, screen, look);
  };
  for (const auto& page : pages) save(page.name, draw(kWidth, kHeight, page.render()));
  for (char c : std::string("cam im")) view.on_key(core::Key(c == ' ' ? "space" : std::string(1, c)));
  const auto parts = draw(kWidth, kHeight, view.render({kWidth, kHeight, true, false}));
  save("parts-filter", parts);
  for (const auto& [name, dots] : {std::pair{"now", false}, std::pair{"new", true}}) {
    for (const auto& [cols, rows] : {std::pair{80, 24}, std::pair{160, 48}}) {
      std::string score;
      save(std::string("map-") + name, draw(cols, rows, view.map(dots, cols, rows, false, &score)));
      std::printf("map %s %dx%d: %s\n", name, cols, rows, score.c_str());
      save(std::string("cost-") + name, draw(cols, rows, view.map(dots, cols, rows, true)));
    }
  }
  ftxui::Terminal::SetColorSupport(ftxui::Terminal::Color::Palette256);
  save("parts-256", draw(kWidth, kHeight, view.render({kWidth, kHeight, true, false})));
  ftxui::Terminal::SetColorSupport(ftxui::Terminal::Color::Palette1);
  const auto plain = draw(kWidth, kHeight, view.render({kWidth, kHeight, true, false}));
  save("parts-mono", plain, {.ascii = false, .color = false});
  save("parts-ascii", plain, {.ascii = true, .color = false});
  return 0;
}
}  // namespace

int main(int argc, char** argv) {
  std::string dir;
  double seconds = 40.0;
  std::vector<char*> rest;
  for (int i = 0; i < argc; ++i) {
    if (std::strcmp(argv[i], "--dump") == 0 && i + 1 < argc) dir = argv[++i];
    else if (std::strcmp(argv[i], "--seconds") == 0 && i + 1 < argc) seconds = std::atof(argv[++i]);
    else rest.push_back(argv[i]);
  }
  const auto parsed = tui::CommandLine::parse(static_cast<int>(rest.size()), rest.data());
  if (parsed.help || !parsed.error.empty()) {
    std::fprintf(stderr, "%s\n%s", parsed.error.c_str(), tui::CommandLine::usage(argv[0]).c_str());
    return parsed.help ? 0 : 1;
  }
  if (!dir.empty()) return dump(parsed.options, dir, seconds);
  tui::PluginRegistry registry;
  features::DefaultTuiPlugins::add_to(registry);
  registry.add("gallery", [] { return std::make_unique<GalleryPlugin>(); });
  return tui::Launcher(parsed.options, std::move(registry)).run();
}
