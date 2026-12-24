#include "usdeed/base/command/stack.h"
#include "usdeed/base/command/base.h"
#include "usdeed/ed.h"
#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/pxr.h>
#include <utility>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

void CommandStack::PushCommand(CommandStack::CommandPtrType command) {
  if (!command) {
    TF_CODING_ERROR("unique_ptr<CommandBase> is empty");
    return;
  }

  if (command->IsObsolete()) {
    return;
  }

  // Delete all commands that have been undone
  _commands.resize(static_cast<StackType::size_type>(_idx + 1));

  // Push the new command to the top of the stack
  _commands.push_back(std::move(command));
  ++_idx;
}

void CommandStack::Redo() {
  if (!CanRedo()) {
    return;
  }

  ++_idx;

  auto &command = CurrentCommand();
  command.Redo();

  if (command.IsObsolete()) {
    _commands.resize(static_cast<StackType::size_type>(_idx));
    --_idx;
  }
}

void CommandStack::Undo() {
  if (!CanUndo()) {
    return;
  }

  auto &command = CurrentCommand();
  command.Undo();

  if (command.IsObsolete()) {
    _commands.resize(static_cast<StackType::size_type>(_idx));
  }
  --_idx;
}

auto CommandStack::CanRedo() const -> bool {
  // There is a least one command under the top of the stack

  return _idx < static_cast<IndexType>(_commands.size() - 1);
}

auto CommandStack::CanUndo() const -> bool {
  // There is at least one command in the stack

  return _idx >= 0;
}

auto CommandStack::GetCommands() const -> const StackType & {
  return _commands;
}

auto CommandStack::GetCurrentCommand() const -> const CommandBase & {
  return CurrentCommand();
}

auto CommandStack::CurrentCommand() const -> CommandBase & {
  TF_AXIOM(_idx >= 0);
  TF_AXIOM(_idx < static_cast<IndexType>(_commands.size()));

  const auto &ptr = _commands[static_cast<StackType::size_type>(_idx)];
  TF_AXIOM(ptr);

  return *ptr;
}

ED_NAMESPACE_CLOSE_SCOPE
