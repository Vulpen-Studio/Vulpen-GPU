#pragma once

#include "runtime/View.h"

#include <algorithm>
#include <string_view>

namespace {

// "From whom the whole body fitly joined together and compacted by that which every joint
// supplieth, according to the effectual working in the measure of every part, maketh
// increase of the body unto the edifying of itself in love." Ephesians 4:16

// What a part asks of the connections its view holds, as the engine reads them, by their
// ends: which one a node's port writes, which one reaches a node's port, and whether one
// does, as a part asks of an input it may go without before it reads it.

// The connection a node's port writes; null for none.
inline const VP::Connection *
connection_from(const VP::View &view, std::string_view node, std::string_view port) {
  const auto found =
      std::ranges::find_if(view.connections, [&](const VP::Connection &connection) {
        return connection.from.node == node && connection.from.port == port;
      });
  return found == view.connections.end() ? nullptr : &*found;
}

// The connection that reaches a node's port; null for none.
inline const VP::Connection *
connection_into(const VP::View &view, std::string_view node, std::string_view port) {
  const auto found =
      std::ranges::find_if(view.connections, [&](const VP::Connection &connection) {
        return std::ranges::any_of(connection.to, [&](const VP::Endpoint &to) {
          return to.node == node && to.port == port;
        });
      });
  return found == view.connections.end() ? nullptr : &*found;
}

// Whether a connection reaches a node's port.
inline bool
connected(const VP::View &view, std::string_view node, std::string_view port) {
  return connection_into(view, node, port) != nullptr;
}

} // namespace
