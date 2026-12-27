#include "srf_viz/core/presentation/window/key_help.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::core {

std::string key_help(std::string_view extra_line, std::string_view focused_hints) {
  std::string text = std::string(tr("srf-viz.key_help.keys_the_same_on_every")) + "\n";
  for (const char* line : {
           tr("srf-viz.key_help.screen_left_topics_apps_map"),
           tr("srf-viz.key_help.anywhere_tab_shift_tab_left"),
           tr("srf-viz.key_help.fold_the_left_right_side"),
           tr("srf-viz.key_help.e_stop_of_every_robot"),
           tr("srf-viz.key_help.ctrl_l_draw_everything_again"),
           tr("srf-viz.key_help.ctrl_w_close_the_view"),
           tr("srf-viz.key_help.left_move_enter_open_topic"),
           tr("srf-viz.key_help.right_move_enter_run_key"),
           tr("srf-viz.key_help.middle_the_part_gets_the"),
           tr("srf-viz.key_help.status_bar_field_enter_open"),
           tr("srf-viz.key_help.question_y_yes_n_esc"),
           tr("srf-viz.key_help.input_enter_ok_empty_default"),
           tr("srf-viz.key_help.form_tab_next_shift_tab"),
           tr("srf-viz.key_help.result_pgup_pgdn_scroll_enter"),
       })
    text += line;
  if (!extra_line.empty()) text += "  " + std::string(extra_line) + "\n";
  text += std::string("\n") + tr("srf-viz.key_help.while_a_dialog_is_open");
  if (!focused_hints.empty()) text += "\n\n" + i18n::text("srf-viz.key_help.here", std::string(focused_hints).c_str());
  return text;
}

}  // namespace srf_viz::core
