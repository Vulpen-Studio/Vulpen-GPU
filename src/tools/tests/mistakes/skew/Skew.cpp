#include "contracts/Pair.h"
#include "runtime/Operator.h"

namespace {

// Writes a struct the two languages lay out unlike, from the header both include: the
// loader must refuse it by its size.
class Skew final : public VP::Operator {
  void bind(VP::Bind &node) override {
    node.upload<VP_VIEW::Skewed>("skews");
  }
};

} // namespace

VP_OPERATOR(Skew);
