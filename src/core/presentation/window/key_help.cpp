#include "srf_viz/core/presentation/window/key_help.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

std::string key_help(std::string_view extra_line, std::string_view focused_hints) {
  std::string text = std::string(tr("Keys (the same on every screen)\n")) + "\n";
  for (const char* line : {
           tr("  Screen     left = topics, apps, map layers │ middle = view tabs (2D map, large plugin views) │ right = plugin tabs and panels\n"),
           tr("  Anywhere   Tab / Shift+Tab  left → middle → right → status bar · letter of a plugin = its tab · m overview · b back\n"),
           tr("             [ / ] fold the left / right side · < / > change the view · r follow the robot · ? help · q quit\n"),
           tr("             Ctrl+L draw everything again if the screen is broken (terminal)\n"),
           tr("             Ctrl+W close the view tab (not the map) · Ctrl+T open a closed view (Qt, web: × on the tab, + ▾ at the end)\n"),
           tr("  Left       ↑↓ move · Enter open (topic = content, app = details) · on a heading Enter/Space fold · Esc to the right\n"),
           tr("  Right      ↑↓ move · Enter run · key of the item · Space fold the panel · Esc/←/b back\n"),
           tr("  Middle     the part gets the keys first (map: ↑↓←→ move · +/- zoom · f fit · digits layers on/off · Enter set) · Esc to the right\n"),
           tr("  Status bar ←→ field · Enter open · Esc to the right\n"),
           tr("  Question   y yes · n/Esc no · Enter default\n"),
           tr("  Input      Enter OK (empty = default) · Esc/← cancel · Ctrl+U clear\n"),
           tr("  Form       Tab/↓ next · Shift+Tab/↑ previous · ←→ choose · Space switch · Enter OK · Esc cancel\n"),
           tr("  Result     ↑↓ PgUp PgDn scroll · Enter/Esc close\n"),
       })
    text += line;
  if (!extra_line.empty()) text += "  " + std::string(extra_line) + "\n";
  text += std::string("\n") + tr("While a dialog is open, the keys for anywhere do not work.");
  if (!focused_hints.empty()) text += "\n\n" + i18n::text("Here: %s", std::string(focused_hints).c_str());
  return text;
}

}  // namespace srf_viz::core
