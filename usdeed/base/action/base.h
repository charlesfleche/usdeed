#pragma once

#include "usdeed/base/action/parameter.h"
#include "usdeed/base/api.h"
#include "usdeed/ed.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

ED_NAMESPACE_OPEN_SCOPE

class Context;

// What Execute() or Update() did.
enum class [[nodiscard]] ActionResult : std::uint8_t {
  Success,
  // The edits of the run are rolled back, and an error says so.
  Failed,
  // The edits of the run are rolled back, without a message.
  Cancelled,
};

// What the user starts. It edits the stage with normal USD and Sdf calls, and
// has no code for undo: the editor records the edits. Each run has its own
// action object, which can keep in its members what Execute() made, for
// Update().
class ED_BASE_API ActionBase {
public:
  ActionBase() = default;
  virtual ~ActionBase() = default;

  // None by default.
  [[nodiscard]] virtual std::vector<Parameter> GetParameters() const;

  // Sets the first values, once, before the first Execute(), over the defaults.
  // The values of the caller are set over these. A random draw goes here: each
  // later Execute() then gives the same result. It must not edit. Its values
  // are checked as the ones of the caller. For a required value that the caller
  // does not give, it can run one more time, to see if it sets it.
  virtual void Prepare(Context &ctx, Parameters &params);

  // False when the action has nothing to do now: the UI then disables it. True
  // by default. The UI calls it at each frame: it must be fast, and not edit.
  [[nodiscard]] virtual bool CanExecute(Context &ctx) const;

  // What the UI asks before it runs the action, or nothing, which is the
  // default. The action does not draw, and a script can run it without the
  // question. Like CanExecute(), it must not edit.
  [[nodiscard]] virtual std::string GetQuestion(Context &ctx) const;

  // False for an action whose run cannot be changed: its dialog does not show
  // after it, and Update() is refused. True by default.
  [[nodiscard]] virtual bool CanUpdate() const;

  virtual ActionResult Execute(Context &ctx, const Parameters &params) = 0;

  // Applies new values in place, to what the last Execute() or Update() made.
  // It must give the same result as a roll back and a new Execute() with the
  // same values: test this. Without a result, the editor does that instead,
  // with a new action object, and drops what Update() edited. It is const, so
  // that only Execute() sets members: a failed update cannot leave a wrong one.
  [[nodiscard]] virtual std::optional<ActionResult>
  Update(Context &ctx, const Parameters &params) const;

private:
  ED_DISABLE_COPY_AND_ASSIGN(ActionBase);
};

ED_NAMESPACE_CLOSE_SCOPE
