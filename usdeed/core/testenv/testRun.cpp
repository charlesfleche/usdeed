// Running the actions: their results, the entries of the undo stack, and Undo
// and Redo.

// cppcheck does not see that a run or an Execute() changes what a reference
// gives: it takes the checks of the values from before for always true. Nor
// does it see that TF_AXIOM stops the test on a null pointer.
// cppcheck-suppress-file knownConditionTrueFalse
// cppcheck-suppress-file knownArgument
// cppcheck-suppress-file nullPointerRedundantCheck

#include "usdeed/core/action/activate.h"
#include "usdeed/core/action/select.h"
#include "usdeed/core/action/sphere.h"
#include "usdeed/core/action/stage.h"
#include "usdeed/core/action/types.h"
#include "usdeed/core/context/action.h"
#include "usdeed/core/context/selection.h"
#include "usdeed/core/context/stage.h"
#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/parameter.h>
#include <usdeed/base/action/registry.h>
#include <usdeed/base/command/stack.h>
#include <usdeed/base/context/context.h>
#include <usdeed/base/context/manager.h>

#include <pxr/base/arch/fileSystem.h>
#include <pxr/base/gf/vec3d.h>
#include <pxr/base/plug/registry.h>
#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/error.h>
#include <pxr/base/tf/errorMark.h>
#include <pxr/base/tf/fileUtils.h>
#include <pxr/base/tf/token.h>
#include <pxr/base/tf/type.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>
#include <pxr/usd/pcp/node.h>
#include <pxr/usd/pcp/primIndex.h>
#include <pxr/usd/sdf/attributeSpec.h>
#include <pxr/usd/sdf/declareHandles.h>
#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/sdf/primSpec.h>
#include <pxr/usd/sdf/schema.h>
#include <pxr/usd/sdf/types.h>
#include <pxr/usd/usd/common.h>
#include <pxr/usd/usd/editContext.h>
#include <pxr/usd/usd/editTarget.h>
#include <pxr/usd/usd/inherits.h>
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usd/references.h>
#include <pxr/usd/usd/stage.h>
#include <pxr/usd/usdGeom/sphere.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

PXR_NAMESPACE_USING_DIRECTIVE

using ED_NS::ActionResult;
using ED_NS::ActionStatus;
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
  [[nodiscard]] static bool CanExecute(Context & /*ctx*/) { return true; }

  ActionResult Execute(Context &ctx) override {
    // A copy: the edit can set the one of an inner action.
    return std::exchange(Next(), {})(ctx);
  }
};

REGISTER_ACTION(TestAction)

// The numbers are the values of the tests.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

namespace {

// What the runs of ParameterAction do.
struct Script final {
  std::function<ActionResult(Context &, ED_NS::ActionBase &)> execute =
      [](Context &, ED_NS::ActionBase &) {
        return ActionResult{.status = ActionStatus::Adjustable};
      };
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

} // namespace

// A number with limits.
class ParameterAction final : public ED_NS::ActionBase {
public:
  ParameterAction() {
    AddParameter({.name = Size(),
                  .text = "Size",
                  .defaultValue = VtValue(1.0),
                  .soft = {.min = 1.0, .max = 2.0},
                  .hard = {.min = 0.0, .max = 10.0}});
  }
  [[nodiscard]] static bool CanExecute(Context & /*ctx*/) { return true; }

  ActionResult Execute(Context &ctx) override {
    ++TheScript().executed;
    return TheScript().execute(ctx, *this);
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

// Values to set on an action.
using Values = std::vector<std::pair<TfToken, VtValue>>;

// A new action of `type` with these values, as a caller makes it.
[[nodiscard]] std::unique_ptr<ED_NS::ActionBase>
Make(const TfType &type, const Values &values = {}) {
  auto action = ED_NS::ActionRegistry::CreateAction(type);
  TF_AXIOM(action);
  for (const auto &[name, value] : values) {
    TF_AXIOM(action->SetParameter(name, value));
  }
  return action;
}

// The result has `reason`, and `mark` one error with it.
void CheckFailure(const ActionResult &result, const TfErrorMark &mark,
                  const std::string &reason) {
  TF_AXIOM(result == ActionStatus::Failed);
  TF_AXIOM(result.message.find(reason) != std::string::npos);
  TF_AXIOM(std::count_if(mark.begin(), mark.end(), [&](const TfError &error) {
             return error.GetCommentary().find(reason) != std::string::npos;
           }) == 1);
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
    return actions.Run(Make(TfType::Find<TestAction>()));
  }

  void Undo() const {
    // As in Run().
    // cppcheck-suppress danglingTempReference
    TF_AXIOM(actions.Run(Make(ActionType("UndoAction"))) == ActionStatus::Done);
  }

  void Redo() const {
    // As in Run().
    // cppcheck-suppress danglingTempReference
    TF_AXIOM(actions.Run(Make(ActionType("RedoAction"))) == ActionStatus::Done);
  }

  void Define(const char *path) const {
    TF_AXIOM(stage->DefinePrim(SdfPath(path)));
  }

  [[nodiscard]] bool Has(const char *path) const {
    return static_cast<bool>(stage->GetPrimAtPath(SdfPath(path)));
  }

  // An action that defines `path`, then returns `result`.
  ActionResult Add(const char *path, const ActionResult &result = ActionResult{
                                         .status = ActionStatus::Done}) const {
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
  TF_AXIOM(fixture.actions.Undo() == ActionStatus::Done);
  TF_AXIOM(fixture.actions.Redo() == ActionStatus::Done);
  fixture.Undo();
  fixture.Redo();

  TF_AXIOM(fixture.Add("/A") == ActionStatus::Done);
  TF_AXIOM(fixture.stack.GetSize() == 1);
  TF_AXIOM(fixture.stack.GetCurrentCommand().GetText() == "TestAction");
  fixture.Undo();
  TF_AXIOM(!fixture.Has("/A"));
  // The Undo action adds no entry.
  TF_AXIOM(fixture.stack.GetSize() == 1 && fixture.stack.CanRedo());

  // Without edits: no entry, and Redo stays possible.
  TF_AXIOM(fixture.Run([](Context &) {
    return ActionResult{.status = ActionStatus::Done};
  }) == ActionStatus::Done);
  TF_AXIOM(fixture.stack.GetSize() == 1);
  TF_AXIOM(fixture.stack.CanRedo());
  fixture.Redo();
  TF_AXIOM(fixture.Has("/A"));

  const TfErrorMark mark;
  TF_AXIOM(fixture.Add("/Cancelled",
                       ActionResult{.status = ActionStatus::Cancelled}) ==
           ActionStatus::Cancelled);
  TF_AXIOM(!fixture.Has("/Cancelled") && mark.IsClean());
  CheckFailure(
      fixture.Add("/Failed", ActionResult{.status = ActionStatus::Failed,
                                          .message = "the test fails"}),
      mark, "the test fails");
  TF_AXIOM(!fixture.Has("/Failed"));
  mark.Clear();
  TF_AXIOM(fixture.stack.GetSize() == 1);
}

void TestNested() {
  const Fixture fixture;
  const TfErrorMark mark;
  // An inner action, then an outer edit: one entry. A failed inner action keeps
  // its edits when the outer one succeeds.
  TF_AXIOM(fixture.Run([&](Context &) {
    TF_AXIOM(fixture.Add("/Inner") == ActionStatus::Done);
    TF_AXIOM(
        fixture.Add("/Failed", ActionResult{.status = ActionStatus::Failed,
                                            .message = "the test fails"}) ==
        ActionStatus::Failed);
    fixture.Define("/Outer");
    return ActionResult{.status = ActionStatus::Done};
  }) == ActionStatus::Done);
  TF_AXIOM(fixture.Has("/Inner") && fixture.Has("/Failed") &&
           fixture.Has("/Outer"));
  TF_AXIOM(fixture.stack.GetSize() == 1);
  fixture.Undo();
  TF_AXIOM(!fixture.Has("/Inner") && !fixture.Has("/Failed") &&
           !fixture.Has("/Outer"));

  // The outer action fails: all is rolled back. The inner one reports nothing.
  mark.Clear();
  CheckFailure(fixture.Run([&](Context &) {
    return fixture.Add("/A", ActionResult{.status = ActionStatus::Failed,
                                          .message = "the test fails"});
  }),
               mark, "the test fails");
  TF_AXIOM(!fixture.Has("/A"));
  mark.Clear();

  // Undo and Redo in an action are refused, and the record stays correct.
  TF_AXIOM(fixture.Add("/Before") == ActionStatus::Done);
  TF_AXIOM(fixture.Run([&](Context &) {
    fixture.Define("/First");
    TF_AXIOM(fixture.actions.Run(Make(ActionType("UndoAction"))) ==
             ActionStatus::Failed);
    TF_AXIOM(fixture.actions.Run(Make(ActionType("RedoAction"))) ==
             ActionStatus::Failed);
    TF_AXIOM(fixture.Has("/Before"));
    fixture.Define("/Second");
    return ActionResult{.status = ActionStatus::Done};
  }) == ActionStatus::Done);
  TF_AXIOM(mark.IsClean());
  TF_AXIOM(fixture.stack.GetSize() == 2);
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
    return ActionResult{.status = ActionStatus::Done};
  };
  TF_AXIOM(fixture.Add("/A") == ActionStatus::Done);
  TF_AXIOM(fixture.Add("/B") == ActionStatus::Done);

  // No edit of its own: no entry, and Redo stays possible.
  TF_AXIOM(fixture.Run(undo) == ActionStatus::Done);
  TF_AXIOM(!fixture.Has("/B") && fixture.stack.CanRedo());
  TF_AXIOM(fixture.stack.GetSize() == 2);

  // Edits after them are recorded, and only these.
  TF_AXIOM(fixture.Run([&](Context &) {
    fixture.Redo();
    fixture.Undo();
    TF_AXIOM(fixture.actions.Redo() == ActionStatus::Done);
    TF_AXIOM(fixture.actions.Undo() == ActionStatus::Done);
    fixture.Define("/C");
    return ActionResult{.status = ActionStatus::Done};
  }) == ActionStatus::Done);
  TF_AXIOM(fixture.Has("/A") && !fixture.Has("/B") && fixture.Has("/C"));
  TF_AXIOM(fixture.stack.GetSize() == 2 && !fixture.stack.CanRedo());
  fixture.Undo();
  TF_AXIOM(fixture.Has("/A") && !fixture.Has("/C"));
  fixture.Redo();
  TF_AXIOM(!fixture.Has("/B") && fixture.Has("/C"));

  // In an inner action, then an outer edit.
  TF_AXIOM(fixture.Run([&](Context &) {
    TF_AXIOM(fixture.Run(undo) == ActionStatus::Done);
    fixture.Define("/D");
    return ActionResult{.status = ActionStatus::Done};
  }) == ActionStatus::Done);
  TF_AXIOM(!fixture.Has("/C") && fixture.Has("/D"));
  fixture.Undo();
  TF_AXIOM(fixture.Has("/A") && !fixture.Has("/C") && !fixture.Has("/D"));

  // The step stays when the run is rolled back.
  fixture.Redo();
  TF_AXIOM(fixture.Run([&](Context &) {
    fixture.Undo();
    fixture.Define("/Cancelled");
    return ActionResult{.status = ActionStatus::Cancelled};
  }) == ActionStatus::Cancelled);
  TF_AXIOM(!fixture.Has("/D") && !fixture.Has("/Cancelled"));
  TF_AXIOM(fixture.stack.CanRedo());

  // After a missed edit, as after a recorded one: refused.
  const SdfLayerRefPtr other = SdfLayer::CreateAnonymous();
  const TfErrorMark mark;
  TF_AXIOM(fixture.Run([&](Context &) {
    other->SetComment("missed");
    TF_AXIOM(fixture.actions.Undo() == ActionStatus::Failed);
    TF_AXIOM(fixture.actions.Redo() == ActionStatus::Failed);
    return ActionResult{.status = ActionStatus::Done};
  }) == ActionStatus::Done);
  TF_AXIOM(mark.IsClean());
  TF_AXIOM(fixture.stack.GetSize() == 2);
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
      return ActionResult{.status = ActionStatus::Done};
    });
  };

  // The layer left the stage: the undo edits it, and it joins again.
  TF_AXIOM(fixture.Run([&](Context &) {
    sub->SetComment("sub");
    root->RemoveSubLayerPath(0);
    return ActionResult{.status = ActionStatus::Done};
  }) == ActionStatus::Done);
  TF_AXIOM(undoThenDefine("/A") == ActionStatus::Done);
  TF_AXIOM(sub->GetComment().empty() && root->GetNumSubLayerPaths() == 1);
  TF_AXIOM(fixture.stack.GetSize() == 1 && fixture.stack.CanUndo());

  // The undo removes a layer, which is then destroyed.
  SdfLayerHandle added;
  TF_AXIOM(fixture.Run([&](Context &) {
    const SdfLayerRefPtr layer = SdfLayer::CreateAnonymous();
    added = layer;
    root->InsertSubLayerPath(layer->GetIdentifier());
    return ActionResult{.status = ActionStatus::Done};
  }) == ActionStatus::Done);
  TF_AXIOM(added);
  TF_AXIOM(undoThenDefine("/B") == ActionStatus::Done);
  TF_AXIOM(!added && fixture.Has("/B"));
  TF_AXIOM(fixture.stack.GetSize() == 2 && fixture.stack.CanUndo());
  fixture.Undo();
  TF_AXIOM(!fixture.Has("/B"));
}

