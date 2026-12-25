#include "features/apps/tui/app_detail_page.hpp"

#include <utility>
#include <vector>

#include "srf_viz/core/models/apps/apps_model.hpp"
#include "srf_viz/tui/menus/action_item.hpp"
#include "srf_viz/core/i18n.hpp"

namespace srf_viz::features {

namespace {
void add_list(tui::Lines& lines, const std::string& title, const std::vector<std::string>& names,
              const std::map<std::string, std::vector<std::string>>& shared) {
  lines.push_back({title + " (" + std::to_string(names.size()) + ")", core::Tone::Normal, true});
  for (const auto& name : names) {
    const auto found = shared.find(name);
    if (found == shared.end()) {
      lines.push_back({"  " + name});
      continue;
    }
    std::string others;
    for (const auto& other : found->second) others += (others.empty() ? "" : ", ") + other;
    lines.push_back({"! " + name + " (" + i18n::text("also %s", others.c_str()) + ")", core::Tone::Warn});
  }
  lines.push_back({""});
}
}  // namespace

AppDetailPage::AppDetailPage(core::AppsModel& model, std::string id, std::string label)
    : Menu(std::string(tr("App")) + " · " + label, Place::Main), model_(model), id_(std::move(id)) {
  add<tui::ActionItem>("1", [this] { return std::string(loading_ ? tr("Loading…") : tr("Ask again now")); }, [this] { request(); },
                       [this] { return !loading_; });
}

void AppDetailPage::tick() {
  if (!loading_ && Clock::now() - asked_at_ >= kRefresh) request();
}

void AppDetailPage::request() {
  if (loading_) return;
  loading_ = true;
  asked_at_ = Clock::now();
  model_.detail(id_).then(lifetime_.guard(), [this](const core::Result<core::AppDetail>& result) {
    loading_ = false;
    asked_at_ = Clock::now();  // 다음 받기는 받은 뒤부터 kRefresh
    if (result) {
      detail_ = result.value();
    } else {
      detail_ = core::AppDetail{};
      detail_->id = id_;
      detail_->error = result.error();
    }
  });
}

tui::Lines AppDetailPage::center_lines() {
  tui::Lines lines;
  if (!detail_) {
    lines.push_back({.text = tr("Loading…"), .figure = core::Flow{}});
    return lines;
  }
  if (!detail_->error.empty()) {
    lines.push_back({detail_->error, core::Tone::Error});
    return lines;
  }
  const std::size_t shared = detail_->shared_topics.size() + detail_->shared_services.size();
  lines.push_back({shared == 0 ? std::string(tr("No topics or services shared with other apps"))
                                 : i18n::text("Also in other apps: %zu (!: two publishers of one name get mixed)", shared),
                   shared == 0 ? core::Tone::Good : core::Tone::Warn, true});
  lines.push_back({std::string(loading_ ? tr("Loading…") : tr("asked again every 5 s")), core::Tone::Dim});
  lines.push_back({""});
  add_list(lines, tr("Publishes"), detail_->publishes, detail_->shared_topics);
  add_list(lines, tr("Subscribes"), detail_->subscribes, {});
  add_list(lines, tr("Services"), detail_->services, detail_->shared_services);
  return lines;
}

}  // namespace srf_viz::features
