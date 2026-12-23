#include "usdeed/base/command/base.h"
#include "usdeed/base/command/stack.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/errorMark.h>
#include <pxr/pxr.h>

#include <cstddef>
#include <initializer_list>
#include <memory>

PXR_NAMESPACE_USING_DIRECTIVE

namespace {

// Adds `bit` to the value on Redo, and removes it on Undo.
class Add final : public ED_NS::CommandBase {
public:
  Add(int &value, int bit) : _value(&value), _bit(bit) {}

  void Redo() override {
    *_value += _bit;
    if (_obsoleteOnRedo) {
      SetObsolete();
    }
  }

  void Undo() override {
    *_value -= _bit;
    if (_obsoleteOnUndo) {
      SetObsolete();
    }
  }

  // The next Redo or Undo makes the command obsolete.
  void ObsoleteOnRedo() { _obsoleteOnRedo = true; }
  void ObsoleteOnUndo() { _obsoleteOnUndo = true; }

private:
  bool _obsoleteOnRedo = false;
  bool _obsoleteOnUndo = false;
  int *_value;
  int _bit;
};

// The stack holds `commands`, and `position` of them are done.
void Check(const ED_NS::CommandStack &stack,
           std::initializer_list<const ED_NS::CommandBase *> commands,
           int position) {
  TF_AXIOM(stack.GetCommands().size() == commands.size());
  auto command = stack.GetCommands().begin();
  for (const auto *expected : commands) {
    TF_AXIOM((command++)->get() == expected);
  }
  TF_AXIOM(stack.CanUndo() == (position > 0));
  TF_AXIOM(stack.CanRedo() == (position < static_cast<int>(commands.size())));
  if (position > 0) {
    TF_AXIOM(&stack.GetCurrentCommand() ==
             stack.GetCommands()[static_cast<std::size_t>(position - 1)].get());
  }
}

// The bits of the three commands of the fixture, and of two more.
constexpr int kAllDone = 1 + 2 + 4;
constexpr int kFourthBit = 8;
constexpr int kFifthBit = 16;

// A stack with three done commands. PushCommand does not call Redo, so the
// value starts as if they were done.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes): the fixture is
// only data for the tests.
struct Fixture {
  Fixture() {
    stack.PushCommand(first);
    stack.PushCommand(second);
    stack.PushCommand(third);
  }

  int value = kAllDone;
  std::shared_ptr<Add> first = std::make_shared<Add>(value, 1);
  std::shared_ptr<Add> second = std::make_shared<Add>(value, 2);
  std::shared_ptr<Add> third = std::make_shared<Add>(value, 4);
  ED_NS::CommandStack stack;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

void TestEmptyStack() {
  ED_NS::CommandStack stack;
  Check(stack, {}, 0);
  stack.Undo();
  stack.Redo();
  Check(stack, {}, 0);
}

void TestEmptyPointer() {
  Fixture fixture;
  const TfErrorMark mark;
  fixture.stack.PushCommand(nullptr);
  TF_AXIOM(!mark.IsClean());
  mark.Clear();
  Check(fixture.stack,
        {fixture.first.get(), fixture.second.get(), fixture.third.get()}, 3);
}

// Rule 1: undo, then redo, gives the same state.
void TestUndoRedo() {
  Fixture fixture;
  Check(fixture.stack,
        {fixture.first.get(), fixture.second.get(), fixture.third.get()}, 3);
  TF_AXIOM(fixture.value == kAllDone);

  fixture.stack.Undo();
  TF_AXIOM(fixture.value == 3);
  Check(fixture.stack,
        {fixture.first.get(), fixture.second.get(), fixture.third.get()}, 2);
  fixture.stack.Undo();
  fixture.stack.Undo();
  fixture.stack.Undo(); // Nothing left to undo.
  TF_AXIOM(fixture.value == 0);
  Check(fixture.stack,
        {fixture.first.get(), fixture.second.get(), fixture.third.get()}, 0);

  fixture.stack.Redo();
  fixture.stack.Redo();
  fixture.stack.Redo();
  fixture.stack.Redo(); // Nothing left to redo.
  TF_AXIOM(fixture.value == kAllDone);
  Check(fixture.stack,
        {fixture.first.get(), fixture.second.get(), fixture.third.get()}, 3);
}

// Rule 2: a push removes the commands that were undone.
void TestPushRemovesUndone() {
  Fixture fixture;
  fixture.stack.Undo();
  fixture.stack.Undo();
  auto fourth = std::make_shared<Add>(fixture.value, kFourthBit);
  fixture.stack.PushCommand(fourth);
  Check(fixture.stack, {fixture.first.get(), fourth.get()}, 2);

  fixture.stack.Undo();
  fixture.stack.Undo();
  auto fifth = std::make_shared<Add>(fixture.value, kFifthBit);
  fixture.stack.PushCommand(fifth);
  Check(fixture.stack, {fifth.get()}, 1);
}

// Rule 3: an obsolete command is not in the stack. An obsolete command at the
// push is not a push: the undone commands stay.
void TestObsoleteAtPush() {
  Fixture fixture;
  fixture.stack.Undo();
  auto fourth = std::make_shared<Add>(fixture.value, kFourthBit);
  fourth->SetObsolete();
  fixture.stack.PushCommand(fourth);
  Check(fixture.stack,
        {fixture.first.get(), fixture.second.get(), fixture.third.get()}, 2);
}

// Rule 3, on undo: the later commands go with the obsolete one.
void TestObsoleteOnUndo() {
  Fixture top;
  top.third->ObsoleteOnUndo();
  top.stack.Undo();
  Check(top.stack, {top.first.get(), top.second.get()}, 2);

  Fixture middle;
  middle.second->ObsoleteOnUndo();
  middle.stack.Undo();
  middle.stack.Undo();
  TF_AXIOM(middle.value == 1);
  Check(middle.stack, {middle.first.get()}, 1);

  Fixture bottom;
  bottom.first->ObsoleteOnUndo();
  bottom.stack.Undo();
  bottom.stack.Undo();
  bottom.stack.Undo();
  Check(bottom.stack, {}, 0);
}

// Rule 3, on redo.
void TestObsoleteOnRedo() {
  Fixture middle;
  middle.stack.Undo();
  middle.stack.Undo();
  middle.stack.Undo();
  middle.second->ObsoleteOnRedo();
  middle.stack.Redo();
  middle.stack.Redo();
  TF_AXIOM(middle.value == 3);
  Check(middle.stack, {middle.first.get()}, 1);

  Fixture bottom;
  bottom.stack.Undo();
  bottom.stack.Undo();
  bottom.stack.Undo();
  bottom.first->ObsoleteOnRedo();
  bottom.stack.Redo();
  Check(bottom.stack, {}, 0);
}

} // namespace

int main() {
  TestEmptyStack();
  TestEmptyPointer();
  TestUndoRedo();
  TestPushRemovesUndone();
  TestObsoleteAtPush();
  TestObsoleteOnUndo();
  TestObsoleteOnRedo();
  return 0;
}
