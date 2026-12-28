// Running the actions: their results, the entries of the undo stack, and Undo
// and Redo.

#include "usdeed/core/context/action.h"
#include "usdeed/core/context/stage.h"
#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/parameter.h>
#include <usdeed/base/action/registry.h>
#include <usdeed/base/command/stack.h>
#include <usdeed/base/context/context.h>

#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/errorMark.h>
#include <pxr/base/tf/token.h>
#include <pxr/base/tf/type.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>
#include <pxr/usd/pcp/node.h>
#include <pxr/usd/pcp/primIndex.h>
#include <pxr/usd/sdf/declareHandles.h>
#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/usd/common.h>
#include <pxr/usd/usd/editTarget.h>
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usd/references.h>
#include <pxr/usd/usd/stage.h>
#include <pxr/usd/usdGeom/sphere.h>

#include <algorithm>
#include <functional>
#include <limits>
#include <set>
#include <string>
#include <utility>
#include <vector>

PXR_NAMESPACE_USING_DIRECTIVE

using ED_NS::ActionResult;
using ED_NS::Context;

namespace {

// What the next TestAction does.
std::function<ActionResult(Context &)> &Next() {
  static std::function<ActionResult(Context &)> next;
  return next;
}

} // namespace

// Not in a namespace: its TfType name is then the class name.
class TestAction final : public ED_NS::ActionBase {
public:
  ActionResult Execute(Context &ctx,
                       const ED_NS::Parameters & /*params*/) override {
    // A copy: the edit can set the one of an inner action.
    return std::exchange(Next(), {})(ctx);
  }
};

REGISTER_ACTION(TestAction)

namespace {

// What the runs of ParameterAction do, and what they got.
struct Script final {
  std::function<void(ED_NS::Parameters &)> prepare = [](ED_NS::Parameters &) {};
  std::function<ActionResult(Context &, const ED_NS::Parameters &)> execute =
      [](Context &, const ED_NS::Parameters &) {
        return ActionResult::Success;
      };
  // Of the text parameter: no text can be within them.
  ED_NS::Limits nameLimits;
  ED_NS::Parameters got;
  int prepared = 0;
  int executed = 0;
};

Script &TheScript() {
  static Script script;
  return script;
}

const TfToken &Size() {
  static const TfToken token("size");
  return token;
}
const TfToken &Name() {
  static const TfToken token("name");
  return token;
}
const TfToken &Path() {
  static const TfToken token("path");
  return token;
}

} // namespace

// An optional number with limits, an optional text with a limit that no text
// can be in, and a required text.
class ParameterAction final : public ED_NS::ActionBase {
public:
  [[nodiscard]] std::vector<ED_NS::Parameter> GetParameters() const override {
    return {{.name = Size(),
             .text = "Size",
             .value = VtValue(1.0),
             .soft = {.min = 1.0, .max = 2.0},
             .hard = {.min = 0.0, .max = 10.0}},
            {.name = Name(),
             .text = "Name",
             .value = VtValue(std::string("a")),
             .hard = TheScript().nameLimits},
            {.name = Path(),
             .text = "Path",
             .value = VtValue(std::string()),
             .requirement = ED_NS::Requirement::Required}};
  }

  void Prepare(Context & /*ctx*/, ED_NS::Parameters &params) override {
    ++TheScript().prepared;
    TheScript().prepare(params);
  }

  ActionResult Execute(Context &ctx, const ED_NS::Parameters &params) override {
    ++TheScript().executed;
    TheScript().got = params;
    return TheScript().execute(ctx, params);
  }
};

REGISTER_ACTION(ParameterAction)

namespace {

// The type of an action of undo.cpp, by the end of its name.
[[nodiscard]] TfType ActionType(const std::string &name) {
  std::set<TfType> types;
  ED_NS::ActionRegistry::GetAllActionTypes(types);
  const auto found = std::ranges::find_if(types, [&](const TfType &type) {
    return type.GetTypeName().ends_with(name);
  });
  TF_AXIOM(found != types.end());
  return *found;
}

// NOLINTBEGIN(misc-non-private-member-variables-in-classes): the
// members are what the tests use.
struct Fixture final {
  Context ctx;
  UsdStageWeakPtr stage = ED_NS::GetValidStage(ctx);
  ED_NS::ActionState &actions = ctx.Get<ED_NS::ActionState>();
  const ED_NS::CommandStack &stack = actions.GetCommandStack();

