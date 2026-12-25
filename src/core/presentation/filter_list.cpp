#include "srf_viz/core/presentation/filter_list.hpp"

#include <algorithm>
#include <sstream>

#include "srf_viz/core/presentation/dialogs/line_editing.hpp"

namespace srf_viz::core {

namespace {
// ASCII 만 소문자로 (한글 바이트는 그대로 — 바이트 자리가 원래 글과 같다)
std::string lower(std::string text) {
  for (char& c : text) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
  return text;
}

std::vector<std::string> words(const std::string& query) {
  std::istringstream in(lower(query));
  std::vector<std::string> out;
  for (std::string word; in >> word;) out.push_back(word);
  return out;
}
}  // namespace

void FilterList::set_items(std::vector<std::string> items) {
  if (items == items_) return;
  const std::string keep = selected();
  items_ = std::move(items);
  refilter(keep);
}

void FilterList::set_query(std::string query) {
  const std::string keep = selected();
  query_ = std::move(query);
  refilter(keep);
}

bool FilterList::on_key(const Key& key) {
  const auto last = static_cast<std::ptrdiff_t>(shown_.size()) - 1;
  const auto move = [&](std::ptrdiff_t by) {
    index_ = static_cast<std::size_t>(std::clamp<std::ptrdiff_t>(static_cast<std::ptrdiff_t>(index_) + by, 0, std::max<std::ptrdiff_t>(0, last)));
    return true;
  };
  if (key == "up") return move(-1);
  if (key == "down") return move(1);
  if (key == "pgup") return move(-kPage);
  if (key == "pgdn") return move(kPage);
  std::string query = query_;
  if (!edit_line(query, key)) return false;
  set_query(std::move(query));
  return true;
}

std::vector<std::pair<std::size_t, std::size_t>> FilterList::matches(const std::string& item) const {
  const std::string text = lower(item);
  std::vector<std::pair<std::size_t, std::size_t>> found;
  for (const auto& word : words(query_)) {
    if (const auto at = text.find(word); at != std::string::npos) found.emplace_back(at, at + word.size());
  }
  std::sort(found.begin(), found.end());
  std::vector<std::pair<std::size_t, std::size_t>> out;
  for (const auto& span : found) {
    if (!out.empty() && span.first <= out.back().second) out.back().second = std::max(out.back().second, span.second);
    else out.push_back(span);
  }
  return out;
}

void FilterList::refilter(const std::string& keep) {
  const auto wanted = words(query_);
  shown_.clear();
  std::copy_if(items_.begin(), items_.end(), std::back_inserter(shown_), [&](const std::string& item) {
    const std::string text = lower(item);
    return std::all_of(wanted.begin(), wanted.end(), [&](const std::string& word) { return text.find(word) != std::string::npos; });
  });
  const auto kept = std::find(shown_.begin(), shown_.end(), keep);
  if (kept != shown_.end()) index_ = static_cast<std::size_t>(kept - shown_.begin());
  else index_ = shown_.empty() ? 0 : std::min(index_, shown_.size() - 1);
}

}  // namespace srf_viz::core
