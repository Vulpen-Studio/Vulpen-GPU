#include "shared/Ids.h"

#include "tools/bench/Bench.h"

#include <string>
#include <string_view>
#include <vector>

// The library's shared/Ids.h: what an ID of the principles and requirements is, and
// which row defines one, as the terminal and relations both read them.

namespace VP::bench {

namespace domain {
// Text an ID may start: IDs of each length, words that look like one, and what may end
// one.
struct IdText {};
// A row of a document: a bullet defining an ID, and rows that only look like one.
struct IdRow {};
} // namespace domain

template <> struct Gen<domain::IdText> {
  using type = std::string;
  static std::vector<std::string> edges() {
    return {"RV10",  "",       "V05",    "CPP12",  "RVK02",  "GLSLX10",    "ABCDEF10",
            "RV1",   "RV100",  "RV1000", "rv10",   "RV10a",  "RV10b",      "RV10A",
            "RV10.", "RV10,",  "RV10)",  "(RV10)", "10",     "RV",         "R V10",
            "RV10 ", "RV10-x", "RV10\n", "A00",    "AB12CD", "\xc3\x89T10"};
  }
  static std::string random(Random &random) {
    return words::drawn(random, "ARV019a .*", 8);
  }
};

template <> struct Gen<domain::IdRow> {
  using type = std::string;
  static std::vector<std::string> edges() {
    return {"- **RV10** Every command answers.",
            "",
            "- **V05 Features are recipes.** A feature is ...",
            "  - **C02** nested",
            "\t- **A00**",
            "- **rv10**",
            "- **RV1** short",
            "- **RV100** three digits",
            "- **RV10a** a letter after",
            "**RV10** no bullet",
            "* **RV10** another bullet",
            "- **Note:** RV10 later",
            "- RV10 not bold",
            "Text cites **RV10** in its bold",
            "- **"};
  }
  static std::string random(Random &random) {
    return words::drawn(random, "- *RV01a ", 12);
  }
};

void cases(Bench &bench) {
  bench.sweep("Ids.h/id_capital", id_capital);
  bench.sweep("Ids.h/id_digit", id_digit);

  bench.sweep("Ids.h/id_length", id_length, domain::IdText{});
  bench.holds(
      "Ids.h/id_length",
      "an ID found is capitals, then two or three digits, and ends a word",
      [](std::string_view text, std::size_t at) {
        const std::size_t length = id_length(text, at);
        return length == 0 ||
               (at + length <= text.size() && id_like(text.substr(at, length)));
      },
      domain::IdText{});

  bench.sweep("Ids.h/id_like", id_like, domain::IdText{});

  bench.sweep("Ids.h/defined_id", defined_id, domain::IdRow{});
  bench.holds(
      "Ids.h/defined_id",
      "what a row defines is an ID, whole",
      [](std::string_view row) {
        const std::string_view id = defined_id(row);
        return id.empty() || id_like(id);
      },
      domain::IdRow{});
}

} // namespace VP::bench
