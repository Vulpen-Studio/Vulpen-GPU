#include "contracts/Count.h"
#include "runtime/Operator.h"

namespace {

// A type only this file can name.
struct Hidden {
  int value = 0;
};

// Hands take the frame it cooks in, through a connection between C++ nodes.
class Give final : public VP::Operator {
  void bind(VP::Bind &node) override {
    _count = &node.output<VP_VIEW::Count>("count");
  }
  void cook(VP::Cook &frame) override {
    _count->frame = frame.index();
  }

  VP_VIEW::Count *_count = nullptr;
};

// Outputs a type no reader can name, which the loader must refuse.
class Secret final : public VP::Operator {
  void bind(VP::Bind &node) override {
    node.output<Hidden>("count");
  }
};

// Asks for a run of a compute its node does not hold, so its operator must stop.
class Dispatches final : public VP::Operator {
  void cook(VP::Cook &frame) override {
    frame.dispatch(64);
  }
};

// Writes the first float of a buffer no shader of its node holds, every frame, so room
// the CPU could not reach would end the run.
class Floats final : public VP::Operator {
  void bind(VP::Bind &node) override {
    _floats = node.upload<float>("floats", 1);
  }
  void cook(VP::Cook &frame) override {
    frame.write(_floats)[0] = static_cast<float>(frame.index());
  }

  VP::Upload<float> _floats;
};

} // namespace

VP_OPERATORS(registry) {
  registry.add<Give>("Give");
  registry.add<Floats>("Floats");
  registry.add<Secret>("Secret");
  registry.add<Dispatches>("Dispatches");
}
