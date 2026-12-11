#include "runtime/Operator.h"

#include <stdexcept>

namespace {

// Registers the command wrong's Twin registers, so of two nodes that run them, the
// second must be refused. It asks for its own file twice each frame it cooks, which must
// give one file, and its end fails, so the schedule must name it and let it go anyway,
// as nothing can keep it.
class Twin final : public VP::Operator {
  void bind(VP::Bind &node) override {
    node.command("wrong twin", "registers in every node that runs it");
  }
  void cook(VP::Cook &frame) override {
    if (frame.file("Twin.cpp").index != frame.file("Twin.cpp").index)
      throw std::runtime_error("one path asked for twice gave two files");
  }
  void end(VP::FilePort &) override {
    throw std::runtime_error("its end fails, as the fixture means it to");
  }
};

} // namespace

VP_OPERATOR(Twin);