void TestMissed() {
  const Fixture fixture;
  // A layer that the tracker does not know.
  const SdfLayerRefPtr other = SdfLayer::CreateAnonymous();
  const auto edit = [&](const char *path, const ActionResult &result) {
    return fixture.Run([&](Context &) {
      fixture.Define(path);
      other->SetComment(path);
      return result;
    });
  };

  TF_AXIOM(edit("/A", ActionResult{.status = ActionStatus::Done}) ==
           ActionStatus::Done);
  TF_AXIOM(fixture.Has("/A") && other->GetComment() == "/A");
  TF_AXIOM(!fixture.stack.CanUndo());

  // The recorded edits are rolled back, the others stay.
  TF_AXIOM(edit("/B", ActionResult{.status = ActionStatus::Cancelled}) ==
           ActionStatus::Cancelled);
  TF_AXIOM(!fixture.Has("/B") && other->GetComment() == "/B");

  // A layer that cannot be edited any more cannot be rolled back.
  const SdfLayerHandle root = fixture.stage->GetRootLayer();
  TF_AXIOM(fixture.Run([&](Context &) {
    fixture.Define("/C");
    root->SetPermissionToEdit(false);
    return ActionResult{.status = ActionStatus::Cancelled};
  }) == ActionStatus::Cancelled);
  TF_AXIOM(fixture.Has("/C"));
}

void TestObsolete() {
  const Fixture fixture;
  TF_AXIOM(fixture.Add("/A") == ActionStatus::Done);
  TF_AXIOM(fixture.Add("/B") == ActionStatus::Done);
  // An edit outside of an action: the undo of "/B" would be partial.
  fixture.Define("/Other");
  fixture.Undo();
  TF_AXIOM(fixture.Has("/B"));
  TF_AXIOM(fixture.stack.GetSize() == 1 && !fixture.stack.CanRedo());

  const Fixture second;
  TF_AXIOM(second.Add("/A") == ActionStatus::Done);
  second.Undo();
  second.Define("/Other");
  second.Redo();
  TF_AXIOM(!second.Has("/A"));
  TF_AXIOM(second.stack.GetSize() == 0);
}

void TestSpheres() {
  const Fixture fixture;
  // The first typed prim of the process: the schemas of USD must not count as
  // missed edits.
  // A prim that the stage already has.
  fixture.Define("/Sphere1");
  const TfType add = ActionType("AddSphereAction");
  TF_AXIOM(fixture.actions.Run(Make(add)) == ActionStatus::Adjustable);
  TF_AXIOM(fixture.Has("/Sphere2"));
  // The undo frees the name.
  fixture.Undo();
  TF_AXIOM(fixture.actions.Run(Make(add)) == ActionStatus::Adjustable);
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
  CheckFailure(fixture.actions.Run(Make(add)), mark, "cannot define /Sphere");
  mark.Clear();
  TF_AXIOM(!fixture.Has("/Sphere3"));
  CheckFailure(fixture.actions.Run(Make(ActionType("AddManySpheresAction"))),
               mark, "cannot hold new root prims");
  mark.Clear();
  TF_AXIOM(!fixture.Has("/Sphere3"));
  CheckFailure(fixture.actions.Run(Make(ActionType("CylinderAction"))), mark,
               "cannot define /Cylinder");
  mark.Clear();
  TF_AXIOM(!fixture.Has("/Cylinder1"));
}

// "Add cylinders" leaves the prims that the stage already has as they are.
void TestCylinders() {
  const Fixture fixture;
  // Not the first names only: a free name can come between two used ones.
  fixture.Define("/Cylinder1");
  fixture.Define("/Cylinder3");
  TF_AXIOM(fixture.actions.Run(Make(ActionType("CylinderAction"))) ==
           ActionStatus::Done);
  for (const char *path : {"/Cylinder1", "/Cylinder3"}) {
    const UsdPrim prim = fixture.stage->GetPrimAtPath(SdfPath(path));
    TF_AXIOM(prim.GetTypeName().IsEmpty());
    TF_AXIOM(prim.GetAuthoredProperties().empty());
  }
  // At least three new ones, on the free names.
  TF_AXIOM(fixture.Has("/Cylinder2") && fixture.Has("/Cylinder4") &&
           fixture.Has("/Cylinder5"));
}

// These actions fail when the layer of the edit target cannot be edited.
void TestLockedLayer() {
  const Fixture fixture;
  fixture.stage->GetRootLayer()->SetPermissionToEdit(false);
  for (const auto &[name, reason] :
       {std::pair("AddSphereAction", "cannot define /Sphere1"),
        std::pair("AddManySpheresAction", "cannot be edited"),
        std::pair("CylinderAction", "cannot define /Cylinder")}) {
    const TfErrorMark mark;
    CheckFailure(fixture.actions.Run(Make(ActionType(name))), mark, reason);
    mark.Clear();
    TF_AXIOM(!fixture.Has("/Sphere1") && !fixture.stack.CanUndo());
  }
}

