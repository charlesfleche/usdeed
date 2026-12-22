#include "usdeed/base/command/stack.h"
#include "command/base.h"

#include <pxr/base/tf/diagnostic.h>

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
  _commands.push_back(command);
  ++_idx;
}

void CommandStack::Redo() {
  if (!CanRedo()) {
    return;
  }

  ++_idx;

  auto &command = GetCurrentCommand();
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

  auto &command = GetCurrentCommand();
  command.Undo();

  if (command.IsObsolete()) {
    _commands.resize(static_cast<StackType::size_type>(_idx));
  }
  --_idx;
}

bool CommandStack::CanRedo() const {
  // There is a least one command under the top of the stack

  return _idx < static_cast<IndexType>(_commands.size() - 1);
}

bool CommandStack::CanUndo() const {
  // There is at least one command in the stack

  return _idx >= 0;
}

const CommandStack::StackType &CommandStack::GetCommands() const {
  return _commands;
}

const CommandBase &CommandStack::GetCurrentCommand() const {
  return const_cast<CommandStack *>(this)->GetCurrentCommand();
}

CommandBase &CommandStack::GetCurrentCommand() {
  TF_AXIOM(_idx >= 0);
  TF_AXIOM(_idx < static_cast<IndexType>(_commands.size()));

  auto &ptr = _commands[static_cast<StackType::size_type>(_idx)];
  TF_AXIOM(ptr);

  return *ptr;
}

ED_NAMESPACE_CLOSE_SCOPE