  ActionResult Run(std::function<ActionResult(Context &)> edit) const {
    Next() = std::move(edit);
    // cppcheck takes Context::Get() for a temporary: it returns a reference to
    // a state that the context keeps.
    // cppcheck-suppress danglingTempReference
    return actions.Run(TfType::Find<TestAction>());
  }

  void Undo() const {
    // As in Run().
    // cppcheck-suppress danglingTempReference
    TF_AXIOM(actions.Run(ActionType("UndoAction")) == ActionResult::Success);
  }

  void Redo() const {
    // As in Run().
    // cppcheck-suppress danglingTempReference
    TF_AXIOM(actions.Run(ActionType("RedoAction")) == ActionResult::Success);
  }

  void Define(const char *path) const {
    TF_AXIOM(stage->DefinePrim(SdfPath(path)));
  }

  [[nodiscard]] bool Has(const char *path) const {
    return static_cast<bool>(stage->GetPrimAtPath(SdfPath(path)));
  }

  // An action that defines `path`, then returns `result`.
  ActionResult Add(const char *path,
                   ActionResult result = ActionResult::Success) const {
    return Run([&](Context &) {
      Define(path);
      return result;
    });
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

void TestResults() {
  const Fixture fixture;
  // Nothing to undo or redo, also before the first run.
  TF_AXIOM(fixture.actions.Undo() == ActionResult::Success);
  TF_AXIOM(fixture.actions.Redo() == ActionResult::Success);
  fixture.Undo();
  fixture.Redo();

  TF_AXIOM(fixture.Add("/A") == ActionResult::Success);
  TF_AXIOM(fixture.stack.GetCommands().size() == 1);
  TF_AXIOM(fixture.stack.GetCurrentCommand().GetText() == "TestAction");
  fixture.Undo();
  TF_AXIOM(!fixture.Has("/A"));
  // The Undo action adds no entry.
  TF_AXIOM(fixture.stack.GetCommands().size() == 1 && fixture.stack.CanRedo());

  // Without edits: no entry, and Redo stays possible.
  TF_AXIOM(fixture.Run([](Context &) { return ActionResult::Success; }) ==
           ActionResult::Success);
  TF_AXIOM(fixture.stack.GetCommands().size() == 1);
  TF_AXIOM(fixture.stack.CanRedo());
  fixture.Redo();
  TF_AXIOM(fixture.Has("/A"));

  const TfErrorMark mark;
  TF_AXIOM(fixture.Add("/Cancelled", ActionResult::Cancelled) ==
           ActionResult::Cancelled);
  TF_AXIOM(!fixture.Has("/Cancelled") && mark.IsClean());
  TF_AXIOM(fixture.Add("/Failed", ActionResult::Failed) ==
           ActionResult::Failed);
  TF_AXIOM(!fixture.Has("/Failed") && !mark.IsClean());
  mark.Clear();
  TF_AXIOM(fixture.stack.GetCommands().size() == 1);
}

void TestNested() {
  const Fixture fixture;
  const TfErrorMark mark;
  // An inner action, then an outer edit: one entry. A failed inner action keeps
  // its edits when the outer one succeeds.
  TF_AXIOM(fixture.Run([&](Context &) {
    TF_AXIOM(fixture.Add("/Inner") == ActionResult::Success);
    TF_AXIOM(fixture.Add("/Failed", ActionResult::Failed) ==
             ActionResult::Failed);
    fixture.Define("/Outer");
    return ActionResult::Success;
  }) == ActionResult::Success);
  TF_AXIOM(fixture.Has("/Inner") && fixture.Has("/Failed") &&
           fixture.Has("/Outer"));
  TF_AXIOM(fixture.stack.GetCommands().size() == 1);
  fixture.Undo();
  TF_AXIOM(!fixture.Has("/Inner") && !fixture.Has("/Failed") &&
           !fixture.Has("/Outer"));

  // The outer action fails: all is rolled back.
  TF_AXIOM(fixture.Run([&](Context &) {
    return fixture.Add("/A", ActionResult::Failed);
  }) == ActionResult::Failed);
  TF_AXIOM(!fixture.Has("/A"));
  mark.Clear();

  // Undo and Redo in an action are refused, and the record stays correct.
  TF_AXIOM(fixture.Add("/Before") == ActionResult::Success);
  TF_AXIOM(fixture.Run([&](Context &) {
    fixture.Define("/First");
    TF_AXIOM(fixture.actions.Run(ActionType("UndoAction")) ==
             ActionResult::Failed);
    TF_AXIOM(fixture.actions.Run(ActionType("RedoAction")) ==
             ActionResult::Failed);
    TF_AXIOM(fixture.Has("/Before"));
    fixture.Define("/Second");
    return ActionResult::Success;
  }) == ActionResult::Success);
  TF_AXIOM(!mark.IsClean());
  mark.Clear();
  TF_AXIOM(fixture.stack.GetCommands().size() == 2);
  fixture.Undo();
  TF_AXIOM(fixture.Has("/Before") && !fixture.Has("/First") &&
           !fixture.Has("/Second"));
}

// An action that has no edit yet can undo and redo: the step is not a part of
// its run.
void TestUndoInAction() {
  const Fixture fixture;
  const auto undo = [&](Context &) {
    fixture.Undo();
    return ActionResult::Success;
  };
  TF_AXIOM(fixture.Add("/A") == ActionResult::Success);
  TF_AXIOM(fixture.Add("/B") == ActionResult::Success);

  // No edit of its own: no entry, and Redo stays possible.
  TF_AXIOM(fixture.Run(undo) == ActionResult::Success);
  TF_AXIOM(!fixture.Has("/B") && fixture.stack.CanRedo());
  TF_AXIOM(fixture.stack.GetCommands().size() == 2);

  // Edits after them are recorded, and only these.
  TF_AXIOM(fixture.Run([&](Context &) {
    fixture.Redo();
    fixture.Undo();
    TF_AXIOM(fixture.actions.Redo() == ActionResult::Success);
    TF_AXIOM(fixture.actions.Undo() == ActionResult::Success);
    fixture.Define("/C");
    return ActionResult::Success;
  }) == ActionResult::Success);
  TF_AXIOM(fixture.Has("/A") && !fixture.Has("/B") && fixture.Has("/C"));
  TF_AXIOM(fixture.stack.GetCommands().size() == 2 && !fixture.stack.CanRedo());
  fixture.Undo();
  TF_AXIOM(fixture.Has("/A") && !fixture.Has("/C"));
  fixture.Redo();
  TF_AXIOM(!fixture.Has("/B") && fixture.Has("/C"));

  // In an inner action, then an outer edit.
  TF_AXIOM(fixture.Run([&](Context &) {
    TF_AXIOM(fixture.Run(undo) == ActionResult::Success);
    fixture.Define("/D");
    return ActionResult::Success;
  }) == ActionResult::Success);
  TF_AXIOM(!fixture.Has("/C") && fixture.Has("/D"));
  fixture.Undo();
  TF_AXIOM(fixture.Has("/A") && !fixture.Has("/C") && !fixture.Has("/D"));

  // The step stays when the run is rolled back.
  fixture.Redo();
  TF_AXIOM(fixture.Run([&](Context &) {
    fixture.Undo();
    fixture.Define("/Cancelled");
    return ActionResult::Cancelled;
  }) == ActionResult::Cancelled);
  TF_AXIOM(!fixture.Has("/D") && !fixture.Has("/Cancelled"));
  TF_AXIOM(fixture.stack.CanRedo());

  // After a missed edit, as after a recorded one: refused.
  const SdfLayerRefPtr other = SdfLayer::CreateAnonymous();
  const TfErrorMark mark;
  TF_AXIOM(fixture.Run([&](Context &) {
    other->SetComment("missed");
    TF_AXIOM(fixture.actions.Undo() == ActionResult::Failed);
    TF_AXIOM(fixture.actions.Redo() == ActionResult::Failed);
    return ActionResult::Success;
  }) == ActionResult::Success);
  TF_AXIOM(!mark.IsClean());
  mark.Clear();
  TF_AXIOM(fixture.stack.GetCommands().size() == 2);
}

// The step can edit a layer that is not in the stage, or remove one from it.
void TestUndoLayers() {
  const Fixture fixture;
  const SdfLayerHandle root = fixture.stage->GetRootLayer();
  const SdfLayerRefPtr sub = SdfLayer::CreateAnonymous();
  root->InsertSubLayerPath(sub->GetIdentifier());
  const auto undoThenDefine = [&](const char *path) {
    return fixture.Run([&](Context &) {
      fixture.Undo();
      fixture.Define(path);
      return ActionResult::Success;
    });
  };

  // The layer left the stage: the undo edits it, and it joins again.
  TF_AXIOM(fixture.Run([&](Context &) {
    sub->SetComment("sub");
    root->RemoveSubLayerPath(0);
    return ActionResult::Success;
  }) == ActionResult::Success);
  TF_AXIOM(undoThenDefine("/A") == ActionResult::Success);
  TF_AXIOM(sub->GetComment().empty() && root->GetNumSubLayerPaths() == 1);
  TF_AXIOM(fixture.stack.GetCommands().size() == 1 && fixture.stack.CanUndo());

  // The undo removes a layer, which is then destroyed.
  SdfLayerHandle added;
  TF_AXIOM(fixture.Run([&](Context &) {
    const SdfLayerRefPtr layer = SdfLayer::CreateAnonymous();
    added = layer;
    root->InsertSubLayerPath(layer->GetIdentifier());
    return ActionResult::Success;
  }) == ActionResult::Success);
  TF_AXIOM(added);
  TF_AXIOM(undoThenDefine("/B") == ActionResult::Success);
  TF_AXIOM(!added && fixture.Has("/B"));
  TF_AXIOM(fixture.stack.GetCommands().size() == 2 && fixture.stack.CanUndo());
  fixture.Undo();
  TF_AXIOM(!fixture.Has("/B"));
}

void TestMissed() {
  const Fixture fixture;
  // A layer that the tracker does not know.
  const SdfLayerRefPtr other = SdfLayer::CreateAnonymous();
  const auto edit = [&](const char *path, ActionResult result) {
    return fixture.Run([&](Context &) {
      fixture.Define(path);
      other->SetComment(path);
      return result;
    });
  };

  TF_AXIOM(edit("/A", ActionResult::Success) == ActionResult::Success);
  TF_AXIOM(fixture.Has("/A") && other->GetComment() == "/A");
  TF_AXIOM(!fixture.stack.CanUndo());

  // The recorded edits are rolled back, the others stay.
  TF_AXIOM(edit("/B", ActionResult::Cancelled) == ActionResult::Cancelled);
  TF_AXIOM(!fixture.Has("/B") && other->GetComment() == "/B");

  // A layer that cannot be edited any more cannot be rolled back.
  const SdfLayerHandle root = fixture.stage->GetRootLayer();
  TF_AXIOM(fixture.Run([&](Context &) {
    fixture.Define("/C");
    root->SetPermissionToEdit(false);
    return ActionResult::Cancelled;
  }) == ActionResult::Cancelled);
  TF_AXIOM(fixture.Has("/C"));
}

void TestObsolete() {
  const Fixture fixture;
  TF_AXIOM(fixture.Add("/A") == ActionResult::Success);
  TF_AXIOM(fixture.Add("/B") == ActionResult::Success);
  // An edit outside of an action: the undo of "/B" would be partial.
  fixture.Define("/Other");
  fixture.Undo();
  TF_AXIOM(fixture.Has("/B"));
  TF_AXIOM(fixture.stack.GetCommands().size() == 1 && !fixture.stack.CanRedo());

  const Fixture second;
  TF_AXIOM(second.Add("/A") == ActionResult::Success);
  second.Undo();
  second.Define("/Other");
  second.Redo();
  TF_AXIOM(!second.Has("/A"));
  TF_AXIOM(second.stack.GetCommands().empty());
}

void TestSpheres() {
  const Fixture fixture;
  // The first typed prim of the process: the schemas of USD must not count as
  // missed edits.
  // A prim that the stage already has.
  fixture.Define("/Sphere1");
  const TfType add = ActionType("AddSphereAction");
  TF_AXIOM(fixture.actions.Run(add) == ActionResult::Success);
  TF_AXIOM(fixture.Has("/Sphere2"));
  // The undo frees the name.
  fixture.Undo();
  TF_AXIOM(fixture.actions.Run(add) == ActionResult::Success);
  TF_AXIOM(fixture.Has("/Sphere2") && !fixture.Has("/Sphere3"));

  // An edit target in a reference cannot hold a new root prim.
  const SdfLayerRefPtr asset = SdfLayer::CreateAnonymous(".usda");
  TF_AXIOM(asset->ImportFromString(
      "#usda 1.0\n(defaultPrim = \"A\")\ndef \"A\" {}\n"));
  const UsdPrim prim = fixture.stage->DefinePrim(SdfPath("/R"));
  TF_AXIOM(prim.GetReferences().AddReference(asset->GetIdentifier()));
  const PcpNodeRef node =
      *prim.GetPrimIndex().GetRootNode().GetChildrenRange().first;
  fixture.stage->SetEditTarget(UsdEditTarget(asset, node));

  const TfErrorMark mark;
  TF_AXIOM(fixture.actions.Run(add) == ActionResult::Failed);
  TF_AXIOM(!mark.IsClean());
  mark.Clear();
  TF_AXIOM(!fixture.Has("/Sphere3"));
  TF_AXIOM(fixture.actions.Run(ActionType("AddManySpheresAction")) ==
           ActionResult::Failed);
  mark.Clear();
  TF_AXIOM(!fixture.Has("/Sphere3"));
}

// Both actions fail when the layer of the edit target cannot be edited.
void TestLockedLayer() {
  const Fixture fixture;
  fixture.stage->GetRootLayer()->SetPermissionToEdit(false);
  for (const char *name : {"AddSphereAction", "AddManySpheresAction"}) {
    const TfErrorMark mark;
    TF_AXIOM(fixture.actions.Run(ActionType(name)) == ActionResult::Failed);
    TF_AXIOM(!mark.IsClean());
    mark.Clear();
    TF_AXIOM(!fixture.Has("/Sphere1") && !fixture.stack.CanUndo());
  }
}

void TestManySpheres() {
  const Fixture fixture;
  fixture.Define("/Sphere2");
  const SdfLayerHandle root = fixture.stage->GetRootLayer();
  const auto text = [&] {
    std::string result;
    TF_AXIOM(root->ExportToString(&result));
    return result;
  };
  const std::string before = text();
  TF_AXIOM(fixture.actions.Run(ActionType("AddManySpheresAction")) ==
           ActionResult::Success);
  // 100 new names, around the one that the stage had.
  TF_AXIOM(fixture.Has("/Sphere1") && fixture.Has("/Sphere101") &&
           !fixture.Has("/Sphere102"));
  TF_AXIOM(fixture.stage->GetPrimAtPath(SdfPath("/Sphere2"))
               .GetTypeName()
               .IsEmpty());
  // Valid for the USD API, as the spheres of AddSphereAction.
  const UsdGeomSphere sphere(fixture.stage->GetPrimAtPath(SdfPath("/Sphere1")));
  double radius = 0;
  // The radius of the two actions.
  // NOLINTNEXTLINE(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
  TF_AXIOM(sphere.GetRadiusAttr().Get(&radius) && radius == 0.5);
  bool reset = false;
  TF_AXIOM(sphere.GetOrderedXformOps(&reset).size() == 1);

  const std::string after = text();
  fixture.Undo();
  TF_AXIOM(text() == before);
  fixture.Redo();
  TF_AXIOM(text() == after);
}

void TestParameters() {
  const Fixture fixture;
  const TfType type = TfType::Find<ParameterAction>();
  Script &script = TheScript();
  script = Script();
  const auto run = [&](const ED_NS::ParameterValues &values) {
    return fixture.actions.Run(type, values);
  };
  const auto size = [&] { return script.got.Get<double>(Size()); };

  // The default, and the value of the caller.
  TF_AXIOM(run({{Path(), VtValue(std::string("/A"))}}) ==
           ActionResult::Success);
  TF_AXIOM(size() == 1.0 && script.got.Get<std::string>(Name()) == "a" &&
           script.got.Get<std::string>(Path()) == "/A");

  // Prepare() sets over the defaults, and the caller over Prepare(). A soft
  // limit does not stop a value.
  script.prepare = [](ED_NS::Parameters &params) {
    params.Set(Size(), VtValue(3.0));
    params.Set(Path(), VtValue(std::string("/Prepared")));
  };
  TF_AXIOM(run({}) == ActionResult::Success);
  TF_AXIOM(size() == 3.0 && script.got.Get<std::string>(Path()) == "/Prepared");
  TF_AXIOM(run({{Size(), VtValue(10.0)}}) == ActionResult::Success);
  TF_AXIOM(size() == 10.0);
  TF_AXIOM(run({{Size(), VtValue(0.0)}}) == ActionResult::Success);
  TF_AXIOM(size() == 0.0);

  // Wrong values: no code of the action runs.
  script.nameLimits = {.max = 1.0};
  const int prepared = script.prepared;
  const int executed = script.executed;
  for (const ED_NS::ParameterValues &wrong :
       {ED_NS::ParameterValues{{TfToken("unknown"), VtValue(1.0)}},
        ED_NS::ParameterValues{{Size(), VtValue(2)}},
        ED_NS::ParameterValues{{Size(), VtValue()}},
        ED_NS::ParameterValues{{Size(), VtValue(-1.0)}},
        ED_NS::ParameterValues{{Size(), VtValue(11.0)}},
        ED_NS::ParameterValues{
            {Size(), VtValue(std::numeric_limits<double>::quiet_NaN())}},
        ED_NS::ParameterValues{{Name(), VtValue(std::string("b"))}}}) {
    const TfErrorMark mark;
    TF_AXIOM(run(wrong) == ActionResult::Failed);
    TF_AXIOM(!mark.IsClean());
    mark.Clear();
  }
  TF_AXIOM(script.prepared == prepared && script.executed == executed);
  script.nameLimits = {};

  // Prepare() sets a wrong value: Execute() does not run.
  for (const VtValue &wrong : {VtValue(2), VtValue(11.0)}) {
    script.prepare = [&](ED_NS::Parameters &params) {
      params.Set(Size(), wrong);
      params.Set(Path(), VtValue(std::string("/Prepared")));
    };
    const TfErrorMark mark;
    TF_AXIOM(run({}) == ActionResult::Failed);
    TF_AXIOM(!mark.IsClean());
    mark.Clear();
  }
  TF_AXIOM(script.executed == executed);

  // A required value that no one gives: Prepare() runs, but not Execute().
  script.prepare = [](ED_NS::Parameters &) {};
  const TfErrorMark mark;
  TF_AXIOM(run({}) == ActionResult::Failed);
  TF_AXIOM(!mark.IsClean());
  mark.Clear();
  TF_AXIOM(script.executed == executed);
}

} // namespace

int main() {
  const TfErrorMark mark;
  TestResults();
  TestNested();
  TestUndoInAction();
  TestUndoLayers();
  TestMissed();
  TestObsolete();
  TestSpheres();
  TestManySpheres();
  TestLockedLayer();
  TestParameters();
  TF_AXIOM(mark.IsClean());
}