// The stage does not use a muted layer, but it can stay the edit target. An
// edit there is rolled back, or has an undo entry.
void TestMutedLayer() {
  const Fixture fixture;
  const SdfLayerRefPtr sub = SdfLayer::CreateAnonymous(".usda");
  fixture.stage->GetRootLayer()->InsertSubLayerPath(sub->GetIdentifier());
  // In this order: a muted layer cannot become the edit target.
  fixture.stage->SetEditTarget(UsdEditTarget(sub));
  fixture.stage->MuteLayer(sub->GetIdentifier());
  const auto text = [&] {
    std::string result;
    TF_AXIOM(sub->ExportToString(&result));
    return result;
  };
  const std::string before = text();

  // These actions fail. Define() gives an invalid prim there, but it leaves a
  // spec.
  for (const auto &[name, reason] :
       {std::pair("AddSphereAction", "cannot define /Sphere1"),
        std::pair("AddManySpheresAction", "is muted"),
        std::pair("CylinderAction", "cannot define /Cylinder")}) {
    const TfErrorMark mark;
    CheckFailure(fixture.actions.Run(Make(ActionType(name))), mark, reason);
    mark.Clear();
    TF_AXIOM(text() == before && !fixture.stack.CanUndo());
  }

  // An action that succeeds has an entry.
  TF_AXIOM(fixture.Run([&](Context &) {
    SdfCreatePrimInLayer(sub, SdfPath("/A"));
    return ActionResult{.status = ActionStatus::Done};
  }) == ActionStatus::Done);
  const std::string after = text();
  TF_AXIOM(after != before && fixture.stack.GetSize() == 1);
  fixture.Undo();
  TF_AXIOM(text() == before);
  fixture.Redo();
  TF_AXIOM(text() == after);

  // The muting destroys a layer that only the stage holds: the edit target has
  // no layer then.
  const Fixture alone;
  std::string identifier;
  {
    const SdfLayerRefPtr gone = SdfLayer::CreateAnonymous(".usda");
    identifier = gone->GetIdentifier();
    alone.stage->GetRootLayer()->InsertSubLayerPath(identifier);
    alone.stage->SetEditTarget(UsdEditTarget(gone));
  }
  alone.stage->MuteLayer(identifier);
  TF_AXIOM(!alone.stage->GetEditTarget().GetLayer());
  const TfErrorMark mark;
  CheckFailure(alone.actions.Run(Make(ActionType("AddManySpheresAction"))),
               mark, "is muted");
  mark.Clear();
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
  TF_AXIOM(fixture.actions.Run(Make(ActionType("AddManySpheresAction"))) ==
           ActionStatus::Adjustable);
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

// A run of ParameterAction: it writes its size in the comment of the root
// layer, which is the whole result of the run, and defines /S when the size is
// more than zero.
// The members are what the tests use.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes,cppcoreguidelines-avoid-const-or-ref-data-members)
struct Sized final {
  const Fixture &fixture;
  Script &script = TheScript();

  explicit Sized(const Fixture &host) : fixture(host) {
    script = Script();
    Returns(ActionResult{.status = ActionStatus::Adjustable});
  }

  // Each Execute() edits for its size, in place, then returns `result`.
  void Returns(const ActionResult &result) const {
    script.execute = [this, result](Context &,
                                    const ED_NS::ActionBase &action) {
      Edit(action);
      return result;
    };
  }

  void Edit(const ED_NS::ActionBase &action) const {
    const double size = action.Get<double>(Size());
    const SdfLayerHandle root = fixture.stage->GetRootLayer();
    if (size > 0) {
      root->SetComment(std::to_string(size));
      fixture.Define("/S");
    } else if (fixture.Has("/S")) {
      TF_AXIOM(
          fixture.stage->GetPseudoRoot().ClearMetadata(SdfFieldKeys->Comment));
      TF_AXIOM(fixture.stage->RemovePrim(SdfPath("/S")));
    }
  }

  [[nodiscard]] ActionResult Run(double size = 1.0) const {
    return fixture.actions.Run(
        Make(TfType::Find<ParameterAction>(), {{Size(), VtValue(size)}}));
  }

  // What the panel does at a change: sets the value, and executes.
  [[nodiscard]] ActionResult Execute(double size) const {
    const auto *active = fixture.actions.GetActive();
    TF_AXIOM(active != nullptr);
    TF_AXIOM(active->action->SetParameter(Size(), VtValue(size)));
    return fixture.actions.RunActiveAction();
  }

  [[nodiscard]] bool IsActive() const {
    return fixture.actions.GetActive() != nullptr;
  }

  [[nodiscard]] std::string Text() const {
    std::string text;
    TF_AXIOM(fixture.stage->GetRootLayer()->ExportToString(&text));
    return text;
  }

  // The result of a run with this size.
  [[nodiscard]] bool Shows(double size) const {
    return fixture.Has("/S") &&
           fixture.stage->GetRootLayer()->GetComment() == std::to_string(size);
  }

  [[nodiscard]] size_t Entries() const { return fixture.stack.GetSize(); }
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-avoid-const-or-ref-data-members)

// What the first Execute() does with each status.
void TestStatuses() {
  const Fixture fixture;
  const Sized sized(fixture);
  const std::string before = sized.Text();
  const TfErrorMark mark;
  // No action.
  CheckFailure(fixture.actions.Run(
                   ED_NS::ActionRegistry::CreateAction(TfType::Find<int>())),
               mark, "there is no action");
  mark.Clear();

  sized.Returns(ActionResult{.status = ActionStatus::Done});
  TF_AXIOM(sized.Run() == ActionStatus::Done);
  TF_AXIOM(sized.Shows(1.0) && !sized.IsActive() && sized.Entries() == 1);
  fixture.Undo();

  sized.Returns(ActionResult{.status = ActionStatus::Adjustable});
  TF_AXIOM(sized.Run() == ActionStatus::Adjustable);
  const auto *active = fixture.actions.GetActive();
  TF_AXIOM(active != nullptr &&
           active->lastExecutionStatus == ActionStatus::Adjustable);
  TF_AXIOM(active->label == "ParameterAction" && active->message.empty());
  TF_AXIOM(active->action->Get<double>(Size()) == 1.0);
  TF_AXIOM(sized.Shows(1.0) && sized.Entries() == 1);
  fixture.Undo();

  // Without an edit: no error, and no entry.
  sized.script.execute = [](Context &, ED_NS::ActionBase &) {
    return ActionResult{.status = ActionStatus::NeedsInput,
                        .message = "give a size"};
  };
  TF_AXIOM(sized.Run() == ActionStatus::NeedsInput);
  active = fixture.actions.GetActive();
  TF_AXIOM(active != nullptr &&
           active->lastExecutionStatus == ActionStatus::NeedsInput);
  TF_AXIOM(active->message == "give a size" && mark.IsClean());
  TF_AXIOM(fixture.stack.CanRedo());
  fixture.actions.Release();
  TF_AXIOM(!sized.IsActive());

  // An edit is rolled back, with an error. It stays active.
  sized.Returns(ActionResult{.status = ActionStatus::NeedsInput,
                             .message = "give a size"});
  TF_AXIOM(sized.Run() == ActionStatus::NeedsInput);
  TF_AXIOM(!mark.IsClean());
  mark.Clear();
  TF_AXIOM(sized.Text() == before && sized.IsActive());

  // Nothing is active after a first Execute() that failed or was cancelled.
  sized.Returns(ActionResult{.status = ActionStatus::Failed,
                             .message = "the test fails"});
  CheckFailure(sized.Run(), mark, "the test fails");
  mark.Clear();
  TF_AXIOM(sized.Text() == before && !sized.IsActive());
  sized.Returns(ActionResult{.status = ActionStatus::Cancelled});
  TF_AXIOM(sized.Run() == ActionStatus::Cancelled);
  TF_AXIOM(sized.Text() == before && !sized.IsActive() && mark.IsClean());

  // In an other action, it does not become active.
  sized.Returns(ActionResult{.status = ActionStatus::Adjustable});
  TF_AXIOM(fixture.Run([&](Context &) {
    TF_AXIOM(sized.Run() == ActionStatus::Adjustable);
    return ActionResult{.status = ActionStatus::Done};
  }) == ActionStatus::Done);
  TF_AXIOM(!sized.IsActive());

  // Nor when it called Undo, or missed an edit, or cannot be rolled back.
  const SdfLayerRefPtr other = SdfLayer::CreateAnonymous();
  const auto never = [&](const ActionResult &result,
                         const std::function<void()> &edit) {
    sized.script.execute = [&](Context &, ED_NS::ActionBase &) {
      edit();
      return result;
    };
    TF_AXIOM(sized.Run() == result.status);
    TF_AXIOM(!sized.IsActive());
  };
  never(ActionResult{.status = ActionStatus::Adjustable},
        [&] { fixture.Undo(); });
  never(ActionResult{.status = ActionStatus::Adjustable},
        [&] { other->SetComment("missed"); });
  never(ActionResult{.status = ActionStatus::NeedsInput, .message = "n"},
        [&] { other->SetComment("again"); });
}

// Several Execute() are one entry, and a failure keeps the last result.
void TestExecute() {
  const Fixture fixture;
  const Sized sized(fixture);
  const std::string before = sized.Text();
  TF_AXIOM(sized.Run() == ActionStatus::Adjustable);
  TF_AXIOM(sized.Execute(2.0) == ActionStatus::Adjustable);
  TF_AXIOM(sized.Execute(3.0) == ActionStatus::Adjustable);
  TF_AXIOM(sized.Shows(3.0) && sized.Entries() == 1);
  TF_AXIOM(sized.script.executed == 3);
  const std::string three = sized.Text();

  // The value of the user stays, and the message shows. An other layer edit is
  // rolled back too.
  const auto *active = fixture.actions.GetActive();
  sized.script.execute = [&](Context &, const ED_NS::ActionBase &action) {
    sized.Edit(action);
    fixture.Define("/Partial");
    return ActionResult{.status = ActionStatus::Failed,
                        .message = "the test fails"};
  };
  const TfErrorMark mark;
  CheckFailure(sized.Execute(4.0), mark, "the test fails");
  mark.Clear();
  TF_AXIOM(sized.Text() == three && sized.Entries() == 1);
  TF_AXIOM(fixture.actions.GetActive() == active);
  TF_AXIOM(active->lastExecutionStatus == ActionStatus::Adjustable);
  TF_AXIOM(active->message == "the test fails");
  TF_AXIOM(active->action->Get<double>(Size()) == 4.0);

  // NeedsInput changes what the panel is, also until the next failure.
  sized.Returns(ActionResult{.status = ActionStatus::NeedsInput,
                             .message = "give a size"});
  TF_AXIOM(sized.Execute(4.0) == ActionStatus::NeedsInput);
  TF_AXIOM(!mark.IsClean());
  mark.Clear();
  TF_AXIOM(sized.Text() == three && sized.IsActive());
  TF_AXIOM(active->lastExecutionStatus == ActionStatus::NeedsInput);
  sized.Returns(
      ActionResult{.status = ActionStatus::Failed, .message = "again"});
  CheckFailure(sized.Execute(4.0), mark, "again");
  mark.Clear();
  TF_AXIOM(active->lastExecutionStatus == ActionStatus::NeedsInput);
  sized.Returns(ActionResult{.status = ActionStatus::Adjustable});
  TF_AXIOM(sized.Execute(5.0) == ActionStatus::Adjustable);
  TF_AXIOM(active->lastExecutionStatus == ActionStatus::Adjustable);
  TF_AXIOM(active->message.empty());

  // Done keeps the edits in the same entry, and releases.
  sized.Returns(ActionResult{.status = ActionStatus::Done});
  TF_AXIOM(sized.Execute(6.0) == ActionStatus::Done);
  TF_AXIOM(sized.Shows(6.0) && sized.Entries() == 1 && !sized.IsActive());
  fixture.Undo();
  TF_AXIOM(sized.Text() == before);

  // Cancelled rolls back this Execute() only, and releases.
  sized.Returns(ActionResult{.status = ActionStatus::Adjustable});
  TF_AXIOM(sized.Run(2.0) == ActionStatus::Adjustable);
  const std::string two = sized.Text();
  sized.Returns(ActionResult{.status = ActionStatus::Cancelled});
  TF_AXIOM(sized.Execute(3.0) == ActionStatus::Cancelled);
  TF_AXIOM(sized.Text() == two && !sized.IsActive() && mark.IsClean());
}

// The entry comes with the first edit, and stays when the edits are gone.
void TestExecuteEmpty() {
  const Fixture fixture;
  const Sized sized(fixture);
  const std::string before = sized.Text();
  TF_AXIOM(fixture.Add("/A") == ActionStatus::Done);
  fixture.Undo();
  TF_AXIOM(sized.Run(0.0) == ActionStatus::Adjustable);
  TF_AXIOM(sized.Execute(0.0) == ActionStatus::Adjustable);
  // No edit yet: Redo is still possible.
  TF_AXIOM(fixture.stack.CanRedo() && !fixture.stack.CanUndo());
  TF_AXIOM(sized.Execute(1.0) == ActionStatus::Adjustable);
  TF_AXIOM(sized.Shows(1.0) && sized.Entries() == 1 &&
           !fixture.stack.CanRedo());
  TF_AXIOM(sized.Execute(0.0) == ActionStatus::Adjustable);
  TF_AXIOM(sized.Text() == before && sized.Entries() == 1);
  TF_AXIOM(sized.Execute(2.0) == ActionStatus::Adjustable);
  TF_AXIOM(sized.Shows(2.0) && sized.Entries() == 1);
  fixture.Undo();
  TF_AXIOM(sized.Text() == before);
}

// What releases the active action.
void TestRelease() {
  const Fixture fixture;
  const Sized sized(fixture);
  // A new size each time, so that each run edits, and has an entry.
  double size = 1.0;
  const auto start = [&] {
    sized.Returns(ActionResult{.status = ActionStatus::Adjustable});
    size += 0.5;
    TF_AXIOM(sized.Run(size) == ActionStatus::Adjustable);
    TF_AXIOM(sized.IsActive());
  };
  const auto released = [&] {
    TF_AXIOM(!sized.IsActive());
    const std::string text = sized.Text();
    const TfErrorMark mark;
    CheckFailure(fixture.actions.RunActiveAction(), mark,
                 "there is no active action");
    mark.Clear();
    TF_AXIOM(sized.Text() == text);
  };
  // Before the first run.
  released();
  fixture.actions.Release();

  // Undo and Redo, as actions and as methods.
  start();
  fixture.Undo();
  released();
  start();
  fixture.Redo();
  released();
  start();
  TF_AXIOM(fixture.actions.Undo() == ActionStatus::Done);
  released();
  start();
  TF_AXIOM(fixture.actions.Redo() == ActionStatus::Done);
  released();

  // An other action, also one that fails.
  start();
  TF_AXIOM(fixture.Add("/A") == ActionStatus::Done);
  released();
  start();
  const TfErrorMark mark;
  TF_AXIOM(fixture.Add("/B", ActionResult{.status = ActionStatus::Failed,
                                          .message = "the test fails"}) ==
           ActionStatus::Failed);
  released();
  // No action changes nothing: the active one stays.
  start();
  TF_AXIOM(fixture.actions.Run(nullptr) == ActionStatus::Failed);
  TF_AXIOM(sized.IsActive());
  mark.Clear();

  // An edit from outside of what it edited, which stays.
  start();
  const SdfLayerHandle root = fixture.stage->GetRootLayer();
  root->SetComment("outside");
  released();
  TF_AXIOM(root->GetComment() == "outside");
  // Also without a look at it before Execute().
  start();
  root->SetComment("outside");
  CheckFailure(fixture.actions.RunActiveAction(), mark,
               "there is no active action");
  mark.Clear();
  released();
  TF_AXIOM(root->GetComment() == "outside");
  // An edit of an other thing does not release it.
  start();
  fixture.stage->GetSessionLayer()->SetComment("other");
  TF_AXIOM(sized.IsActive());

  // In an Execute(), neither Release() nor an outside edit releases it, and
  // Execute(), Undo() and Redo() are refused. The outer action is not reported.
  sized.script.execute = [&](Context &, const ED_NS::ActionBase &action) {
    fixture.actions.Release();
    TF_AXIOM(sized.IsActive());
    TF_AXIOM(fixture.actions.RunActiveAction() == ActionStatus::Failed);
    TF_AXIOM(fixture.actions.Undo() == ActionStatus::Failed);
    TF_AXIOM(fixture.actions.Redo() == ActionStatus::Failed);
    sized.Edit(action);
    return ActionResult{.status = ActionStatus::Adjustable};
  };
  TF_AXIOM(sized.Execute(2.0) == ActionStatus::Adjustable);
  TF_AXIOM(sized.Shows(2.0) && sized.IsActive() && mark.IsClean());
}

// A missed edit, or a roll back that is not complete, releases the action.
void TestExecuteMissed() {
  const Fixture fixture;
  const Sized sized(fixture);
  const SdfLayerRefPtr other = SdfLayer::CreateAnonymous();
  TF_AXIOM(sized.Run() == ActionStatus::Adjustable);
  const std::string one = sized.Text();
  sized.script.execute = [&](Context &, const ED_NS::ActionBase &action) {
    sized.Edit(action);
    other->SetComment("missed");
    return ActionResult{.status = ActionStatus::Adjustable};
  };
  const TfErrorMark mark;
  CheckFailure(sized.Execute(2.0), mark, "an edit was not recorded");
  mark.Clear();
  TF_AXIOM(sized.Text() == one && other->GetComment() == "missed");
  TF_AXIOM(!sized.IsActive());
  fixture.Undo();
  TF_AXIOM(!fixture.Has("/S"));

  // Without an entry yet, as after NeedsInput, the changes stay with a warning,
  // as for a first Execute().
  sized.Returns(ActionResult{.status = ActionStatus::NeedsInput,
                             .message = "give a size"});
  TF_AXIOM(sized.Run() == ActionStatus::NeedsInput);
  mark.Clear();
  sized.script.execute = [&](Context &, const ED_NS::ActionBase &action) {
    sized.Edit(action);
    other->SetComment("missed again");
    return ActionResult{.status = ActionStatus::Adjustable};
  };
  TF_AXIOM(sized.Execute(3.0) == ActionStatus::Adjustable);
  TF_AXIOM(sized.Shows(3.0) && !sized.IsActive() && mark.IsClean());
  TF_AXIOM(!fixture.stack.CanUndo());

  // The layer is locked by the Execute() that fails.
  sized.Returns(ActionResult{.status = ActionStatus::Adjustable});
  TF_AXIOM(sized.Run() == ActionStatus::Adjustable);
  sized.script.execute = [&](Context &, const ED_NS::ActionBase &action) {
    sized.Edit(action);
    fixture.stage->GetRootLayer()->SetPermissionToEdit(false);
    return ActionResult{.status = ActionStatus::Failed,
                        .message = "the test fails"};
  };
  TF_AXIOM(sized.Execute(2.0) == ActionStatus::Failed);
  mark.Clear();
  TF_AXIOM(!sized.IsActive());
}

// The next Execute() follows one that removed a layer from the stage.
void TestExecuteRemovedLayer() {
  const Fixture fixture;
  const Sized sized(fixture);
  const SdfLayerHandle root = fixture.stage->GetRootLayer();
  const SdfLayerRefPtr sub = SdfLayer::CreateAnonymous();
  root->InsertSubLayerPath(sub->GetIdentifier());
  sized.script.execute = [&](Context &, const ED_NS::ActionBase &action) {
    sub->SetComment(std::to_string(action.Get<double>(Size())));
    if (root->GetNumSubLayerPaths() != 0) {
      root->RemoveSubLayerPath(0);
    }
    return ActionResult{.status = ActionStatus::Adjustable};
  };
  TF_AXIOM(sized.Run() == ActionStatus::Adjustable);
  TF_AXIOM(sized.Execute(2.0) == ActionStatus::Adjustable);
  TF_AXIOM(sub->GetComment() == std::to_string(2.0));
  fixture.Undo();
  TF_AXIOM(sub->GetComment().empty() && root->GetNumSubLayerPaths() == 1);
}

[[nodiscard]] std::string RootText(const Fixture &fixture) {
  std::string text;
  TF_AXIOM(fixture.stage->GetRootLayer()->ExportToString(&text));
  return text;
}

// An edit from outside removes the sublayer of the spheres: the diff is still
// right, so the action stays active, and fails.
void TestSpheresLeftLayer() {
  for (const char *name : {"AddSphereAction", "AddManySpheresAction"}) {
    const Fixture fixture;
    const SdfLayerHandle root = fixture.stage->GetRootLayer();
    const SdfLayerRefPtr sub = SdfLayer::CreateAnonymous();
    root->InsertSubLayerPath(sub->GetIdentifier());
    fixture.stage->SetEditTarget(sub);
    TF_AXIOM(fixture.actions.Run(Make(ActionType(name))) ==
             ActionStatus::Adjustable);
    root->RemoveSubLayerPath(0);
    fixture.stage->SetEditTarget(root);
    const TfErrorMark mark;
    CheckFailure(fixture.actions.RunActiveAction(), mark, "left the stage");
    mark.Clear();
    TF_AXIOM(fixture.actions.GetActive() != nullptr);
  }
}

// Several Execute() of the active action, each with one more value of `steps`,
// give the text of one Execute() of a new action with the same values.
void CheckSameAsNew(const TfType &type, const Values &first,
                    const std::vector<Values> &steps) {
  const Fixture fixture;
  // A name that is taken.
  fixture.Define("/Sphere2");
  const std::string before = RootText(fixture);
  TF_AXIOM(fixture.actions.Run(Make(type, first)) == ActionStatus::Adjustable);
  Values values = first;
  for (const Values &step : steps) {
    const auto *active = fixture.actions.GetActive();
    TF_AXIOM(active != nullptr);
    for (const auto &[name, value] : step) {
      TF_AXIOM(active->action->SetParameter(name, value));
      values.emplace_back(name, value);
    }
    TF_AXIOM(fixture.actions.RunActiveAction() == ActionStatus::Adjustable);
  }
  // The random values that the first Execute() drew.
  for (const ED_NS::Parameter &parameter :
       fixture.actions.GetActive()->action->GetParameters()) {
    values.insert(values.begin(), {parameter.GetName(), parameter.GetValue()});
  }
  const std::string after = RootText(fixture);
  TF_AXIOM(fixture.stack.GetSize() == 1);
  fixture.Undo();
  TF_AXIOM(RootText(fixture) == before);
  TF_AXIOM(fixture.actions.Run(Make(type, values)) == ActionStatus::Adjustable);
  TF_AXIOM(RootText(fixture) == after);
}

void TestSphereExecute() {
  const TfType add = ActionType("AddSphereAction");
  const auto &radius = ED_NS::SphereTokens->radius;
  CheckSameAsNew(add, {},
                 {{{radius, VtValue(3.0)}},
                  {{ED_NS::SphereTokens->position, VtValue(GfVec3d(1, 2, 3))}},
                  {{radius, VtValue(2.0)}}});

  // The sphere stays in its layer when the edit target changes.
  const Fixture fixture;
  TF_AXIOM(fixture.actions.Run(Make(add)) == ActionStatus::Adjustable);
  const SdfLayerHandle session = fixture.stage->GetSessionLayer();
  fixture.stage->SetEditTarget(session);
  TF_AXIOM(
      fixture.actions.GetActive()->action->SetParameter(radius, VtValue(3.0)));
  TF_AXIOM(fixture.actions.RunActiveAction() == ActionStatus::Adjustable);
  TF_AXIOM(!session->GetPrimAtPath(SdfPath("/Sphere1")));
  TF_AXIOM(fixture.stage->GetRootLayer()
               ->GetAttributeAtPath(SdfPath("/Sphere1.radius"))
               ->GetDefaultValue() == VtValue(3.0));
  TF_AXIOM(fixture.stage->GetEditTarget().GetLayer() == session);

  // An Execute() when that layer is locked.
  fixture.stage->GetRootLayer()->SetPermissionToEdit(false);
  const TfErrorMark mark;
  CheckFailure(fixture.actions.RunActiveAction(), mark, "cannot be edited");
  mark.Clear();

  // A stronger layer gives the position another type: Set() fails, and the
  // radius is rolled back.
  const Fixture typed;
  TF_AXIOM(typed.actions.Run(Make(add)) == ActionStatus::Adjustable);
  const SdfPrimSpecHandle over =
      SdfCreatePrimInLayer(typed.stage->GetSessionLayer(), SdfPath("/Sphere1"));
  TF_AXIOM(SdfAttributeSpec::New(over, "xformOp:translate",
                                 SdfValueTypeNames->Float3));
  const std::string kept = RootText(typed);
  TF_AXIOM(
      typed.actions.GetActive()->action->SetParameter(radius, VtValue(3.0)));
  CheckFailure(typed.actions.RunActiveAction(), mark, "cannot change /Sphere1");
  mark.Clear();
  TF_AXIOM(RootText(typed) == kept);

  // A second Execute() of one action keeps the position too.
  Context other;
  const auto again = Make(add);
  TF_AXIOM(again->Execute(other) == ActionStatus::Adjustable);
  const auto drawn = again->Get<GfVec3d>(ED_NS::SphereTokens->position);
  TF_AXIOM(again->Execute(other) == ActionStatus::Adjustable);
  TF_AXIOM(again->Get<GfVec3d>(ED_NS::SphereTokens->position) == drawn);

  // Without a value, the default counts.
  const Fixture unset;
  TF_AXIOM(unset.actions.Run(Make(add, {{radius, VtValue()}})) ==
           ActionStatus::Adjustable);
  TF_AXIOM(unset.actions.GetActive()->action->Get<double>(radius) == 0.5);
}

// A new number keeps the spheres that stay, and the random draw is one time.
void TestManySpheresExecute() {
  const TfType add = ActionType("AddManySpheresAction");
  const auto &number = ED_NS::SphereTokens->number;
  const auto &radius = ED_NS::SphereTokens->radius;
  const auto &seed = ED_NS::SphereTokens->seed;
  // Larger, smaller, none, and more again.
  CheckSameAsNew(add, {{number, VtValue(3)}},
                 {{{number, VtValue(6)}},
                  {{number, VtValue(2)}, {radius, VtValue(2.0)}},
                  {{seed, VtValue(7)}},
                  {{number, VtValue(0)}},
                  {{number, VtValue(4)}}});
  CheckSameAsNew(add, {{number, VtValue(8)}}, {{{number, VtValue(1)}}});

  const Fixture fixture;
  const auto position = [&](const char *path) {
    GfVec3d result(0.0);
    TF_AXIOM(fixture.stage->GetPrimAtPath(SdfPath(path))
                 .GetAttribute(TfToken("xformOp:translate"))
                 .Get(&result));
    return result;
  };
  const auto set = [&](const TfToken &name, int value) {
    TF_AXIOM(fixture.actions.GetActive()->action->SetParameter(name,
                                                               VtValue(value)));
    TF_AXIOM(fixture.actions.RunActiveAction() == ActionStatus::Adjustable);
  };
  // From none: the entry comes with the first sphere.
  TF_AXIOM(fixture.actions.Run(Make(add, {{number, VtValue(0)}})) ==
           ActionStatus::Adjustable);
  TF_AXIOM(fixture.stack.GetSize() == 0);
  set(number, 5);
  TF_AXIOM(fixture.stack.GetSize() == 1 && fixture.Has("/Sphere5") &&
           !fixture.Has("/Sphere6"));
  const GfVec3d first = position("/Sphere1");
  TF_AXIOM(first != position("/Sphere5"));
  set(seed, 1);
  const GfVec3d seeded = position("/Sphere1");
  set(seed, 2);
  TF_AXIOM(position("/Sphere1") != seeded);
  set(seed, 1);
  TF_AXIOM(position("/Sphere1") == seeded);
}

// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

// The UI asks an action if it can run, without the load of its plugin.
void TestSelect() {
  using ED_NS::SelectOperation;
  Fixture fixture;
  auto &selection = fixture.ctx.Get<ED_NS::SelectionState>();
  const SdfLayerHandle root = fixture.stage->GetRootLayer();
  const SdfPath first("/First");
  const SdfPath second("/Second");
  TF_AXIOM(fixture.stage->DefinePrim(first));
  TF_AXIOM(fixture.stage->DefinePrim(second));
  const auto text = [&] {
    std::string result;
    TF_AXIOM(root->ExportToString(&result));
    return result;
  };
  const std::string rootBefore = text();
  const TfType type =
      TfType::FindByName(ED_NS::ActionTypeTokens->select.GetString());
  const auto select = [&](const SdfPathVector &paths,
                          SelectOperation operation) {
    TF_AXIOM(fixture.actions.Run(
                 Make(type, {{ED_NS::SelectTokens->paths, VtValue(paths)},
                             {ED_NS::SelectTokens->operation,
                              VtValue(operation)}})) == ActionStatus::Done);
    // Never in the file of the user, and the edit target does not change.
    TF_AXIOM(text() == rootBefore);
    TF_AXIOM(fixture.stage->GetEditTarget().GetLayer() == root);
  };
  const auto selected = [&] { return selection.GetIncludedPathSet(); };

  // No button for it: without prims, it has nothing to do.
  TF_AXIOM(!ED_NS::CanExecute(fixture.ctx, type));
  TF_AXIOM(fixture.actions.Run(Make(type)) == ActionStatus::Done);
  // Nothing to clear: no edit, and no entry.
  select({first}, SelectOperation::Clear);
  select({first}, SelectOperation::Remove);
  TF_AXIOM(
      !fixture.stage->GetPrimAtPath(ED_NS::StageState::GetSelectionPrimPath()));
  TF_AXIOM(fixture.stack.GetSize() == 0);

  select({first}, SelectOperation::Replace);
  TF_AXIOM(selected() == SdfPathSet{first});
  select({second}, SelectOperation::Add);
  TF_AXIOM(selected() == (SdfPathSet{first, second}));
  select({first}, SelectOperation::Remove);
  TF_AXIOM(selected() == SdfPathSet{second});
  select({first, second, first}, SelectOperation::Replace);
  TF_AXIOM(selected() == (SdfPathSet{first, second}));
  select({second}, SelectOperation::Clear);
  TF_AXIOM(selected().empty());
  TF_AXIOM(fixture.stack.GetSize() == 5);

  // Without prims, nothing changes, but Clear needs none.
  select({first}, SelectOperation::Replace);
  TF_AXIOM(fixture.actions.Run(Make(type)) == ActionStatus::Done);
  TF_AXIOM(selected() == SdfPathSet{first});
  TF_AXIOM(fixture.stack.GetSize() == 6);
  TF_AXIOM(
      fixture.actions.Run(Make(type, {{ED_NS::SelectTokens->operation,
                                       VtValue(SelectOperation::Clear)}})) ==
      ActionStatus::Done);
  TF_AXIOM(selected().empty());
  TF_AXIOM(fixture.stack.GetSize() == 7);
  fixture.Undo();
  fixture.Undo();
  TF_AXIOM(selected().empty());

  // The selection that is there: the redo stays.
  fixture.Undo();
  TF_AXIOM(selected() == (SdfPathSet{first, second}));
  select({second, first}, SelectOperation::Replace);
  select({first}, SelectOperation::Add);
  TF_AXIOM(fixture.stack.CanRedo());
  fixture.Redo();
  TF_AXIOM(selected().empty());

  // Back to before the first selection: the prim of the selection goes too.
  while (fixture.stack.CanUndo()) {
    fixture.Undo();
  }
  TF_AXIOM(selected().empty());
  TF_AXIOM(
      !fixture.stage->GetPrimAtPath(ED_NS::StageState::GetSelectionPrimPath()));
  fixture.Redo();
  TF_AXIOM(selected() == SdfPathSet{first});

  // A selected prim that is removed is not included anymore.
  TF_AXIOM(fixture.stage->RemovePrim(first));
  TF_AXIOM(selected().empty());

  // A path that a relationship cannot hold.
  const TfErrorMark mark;
  CheckFailure(
      fixture.actions.Run(Make(type, {{ED_NS::SelectTokens->paths,
                                       VtValue(SdfPathVector{SdfPath()})}})),
      mark, "USD refused the paths to select");
  mark.Clear();

  // A locked session layer: a failure, not a crash.
  fixture.stage->GetSessionLayer()->SetPermissionToEdit(false);
  CheckFailure(
      fixture.actions.Run(Make(type, {{ED_NS::SelectTokens->paths,
                                       VtValue(SdfPathVector{second})}})),
      mark, "the session layer cannot be edited");
  mark.Clear();
}

void TestActivate() {
  using ED_NS::ActivateOperation;
  Fixture fixture;
  const SdfLayerHandle root = fixture.stage->GetRootLayer();
  const SdfPath parent("/Parent");
  const SdfPath child("/Parent/Child");
  const SdfPath other("/Other");
  // Without a spec at the edit target.
  {
    const UsdEditContext session(fixture.stage,
                                 fixture.stage->GetSessionLayer());
    TF_AXIOM(fixture.stage->DefinePrim(child));
    TF_AXIOM(fixture.stage->DefinePrim(other));
  }
  const auto text = [&] {
    std::string result;
    TF_AXIOM(root->ExportToString(&result));
    return result;
  };
  const std::string before = text();
  const auto active = [&](const SdfPath &path) {
    return fixture.stage->GetPrimAtPath(path).IsActive();
  };
  const TfType type =
      TfType::FindByName(ED_NS::ActionTypeTokens->activate.GetString());
  const auto run = [&](const SdfPathVector &paths,
                       ActivateOperation operation) {
    TF_AXIOM(fixture.actions.Run(
                 Make(type, {{ED_NS::ActivateTokens->paths, VtValue(paths)},
                             {ED_NS::ActivateTokens->operation,
                              VtValue(operation)}})) == ActionStatus::Done);
  };

  // Nothing is selected. Activating an active prim adds no entry.
  TF_AXIOM(!ED_NS::CanExecute(fixture.ctx, type));
  run({other}, ActivateOperation::Activate);
  TF_AXIOM(fixture.stack.GetSize() == 0);

  // The child before the parent, which removes it from the stage: one entry.
  run({parent, child, other, other, SdfPath("/Missing")},
      ActivateOperation::Deactivate);
  TF_AXIOM(!active(parent) && !active(other));
  TF_AXIOM(fixture.stack.GetSize() == 1);
  run({parent}, ActivateOperation::Activate);
  TF_AXIOM(active(parent) && !active(child));
  // Each prim of a mixed list changes.
  run({parent, other}, ActivateOperation::Toggle);
  TF_AXIOM(!active(parent) && active(other));
  for (int i = 0; i < 3; ++i) {
    fixture.Undo();
  }
  // No "active" value stays, and no spec.
  TF_AXIOM(text() == before);
  TF_AXIOM(active(child) && active(other));

  // A parent and its child: both come back, with Activate and with a second
  // Toggle.
  run({parent, child}, ActivateOperation::Deactivate);
  run({parent, child}, ActivateOperation::Activate);
  TF_AXIOM(active(parent) && active(child));
  run({parent, child}, ActivateOperation::Toggle);
  TF_AXIOM(!active(parent));
  run({parent, child}, ActivateOperation::Toggle);
  TF_AXIOM(active(parent) && active(child));
  // A child that only its inactive parent hides stays as it is.
  run({parent}, ActivateOperation::Deactivate);
  run({parent, child}, ActivateOperation::Toggle);
  TF_AXIOM(active(parent) && active(child));
  while (fixture.stack.CanUndo()) {
    fixture.Undo();
  }
  TF_AXIOM(text() == before);

  // By default, the selected prims, also the inactive ones.
  TF_AXIOM(fixture.actions.Run(Make(
               TfType::FindByName(ED_NS::ActionTypeTokens->select.GetString()),
               {{ED_NS::SelectTokens->paths,
                 VtValue(SdfPathVector{child, other})}})) ==
           ActionStatus::Done);
  TF_AXIOM(ED_NS::CanExecute(fixture.ctx, type));
  const Values toggle{
      {ED_NS::ActivateTokens->operation, VtValue(ActivateOperation::Toggle)}};
  TF_AXIOM(fixture.actions.Run(Make(type, toggle)) == ActionStatus::Done);
  TF_AXIOM(!active(child) && !active(other));
  TF_AXIOM(fixture.actions.Run(Make(type, toggle)) == ActionStatus::Done);
  TF_AXIOM(active(child) && active(other));

  // USD refuses to edit a prim in an instance: all is rolled back.
  const SdfPath source("/_Class");
  TF_AXIOM(fixture.stage->CreateClassPrim(source));
  TF_AXIOM(fixture.stage->DefinePrim(source.AppendChild(TfToken("Part"))));
  const UsdPrim off =
      fixture.stage->DefinePrim(source.AppendChild(TfToken("Off")));
  TF_AXIOM(off.SetActive(false));
  const UsdPrim instance = fixture.stage->DefinePrim(SdfPath("/Instance"));
  TF_AXIOM(instance.GetInherits().AddInherit(source));
  TF_AXIOM(instance.SetInstanceable(true));
  const TfErrorMark mark;
  run({other}, ActivateOperation::Activate);
  CheckFailure(
      fixture.actions.Run(Make(
          type, {{ED_NS::ActivateTokens->paths,
                  VtValue(SdfPathVector{SdfPath("/Instance/Part"), other})},
                 {ED_NS::ActivateTokens->operation,
                  VtValue(ActivateOperation::Deactivate)}})),
      mark, "cannot deactivate /Instance/Part");
  TF_AXIOM(active(other));
  mark.Clear();
  CheckFailure(fixture.actions.Run(Make(
                   type, {{ED_NS::ActivateTokens->paths,
                           VtValue(SdfPathVector{SdfPath("/Instance/Off")})}})),
               mark, "cannot activate /Instance/Off");
  mark.Clear();

  // A locked layer.
  root->SetPermissionToEdit(false);
  CheckFailure(fixture.actions.Run(
                   Make(type, {{ED_NS::ActivateTokens->operation,
                                VtValue(ActivateOperation::Deactivate)}})),
               mark, "the layer of the edit target cannot be edited");
  mark.Clear();
}

void TestCanExecute() {
  Fixture fixture;
  Context &ctx = fixture.ctx;
  const TfType undo = ActionType("UndoAction");
  const TfType redo = ActionType("RedoAction");
  TF_AXIOM(!ED_NS::CanExecute(ctx, undo) && !ED_NS::CanExecute(ctx, redo));
  TF_AXIOM(fixture.Add("/A") == ActionStatus::Done);
  TF_AXIOM(ED_NS::CanExecute(ctx, undo) && !ED_NS::CanExecute(ctx, redo));
  fixture.Undo();
  TF_AXIOM(!ED_NS::CanExecute(ctx, undo) && ED_NS::CanExecute(ctx, redo));
  TF_AXIOM(ED_NS::CanExecute(ctx, TfType::Find<TestAction>()));

  // A plugin whose library does not exist: a load would be an error.
  const std::string dir = ArchMakeTmpSubdir(ArchGetTmpDir(), "testRun");
  TF_AXIOM(!dir.empty());
  std::ofstream(dir + "/plugInfo.json")
      << R"({"Plugins": [{"Type": "library", "Name": "missing",
             "Root": ".", "LibraryPath": "missing.so",
             "Info": {"Types": {"MissingAction":
                                {"bases": ["ed::ActionBase"]}}}}]})";
  TF_AXIOM(!PlugRegistry::GetInstance().RegisterPlugins(dir).empty());
  const TfErrorMark mark;
  TF_AXIOM(ED_NS::CanExecute(ctx, TfType::FindByName("MissingAction")));
  TF_AXIOM(mark.IsClean());
  TfRmTree(dir);
}

