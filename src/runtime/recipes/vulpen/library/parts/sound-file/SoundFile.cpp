#include "runtime/Operator.h"
#include "shared/FileParam.h"
#include "shared/Wave.h"

#include <cstddef>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

// "For the Lord himself shall descend from heaven with a shout, with the voice of the
// archangel, and with the trump of God: and the dead in Christ shall rise first:"
// 1 Thessalonians 4:16

// The WAV file its file param names, added to the frame's sound a frame's samples at a
// time, from where the frame before left off, so a replay plays the same samples (C01):
// from its start once the file is named or changes on disk, over and over while loop is
// yes, scaled by volume. A file it cannot read is named in the log, and it plays nothing.
class SoundFile final : public VP::Operator {
  void bind(VP::Bind &node) override {
    const std::string loop = node.param<std::string>("loop");
    if (loop != "yes" && loop != "no")
      VP::fail("loop = {} is not yes or no", loop);
    _loop = loop == "yes";
    _volume = node.param<float>("volume");
    _file.bind(node);
  }

  void cook(VP::Cook &frame) override {
    if (_file.path().empty())
      return;
    if (_file.changed(frame)) {
      _at = 0;
      try {
        _samples = wave_read(_file.text(frame), _file.path());
      } catch (const std::runtime_error &failure) {
        _samples.clear();
        frame.log(VP::Level::error, failure.what());
      }
    }
    VP::SoundPort &sound = frame.sound();
    _frame.assign(sound.frames() * VP::SoundPort::channels, 0.0f);
    for (float &sample : _frame) {
      if (_at == _samples.size() && _loop)
        _at = 0;
      if (_at == _samples.size())
        break;
      sample = _samples[_at++] * _volume;
    }
    sound.add(_frame);
  }

  FileParam _file;
  bool _loop = false;
  float _volume = 1.0f;
  std::vector<float> _samples; // two channels, interleaved
  std::size_t _at = 0;         // the next sample to play
  std::vector<float> _frame;   // kept, so a frame allocates nothing once grown (CPP10)
};

} // namespace

VP_OPERATOR(SoundFile);
