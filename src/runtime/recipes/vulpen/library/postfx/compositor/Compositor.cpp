#include "Operations.h"
#include "runtime/Operator.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <format>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {

struct Operation {
  std::string_view word; // as the operation param names it
  std::uint32_t number = 0;
};

constexpr std::array<Operation, 9> operations{{{"over", VP_VIEW::by_over},
                                               {"add", VP_VIEW::by_add},
                                               {"subtract", VP_VIEW::by_subtract},
                                               {"multiply", VP_VIEW::by_multiply},
                                               {"divide", VP_VIEW::by_divide},
                                               {"min", VP_VIEW::by_min},
                                               {"max", VP_VIEW::by_max},
                                               {"screen", VP_VIEW::by_screen},
                                               {"difference", VP_VIEW::by_difference}}};

// "For as the body is one, and hath many members, and all the members of that one body,
// being many, are one body: so also is Christ." 1 Corinthians 12:12

std::uint32_t number_of(std::string_view word) {
  const auto named = std::ranges::find(operations, word, &Operation::word);
  if (named != operations.end())
    return named->number;
  std::string words;
  for (const Operation &each : operations)
    words.append(words.empty() ? "" : ", ").append(each.word);
  throw std::runtime_error(std::format("param operation = {}: one of {}", word, words));
}

// Gives the shader the operation its param names in words. An input no connection brings
// is left out, by the shader, as most compositors take two or three of the four: asking
// for the view tells the loader so, which would else warn of each.
class Compositor final : public VP::Operator {
  void bind(VP::Bind &node) override {
    static_cast<void>(node.view());
    _number = number_of(node.param<std::string>("operation"));
    _by = node.value<std::uint32_t>("by");
  }

  void cook(VP::Cook &frame) override {
    frame.set(_by, _number);
  }

  std::uint32_t _number = 0;
  VP::Value<std::uint32_t> _by;
};

} // namespace

VP_OPERATOR(Compositor);