// New Stage needs input before it loses changes, and makes a new context.
void TestNewStage() {
  auto &manager = ED_NS::ContextManager::GetInstance();
  const TfType type = TfType::FindByName("ed::NewStageAction");
  Context &ctx = manager.GetCurrentContext();
  auto &actions = ctx.Get<ED_NS::ActionState>();
  const auto stage = ED_NS::GetValidStage(ctx);
  const auto next = [&] {
    manager.UpdateCurrentContextIfNeeded();
    return manager.GetCurrentContext().GetId();
  };
  const auto first = ctx.GetId();

  // A selection is not a change to save.
  TF_AXIOM(actions.Run(Make(
               TfType::FindByName(ED_NS::ActionTypeTokens->select.GetString()),
               {{ED_NS::SelectTokens->paths,
                 VtValue(SdfPathVector{SdfPath("/Prim")})}})) ==
           ActionStatus::Done);
  TF_AXIOM(ED_NS::StageState::GetUnsavedLayers(stage).empty());

  TF_AXIOM(stage->DefinePrim(SdfPath("/Prim")));
  const ActionResult needs = actions.Run(Make(type));
  TF_AXIOM(needs == ActionStatus::NeedsInput);
  TF_AXIOM(needs.message.find("unsaved changes") != std::string::npos);
  TF_AXIOM(next() == first);
  // A box that is not checked does not discard.
  TF_AXIOM(actions.GetActive()->action->SetParameter(
      ED_NS::StageTokens->discard, VtValue(false)));
  TF_AXIOM(actions.RunActiveAction() == ActionStatus::NeedsInput);
  TF_AXIOM(next() == first);
  TF_AXIOM(stage->GetPrimAtPath(SdfPath("/Prim")));
  TF_AXIOM(actions.GetCommandStack().CanUndo());

  TF_AXIOM(actions.GetActive()->action->SetParameter(
      ED_NS::StageTokens->discard, VtValue(true)));
  TF_AXIOM(actions.RunActiveAction() == ActionStatus::Done);
  TF_AXIOM(actions.GetActive() == nullptr);
  // Not before the end of the iteration of the main loop.
  TF_AXIOM(manager.GetCurrentContext().GetId() == first);
  TF_AXIOM(next() != first);
  // The old context, and its stage, are gone.
  TF_AXIOM(!stage);

  Context &fresh = manager.GetCurrentContext();
  auto &newActions = fresh.Get<ED_NS::ActionState>();
  TF_AXIOM(!ED_NS::GetValidStage(fresh)->GetPrimAtPath(SdfPath("/Prim")));
  TF_AXIOM(!newActions.GetCommandStack().CanUndo());
  TF_AXIOM(newActions.Undo() == ActionStatus::Done);
  // No change to lose: done at once.
  const auto freshId = fresh.GetId();
  TF_AXIOM(newActions.Run(Make(type)) == ActionStatus::Done);
  TF_AXIOM(next() != freshId);
}

