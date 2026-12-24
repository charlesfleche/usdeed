// Runs a series of operations on a CommandStack, and compares the stack with a
// simple model after each one. One byte of the input is one operation, and '0'
// to '4' are the five operations (see LLVMFuzzerTestOneInput).

#include "usdeed/base/command/base.h"
#include "usdeed/base/command/stack.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/callContext.h>
#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/diagnosticMgr.h>
#include <pxr/base/tf/error.h>
#include <pxr/base/tf/status.h>
#include <pxr/base/tf/warning.h>
#include <pxr/pxr.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <span>
#include <string>
#include <vector>

PXR_NAMESPACE_USING_DIRECTIVE

// libFuzzer calls this function: no header declares it.
extern "C" auto LLVMFuzzerTestOneInput(const std::uint8_t *data,
                                       std::size_t size) -> int;

namespace {

// The operations of the input. The fifth one makes a command obsolete.
constexpr unsigned kPush = 0;
constexpr unsigned kPushObsolete = 1;
constexpr unsigned kUndo = 2;
constexpr unsigned kRedo = 3;
constexpr unsigned kOperations = 5;

// A failed TF_AXIOM, here or in the stack, and an error of the stack must end
// with std::abort. The abort of OpenUSD first removes the handler of libFuzzer,
// and the input that failed is then not saved.
class AbortOnDiagnostic final : public TfDiagnosticMgr::Delegate {
public:
  AbortOnDiagnostic() { TfDiagnosticMgr::GetInstance().AddDelegate(this); }

  void IssueFatalError(const TfCallContext &context,
                       const std::string &message) override {
    Abort(context, message);
  }

  void IssueError(const TfError &error) override {
    Abort(error.GetContext(), error.GetCommentary());
  }

  // The fuzzer and the stack make no warnings and no status messages.
  void IssueWarning(const TfWarning & /*warning*/) override {}
  void IssueStatus(const TfStatus & /*status*/) override {}

private:
  [[noreturn]] static void Abort(const TfCallContext &context,
                                 const std::string &message) {
    std::cerr << context.GetFile() << ':' << context.GetLine() << ": "
              << message << '\n';
    std::abort();
  }
};

// What the commands change: the ids of the done commands, in order.
using State = std::vector<int>;

class Append final : public ED_NS::CommandBase {
public:
  Append(State &state, int commandId) : _state(&state), _id(commandId) {}

  void Redo() override {
    TF_AXIOM(!IsObsolete());
    if (_obsoleteNext) {
      SetObsolete(); // The command fails, and changes nothing.
      return;
    }
    _state->push_back(_id);
  }

  void Undo() override {
    TF_AXIOM(!IsObsolete());
    TF_AXIOM(!_state->empty() && _state->back() == _id);
    _state->pop_back();
    if (_obsoleteNext) {
      SetObsolete();
    }
  }

  // The next Redo or Undo makes the command obsolete.
  void ObsoleteNext() { _obsoleteNext = true; }
  [[nodiscard]] auto IsObsoleteNext() const -> bool { return _obsoleteNext; }
  [[nodiscard]] auto GetId() const -> int { return _id; }

private:
  State *_state;
  int _id;
  bool _obsoleteNext = false;
};

// What the stack must do: all the commands, of which the first `_done` are
// done.
class Model final {
public:
  void Push(const std::shared_ptr<Append> &command) {
    if (command->IsObsolete()) {
      return;
    }
    _commands.resize(_done);
    _commands.push_back(command);
    ++_done;
  }

  void Undo() {
    if (_done == 0) {
      return;
    }
    --_done;
    if (_commands[_done]->IsObsoleteNext()) {
      _commands.resize(_done);
    }
  }

  void Redo() {
    if (_done == _commands.size()) {
      return;
    }
    if (_commands[_done]->IsObsoleteNext()) {
      _commands.resize(_done);
    } else {
      ++_done;
    }
  }

  void MakeObsolete(std::size_t which) {
    if (!_commands.empty()) {
      _commands[which % _commands.size()]->ObsoleteNext();
    }
  }

  void Check(const ED_NS::CommandStack &stack, const State &state) const {
    const auto &commands = stack.GetCommands();
    TF_AXIOM(std::ranges::equal(commands, _commands));
    TF_AXIOM(std::ranges::none_of(
        commands, [](const auto &command) { return command->IsObsolete(); }));

    TF_AXIOM(stack.CanUndo() == (_done > 0));
    TF_AXIOM(stack.CanRedo() == (_done < _commands.size()));
    if (_done > 0) {
      TF_AXIOM(&stack.GetCurrentCommand() == _commands[_done - 1].get());
    }

    TF_AXIOM(state.size() == _done);
    for (std::size_t i = 0; i < _done; ++i) {
      TF_AXIOM(state[i] == _commands[i]->GetId());
    }
  }

private:
  std::vector<std::shared_ptr<Append>> _commands;
  std::size_t _done = 0;
};

} // namespace

extern "C" auto LLVMFuzzerTestOneInput(const std::uint8_t *data,
                                       std::size_t size) -> int {
  static const AbortOnDiagnostic abortOnDiagnostic;

  State state;
  ED_NS::CommandStack stack;
  Model model;
  int nextId = 0;

  for (const std::uint8_t byte : std::span(data, size)) {
    const unsigned value = static_cast<std::uint8_t>(byte - '0');
    switch (value % kOperations) {
    case kPush:         // Push. The stack does not call Redo: the caller does.
    case kPushObsolete: // Push of an obsolete command, which did nothing.
    {
      auto command = std::make_shared<Append>(state, nextId++);
      if (value % kOperations == kPush) {
        command->Redo();
      } else {
        command->SetObsolete();
      }
      model.Push(command);
      stack.PushCommand(command);
      break;
    }
    case kUndo:
      model.Undo();
      stack.Undo();
      break;
    case kRedo:
      model.Redo();
      stack.Redo();
      break;
    default: // One command, chosen by the rest of the byte, becomes obsolete.
      model.MakeObsolete(value / kOperations);
      break;
    }
    model.Check(stack, state);
  }
  return 0;
}
