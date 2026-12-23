#include "usdeed/base/command/base.h"
#include "usdeed/base/command/stack.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/errorMark.h>
#include <pxr/pxr.h>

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
    if (obsoleteOnRedo) {
      SetObsolete();
    }
  }

  void Undo() override {
    *_value -= _bit;
    if (obsoleteOnUndo) {
      SetObsolete();
    }
  }

  bool obsoleteOnRedo = false;
  bool obsoleteOnUndo = false;

private:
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
             stack.GetCommands()[static_cast<size_t>(position - 1)].get());
  }
}

// A stack with three done commands. PushCommand does not call Redo, so the
// value starts as if they were done.
struct Fixture {
  Fixture() {
    stack.PushCommand(a);
    stack.PushCommand(b);
    stack.PushCommand(c);
  }

  int value = 7;
  std::shared_ptr<Add> a = std::make_shared<Add>(value, 1);
  std::shared_ptr<Add> b = std::make_shared<Add>(value, 2);
  std::shared_ptr<Add> c = std::make_shared<Add>(value, 4);
  ED_NS::CommandStack stack;
};

void TestEmptyStack() {
  ED_NS::CommandStack stack;
  Check(stack, {}, 0);
  stack.Undo();
  stack.Redo();
  Check(stack, {}, 0);
}

void TestEmptyPointer() {
  Fixture f;
  TfErrorMark mark;
  f.stack.PushCommand(nullptr);
  TF_AXIOM(!mark.IsClean());
  mark.Clear();
  Check(f.stack, {f.a.get(), f.b.get(), f.c.get()}, 3);
}

// Rule 1: undo, then redo, gives the same state.
void TestUndoRedo() {
  Fixture f;
  Check(f.stack, {f.a.get(), f.b.get(), f.c.get()}, 3);
  TF_AXIOM(f.value == 7);

  f.stack.Undo();
  TF_AXIOM(f.value == 3);
  Check(f.stack, {f.a.get(), f.b.get(), f.c.get()}, 2);
  f.stack.Undo();
  f.stack.Undo();
  f.stack.Undo(); // Nothing left to undo.
  TF_AXIOM(f.value == 0);
  Check(f.stack, {f.a.get(), f.b.get(), f.c.get()}, 0);

  f.stack.Redo();
  f.stack.Redo();
  f.stack.Redo();
  f.stack.Redo(); // Nothing left to redo.
  TF_AXIOM(f.value == 7);
  Check(f.stack, {f.a.get(), f.b.get(), f.c.get()}, 3);
}

// Rule 2: a push removes the commands that were undone.
void TestPushRemovesUndone() {
  Fixture f;
  f.stack.Undo();
  f.stack.Undo();
  auto d = std::make_shared<Add>(f.value, 8);
  f.stack.PushCommand(d);
  Check(f.stack, {f.a.get(), d.get()}, 2);

  f.stack.Undo();
  f.stack.Undo();
  auto e = std::make_shared<Add>(f.value, 16);
  f.stack.PushCommand(e);
  Check(f.stack, {e.get()}, 1);
}

// Rule 3: an obsolete command is not in the stack. An obsolete command at the
// push is not a push: the undone commands stay.
void TestObsoleteAtPush() {
  Fixture f;
  f.stack.Undo();
  auto d = std::make_shared<Add>(f.value, 8);
  d->SetObsolete();
  f.stack.PushCommand(d);
  Check(f.stack, {f.a.get(), f.b.get(), f.c.get()}, 2);
}

// Rule 3, on undo: the later commands go with the obsolete one.
void TestObsoleteOnUndo() {
  Fixture top;
  top.c->obsoleteOnUndo = true;
  top.stack.Undo();
  Check(top.stack, {top.a.get(), top.b.get()}, 2);

  Fixture middle;
  middle.b->obsoleteOnUndo = true;
  middle.stack.Undo();
  middle.stack.Undo();
  TF_AXIOM(middle.value == 1);
  Check(middle.stack, {middle.a.get()}, 1);

  Fixture bottom;
  bottom.a->obsoleteOnUndo = true;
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
  middle.b->obsoleteOnRedo = true;
  middle.stack.Redo();
  middle.stack.Redo();
  TF_AXIOM(middle.value == 3);
  Check(middle.stack, {middle.a.get()}, 1);

  Fixture bottom;
  bottom.stack.Undo();
  bottom.stack.Undo();
  bottom.stack.Undo();
  bottom.a->obsoleteOnRedo = true;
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
