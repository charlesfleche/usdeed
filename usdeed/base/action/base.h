#pragma once

#include "usdeed/base/action/parameter.h"
#include "usdeed/base/api.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/token.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

ED_NAMESPACE_OPEN_SCOPE

class Context;

enum class ActionStatus : std::uint8_t {
  Success,
  // The edits of the run are rolled back, and an error says why.
  Failed,
  // The edits of the run are rolled back, without a message.
  Cancelled,
};

// What Execute() or Update() did. Make it with the three functions: a failure
// then always has a reason.
// The private constructor is what makes clang-tidy want private data. The
// caller reads the two members, and only the functions below can set them both.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct [[nodiscard]] ActionResult final {
  ActionStatus status;
  // For the user: why it failed. Empty for the other statuses.
  std::string message;

  static ActionResult Success() { return {ActionStatus::Success, {}}; }
  static ActionResult Failed(std::string reason) {
    return {ActionStatus::Failed, std::move(reason)};
  }
  static ActionResult Cancelled() { return {ActionStatus::Cancelled, {}}; }

  friend bool operator==(const ActionResult &result, ActionStatus other) {
    return result.status == other;
  }

private:
  ActionResult(ActionStatus what, std::string why)
      : status(what), message(std::move(why)) {}
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// What the user starts. It edits the stage with normal USD and Sdf calls, and
// has no code for undo: the editor records the edits. Each run has its own
// action object, which holds its parameters, and can keep in its members what
// Execute() made, for Update().
//
// A concrete action also has `static bool CanExecute(Context &)`: see the
// concept Action of registry.h.
class ED_BASE_API ActionBase {
public:
  ActionBase() = default;
  virtual ~ActionBase() = default;

  // The action adds them in its constructor.
  [[nodiscard]] const std::vector<Parameter> &GetParameters() const {
    return _parameters;
  }
  // Null when there is none.
  [[nodiscard]] const Parameter *
  FindParameter(const PXR_NS::TfToken &name) const;
  // The value of a parameter that is there and set. `T` is its type.
  template <typename T>
  [[nodiscard]] const T &Get(const PXR_NS::TfToken &name) const {
    return FindParameter(name)->GetValue().Get<T>();
  }

  // Why SetParameter() would refuse this, or nothing.
  [[nodiscard]] std::string WhyNotSet(const PXR_NS::TfToken &name,
                                      const PXR_NS::VtValue &value) const;
  // False, with an error, for a wrong name, or a value that Parameter::Set()
  // refuses: nothing changes.
  bool SetParameter(const PXR_NS::TfToken &name, const PXR_NS::VtValue &value);

  // True when the caller must give the value of `parameter` before Execute():
  // by default, when it is required and not set. The UI then asks the user.
  [[nodiscard]] virtual bool NeedsValue(Context &ctx,
                                        const Parameter &parameter) const;

  // What the UI asks before it runs the action, or nothing, which is the
  // default. The action does not draw, and a script can run it without the
  // question. Like CanExecute(), it must not edit.
  [[nodiscard]] virtual std::string GetQuestion(Context &ctx) const;

  // False for an action whose run cannot be changed: its dialog does not show
  // after it, and Update() is refused. True by default.
  [[nodiscard]] virtual bool CanUpdate() const;

  // It reads its parameters. It sets the ones that are empty, for example with
  // a random draw: a later Execute() of the object then gives the same result.
  virtual ActionResult Execute(Context &ctx) = 0;

  // Applies the new values of the parameters in place, to what the last
  // Execute() or Update() made. It must give the same result as a roll back and
  // a new Execute() with the same values: test this. Without a result, the
  // editor does that instead, with a new action object, and drops what Update()
  // edited. It is const, so that only Execute() sets members: a failed update
  // cannot leave a wrong one.
  [[nodiscard]] virtual std::optional<ActionResult> Update(Context &ctx) const;

protected:
  void AddParameter(ParameterDescription description) {
    _parameters.emplace_back(std::move(description));
  }

private:
  ED_DISABLE_COPY_AND_ASSIGN(ActionBase);

  std::vector<Parameter> _parameters;
};

ED_NAMESPACE_CLOSE_SCOPE
