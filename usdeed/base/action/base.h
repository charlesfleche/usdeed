#pragma once

#include "usdeed/base/action/parameter.h"
#include "usdeed/base/api.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/token.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>

#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <utility>
#include <vector>

ED_NAMESPACE_OPEN_SCOPE

class Context;

// What the editor and the UI do with a result of Execute().
enum class ActionStatus : std::uint8_t {
  // The edits are kept.
  Done,
  // The edits are kept, and the user can change the parameters: each change
  // executes again.
  Adjustable,
  // Nothing is edited: an edit is rolled back, with an error. The user gives
  // values, then executes again. The message says what is needed.
  NeedsInput,
  // The edits are rolled back, and an error says why.
  Failed,
  // The edits are rolled back, without a message.
  Cancelled,
};

// What Execute() did. Make it with the functions: a failure then always has a
// reason.
// The private constructor is what makes clang-tidy want private data. The
// caller reads the two members, and only the functions below can set them both.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct [[nodiscard]] ActionResult final {
  ActionStatus status;
  // For the user: why it failed, or what input it needs. Empty for the other
  // statuses.
  std::string message;

  static ActionResult Done() { return {ActionStatus::Done, {}}; }
  static ActionResult Adjustable() { return {ActionStatus::Adjustable, {}}; }
  static ActionResult NeedsInput(std::string what) {
    return {ActionStatus::NeedsInput, std::move(what)};
  }
  static ActionResult Failed(std::string reason) {
    return {ActionStatus::Failed, std::move(reason)};
  }
  static ActionResult Cancelled() { return {ActionStatus::Cancelled, {}}; }

  // The edits are kept: Done or Adjustable.
  [[nodiscard]] bool IsSuccess() const {
    return status == ActionStatus::Done || status == ActionStatus::Adjustable;
  }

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
// action object, which holds its parameters.
//
// A concrete action also has `static bool CanExecute(Context &)`: see the
// concept Action of registry.h.
class ED_BASE_API ActionBase {
public:
  ActionBase() = default;
  // Out of line: all the libraries then use the vtable of usdeed_base.
  virtual ~ActionBase();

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

  // False, with an error, for a wrong name, or a value that Parameter::Set()
  // refuses: nothing changes.
  bool SetParameter(const PXR_NS::TfToken &name, const PXR_NS::VtValue &value);

  // It reads its parameters. It sets the ones that are empty, for example with
  // a random draw, or returns NeedsInput.
  //
  // After Adjustable or NeedsInput, the same object can execute again, on the
  // result of its last Execute(): the editor does not roll back before. So it
  // keeps in its members what it needs to change that result, which must be the
  // result of one Execute() of a new object with the same values, on the first
  // stage: test this. It changes its members only when nothing can fail any
  // more: after Failed, the edits of this Execute() alone are rolled back.
  virtual ActionResult Execute(Context &ctx) = 0;

protected:
  void AddParameter(ParameterDescription description) {
    _parameters.emplace_back(std::move(description));
  }

  // NeedsInput for the first of these parameters that has no value, or nothing.
  [[nodiscard]] std::optional<ActionResult>
  NeedsInputFor(std::initializer_list<PXR_NS::TfToken> names) const;

private:
  ED_DISABLE_COPY_AND_ASSIGN(ActionBase);

  std::vector<Parameter> _parameters;
};

ED_NAMESPACE_CLOSE_SCOPE