// Save Stage: the first save gives a file to the layer, the next ones use it.
void TestSaveStage() {
  Fixture fixture;
  const TfType type = TfType::FindByName("ed::SaveStageAction");
  const std::string dir = ArchMakeTmpSubdir(ArchGetTmpDir(), "testRun");
  TF_AXIOM(!dir.empty());
  const std::string file = dir + "/stage.usda";
  const SdfLayerHandle root = fixture.stage->GetRootLayer();
  const std::string anonymous = root->GetIdentifier();
  const auto save = [&](const std::string &path) {
    return fixture.actions.Run(
        Make(type, {{ED_NS::StageTokens->path, VtValue(path)}}));
  };
  const auto text = [&] {
    std::string result;
    TF_AXIOM(root->ExportToString(&result));
    return result;
  };
  const auto add = [&] {
    TF_AXIOM(fixture.actions.Run(Make(ActionType("AddSphereAction"))) ==
             ActionStatus::Adjustable);
  };
  add();
  add();
  fixture.Undo();
  TF_AXIOM(fixture.actions.Run(Make(
               TfType::FindByName(ED_NS::ActionTypeTokens->select.GetString()),
               {{ED_NS::SelectTokens->paths,
                 VtValue(SdfPathVector{SdfPath("/Sphere1")})}})) ==
           ActionStatus::Done);
  fixture.Undo();

  // Each failure leaves the layer in memory, with its content and its changes.
  TF_AXIOM(TfMakeDir(dir + "/folder.usda"));
  TF_AXIOM(TfMakeDir(dir + "/locked"));
  TF_AXIOM(ArchChmod((dir + "/locked").c_str(), 0500) == 0);
  const SdfLayerRefPtr open = SdfLayer::CreateNew(dir + "/open.usda");
  const std::string before = text();
  for (const auto &[path, reason] :
       std::initializer_list<std::pair<std::string, std::string>>{
           {dir + "/stage.txt", "must end with .usda"},
           {dir + "/stage.usdc", "must end with .usda"},
           {dir + "/missing/stage.usda", "there is no such folder"},
           {dir + "/folder.usda", "cannot write"},
           {dir + "/locked/stage.usda", "cannot write"},
           {dir + "/open.usda", "a layer of this file is open"},
           {"anon:0x1:stage.usda", "this is not the name of a file"},
           {dir + "/stage.usda:SDF_FORMAT_ARGS:a=b",
            "this is not the name of a file"}}) {
    const TfErrorMark mark;
    CheckFailure(save(path), mark, reason);
    mark.Clear();
    TF_AXIOM(root->GetIdentifier() == anonymous);
    TF_AXIOM(text() == before);
    TF_AXIOM(root->IsDirty());
  }
  TF_AXIOM(!TfPathExists(file) && !TfPathExists(dir + "/missing"));

  // Without a path, nothing is written: it needs one.
  for (const Values &unset :
       {Values{}, Values{{ED_NS::StageTokens->path, VtValue(std::string())}}}) {
    TF_AXIOM(fixture.actions.Run(Make(type, unset)) ==
             ActionStatus::NeedsInput);
    TF_AXIOM(root->IsAnonymous() && text() == before);
  }

  // The first save. No entry, and the redo stays.
  const auto commands = fixture.stack.GetSize();
  TF_AXIOM(save(file) == ActionStatus::Done);
  TF_AXIOM(root->GetIdentifier() == file);
  TF_AXIOM(fixture.stage->GetRootLayer() == root);
  TF_AXIOM(!root->IsDirty());
  TF_AXIOM(fixture.actions.GetActive() == nullptr);
  TF_AXIOM(fixture.stack.GetSize() == commands);
  TF_AXIOM(fixture.stack.CanRedo());
  std::string written;
  TF_AXIOM(SdfLayer::OpenAsAnonymous(file)->ExportToString(&written));
  TF_AXIOM(written.find("Sphere1") != std::string::npos);
  TF_AXIOM(written.find("Selection") == std::string::npos);

  // Undo and redo still work, and the layer is then dirty.
  fixture.Redo();
  fixture.Undo();
  fixture.Undo();
  TF_AXIOM(root->IsDirty());
  TF_AXIOM(!fixture.stage->GetPrimAtPath(SdfPath("/Sphere1")));

  // The next save needs no path. An other one is not "Save as".
  TF_AXIOM(fixture.actions.Run(Make(type)) == ActionStatus::Done);
  TF_AXIOM(!root->IsDirty());
  TF_AXIOM(SdfLayer::OpenAsAnonymous(file)->ExportToString(&written));
  TF_AXIOM(written.find("Sphere1") == std::string::npos);
  {
    const TfErrorMark mark;
    CheckFailure(save(dir + "/other.usda"), mark, "the stage is saved to");
    mark.Clear();
  }
  add();
  root->SetPermissionToSave(false);
  {
    const TfErrorMark mark;
    CheckFailure(fixture.actions.Run(Make(type)), mark, "cannot save");
    mark.Clear();
  }
  root->SetPermissionToSave(true);

  // The other layers with changes too.
  root->InsertSubLayerPath(open->GetIdentifier());
  SdfCreatePrimInLayer(open, SdfPath("/InSublayer"));
  TF_AXIOM(fixture.actions.Run(Make(type)) == ActionStatus::Done);
  TF_AXIOM(!open->IsDirty());
  TF_AXIOM(SdfLayer::OpenAsAnonymous(open->GetIdentifier())
               ->GetPrimAtPath(SdfPath("/InSublayer")));

  // A sublayer in memory has no file: the save fails, but the layers with a
  // file are saved.
  const SdfLayerRefPtr memory = SdfLayer::CreateAnonymous();
  root->InsertSubLayerPath(memory->GetIdentifier());
  SdfCreatePrimInLayer(memory, SdfPath("/InMemory"));
  SdfCreatePrimInLayer(open, SdfPath("/InSublayer2"));
  {
    const TfErrorMark mark;
    CheckFailure(fixture.actions.Run(Make(type)), mark,
                 "these layers are not saved: anon:");
    mark.Clear();
  }
  TF_AXIOM(!root->IsDirty() && !open->IsDirty());
  TF_AXIOM(memory->GetPrimAtPath(SdfPath("/InMemory")));
  TF_AXIOM(ED_NS::StageState::GetUnsavedLayers(fixture.stage) ==
           SdfLayerHandleVector{memory});

  // The first save of a new stage: the identifier that its layer gets.
  const auto saveNew = [&](const std::string &path) {
    const Fixture other;
    TF_AXIOM(other.actions.Run(
                 Make(type, {{ED_NS::StageTokens->path, VtValue(path)}})) ==
             ActionStatus::Done);
    return other.stage->GetRootLayer()->GetIdentifier();
  };
  const std::string real = std::filesystem::canonical(dir).string();
  const auto write = [](const std::string &path) {
    std::ofstream(path) << "#usda 1.0\n(\n doc = \"mine\"\n)\n";
  };
  const auto doc = [](const std::string &path) {
    return SdfLayer::OpenAsAnonymous(path)->GetDocumentation();
  };

  // "link/.." is the folder above the target of the link: only this file is
  // written, and it is the one of the layer.
  TF_AXIOM(TfMakeDir(dir + "/proj") && TfMakeDir(dir + "/ext") &&
           TfMakeDir(dir + "/ext/deep"));
  TF_AXIOM(TfSymlink(dir + "/ext/deep", dir + "/proj/link"));
  write(dir + "/proj/x.usda");
  write(dir + "/ext/x.usda");
  TF_AXIOM(saveNew(dir + "/proj/link/../x.usda") == real + "/ext/x.usda");
  TF_AXIOM(doc(dir + "/ext/x.usda").empty());
  TF_AXIOM(doc(dir + "/proj/x.usda") == "mine");

  // A relative path, a link to a file, and a broken link.
  const auto cwd = std::filesystem::current_path();
  std::filesystem::current_path(dir);
  TF_AXIOM(saveNew("relative.usda") == real + "/relative.usda");
  std::filesystem::current_path(cwd);
  write(dir + "/target.usda");
  TF_AXIOM(TfSymlink(dir + "/target.usda", dir + "/file.usda"));
  TF_AXIOM(saveNew(dir + "/file.usda") == real + "/file.usda");
  TF_AXIOM(doc(dir + "/file.usda").empty());
  TF_AXIOM(TfSymlink(dir + "/nowhere.usda", dir + "/broken.usda"));
  TF_AXIOM(saveNew(dir + "/broken.usda") == real + "/broken.usda");
  TF_AXIOM(doc(dir + "/broken.usda").empty());

  // After a partial failure, the layer has its file: the same relative path,
  // or one through a link, is still its file.
  TF_AXIOM(TfSymlink(dir + "/ext", dir + "/to_ext"));
  for (const std::string &path :
       {std::string("again.usda"), dir + "/to_ext/linked.usda"}) {
    const Fixture other;
    other.stage->GetRootLayer()->InsertSubLayerPath(memory->GetIdentifier());
    std::filesystem::current_path(dir);
    const TfErrorMark mark;
    TF_AXIOM(other.actions.Run(Make(type)) == ActionStatus::NeedsInput);
    TF_AXIOM(other.actions.GetActive()->action->SetParameter(
        ED_NS::StageTokens->path, VtValue(path)));
    CheckFailure(other.actions.RunActiveAction(), mark,
                 "these layers are not saved");
    mark.Clear();
    CheckFailure(other.actions.RunActiveAction(), mark,
                 "these layers are not saved");
    mark.Clear();
    std::filesystem::current_path(cwd);
  }

  TF_AXIOM(ArchChmod((dir + "/locked").c_str(), 0700) == 0);
  TfRmTree(dir);
}

// A click asks an action of a plugin that is not loaded whether it can run.
void TestLazyPlugin() {
  Fixture fixture;
  TF_AXIOM(
      !PlugRegistry::GetInstance().RegisterPlugins(ED_LAZY_PLUGINFO).empty());
  const TfType type = TfType::FindByName("LazyAction");
  // The UI draws its button enabled: it does not load the plugin for that.
  TF_AXIOM(ED_NS::CanExecute(fixture.ctx, type));
  TF_AXIOM(!ED_NS::ActionRegistry::CanExecute(fixture.ctx, type));
  TF_AXIOM(!ED_NS::CanExecute(fixture.ctx, type));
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
  TestCylinders();
  TestManySpheres();
  TestLockedLayer();
  TestMutedLayer();
  TestStatuses();
  TestExecute();
  TestExecuteEmpty();
  TestRelease();
  TestExecuteMissed();
  TestExecuteRemovedLayer();
  TestSphereExecute();
  TestSpheresLeftLayer();
  TestManySpheresExecute();
  TestCanExecute();
  TestLazyPlugin();
  TestNewStage();
  TestSaveStage();
  TestSelect();
  TestActivate();
  TF_AXIOM(mark.IsClean());
}
