#pragma once

#include "usdeed/base/api.h"
#include "usdeed/ed.h"

#include <cstdint>

ED_NAMESPACE_OPEN_SCOPE

class Context;

// What Execute() did.
enum class [[nodiscard]] ActionResult : std::uint8_t {
  Success,
  // The edits of the run are rolled back, and an error says so.
  Failed,
  // The edits of the run are rolled back, without a message.
  Cancelled,
};

// What the user starts. It edits the stage with normal USD and Sdf calls, and
// has no code for undo: the editor records the edits. Each run has its own
// action object.
class ED_BASE_API ActionBase {
public:
  ActionBase() = default;
  virtual ~ActionBase() = default;

  virtual ActionResult Execute(Context &) = 0;

  // False for an action that changes the history itself, such as Undo: its
  // edits are not recorded, and it cannot run in a recorded action.
  [[nodiscard]] virtual bool IsRecorded() const { return true; }

private:
  ED_DISABLE_COPY_AND_ASSIGN(ActionBase);
};

ED_NAMESPACE_CLOSE_SCOPE
