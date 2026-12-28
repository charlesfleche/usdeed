#pragma once

#include "usdeed/base/action/parameter.h"
#include "usdeed/base/api.h"
#include "usdeed/ed.h"

#include <cstdint>
#include <vector>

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

  // None by default.
  [[nodiscard]] virtual std::vector<Parameter> GetParameters() const;

  // Sets the first values, once, before the first Execute(), over the defaults.
  // The values of the caller are set over these. A random draw goes here: each
  // later Execute() then gives the same result. It must not edit. Its values
  // are checked as the ones of the caller.
  virtual void Prepare(Context &ctx, Parameters &params);

  virtual ActionResult Execute(Context &ctx, const Parameters &params) = 0;

private:
  ED_DISABLE_COPY_AND_ASSIGN(ActionBase);
};

ED_NAMESPACE_CLOSE_SCOPE
