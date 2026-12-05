#include "contracts/Item.h"
#include "runtime/Operator.h"
#include "runtime/View.h"

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace {

// "For he is our peace, who hath made both one, and hath broken down the middle wall of
// partition between us;" Ephesians 2:14

// Joins two lists of Items into one, the first's then the second's, a divider between
// them, as a bar shows the buttons two parts offer in one row; written anew only as
// either changes, so a frame allocates nothing for them (CPP10). A list no connection
// brings is none, as a desk's panel buttons before a line adds the desk.
class Join final : public VP::Operator {
  void bind(VP::Bind &node) override {
    const std::string name = node.name();
    const auto connected = [&](std::string_view port) {
      return std::ranges::any_of(
          node.view().connections, [&](const VP::Connection &connection) {
            return std::ranges::any_of(connection.to, [&](const VP::Endpoint &to) {
              return to.node == name && to.port == port;
            });
          });
    };
    _first = connected("first") ? &node.input<VP_VIEW::Items>("first") : &_none;
    _second = connected("second") ? &node.input<VP_VIEW::Items>("second") : &_none;
    _items = &node.output<VP_VIEW::Items>("items");
    _joined.reset();
  }

  void cook(VP::Cook &) override {
    if (_joined && _joined->first == *_first && _joined->second == *_second)
      return;
    _joined.emplace(*_first, *_second);
    *_items = *_first;
    if (!_first->empty() && !_second->empty())
      _items->emplace_back(); // a divider, an Item with no label
    _items->insert(_items->end(), _second->begin(), _second->end());
  }

  const VP_VIEW::Items *_first = nullptr;
  const VP_VIEW::Items *_second = nullptr;
  const VP_VIEW::Items _none; // what a list no connection brings holds
  VP_VIEW::Items *_items = nullptr;
  // What the Items were joined from, so the next frame joins again only on a change;
  // none until the first frame, and after a rebuild.
  std::optional<std::pair<VP_VIEW::Items, VP_VIEW::Items>> _joined;
};

} // namespace

VP_OPERATOR(Join);
