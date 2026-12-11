#pragma once

#include "runtime/Operator.h"
#include "shared/Ini.h"
#include "shared/Words.h"

#include <string>
#include <string_view>

namespace {

// "For I have given unto them the words which thou gavest me; and they have received
// them, and have known surely that I came out from thee, and they have believed that thou
// didst send me." John 17:8

// A line a press, a key's chord or a row of the tree hands on runs as typed, so the
// terminal shows it and what it answers, as a line a person typed there, and undo takes
// it back as one step (V06); with no terminal, the log shows its answer (RV10). One rule
// for every part that hands a line on, as typed_line is (C02).
inline void hand_on(VP::Cook &frame, std::string_view line) {
  VP::CommandPort &commands = frame.commands();
  const bool terminal = registered(type_command, commands.usages());
  const std::string sent = typed_line(line, terminal, commands);
  if (terminal)
    commands.send(sent);
  else if (const std::string answer = commands.send_typed(sent, {}); !answer.empty())
    frame.log(VP::Level::info, answer);
}

} // namespace
