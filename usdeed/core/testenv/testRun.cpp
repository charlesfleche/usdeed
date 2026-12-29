// Running the actions: their results, the entries of the undo stack, and Undo
// and Redo.

// cppcheck does not see that a run or an update changes what a reference gives:
// it takes the checks of the values from before for always true. Nor does it
// see that TF_AXIOM stops the test on a null pointer.
// cppcheck-suppress-file knownConditionTrueFalse
// cppcheck-suppress-file knownArgument
// cppcheck-suppress-file nullPointerRedundantCheck

#include "usdeed/core/action/activate.h"
#include "usdeed/core/action/select.h"
#include "usdeed/core/action/sphere.h"
#include "usdeed/core/action/stage.h"
#include "usdeed/core/context/action.h"
#include "usdeed/core/context/dialog.h"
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
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <optional>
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
  ActionResult Execute(Context &ctx,
                       const ED_NS::Parameters & /*params*/) override {
    // A copy: the edit can set the one of an inner action.
    return std::exchange(Next(), {})(ctx);
  }
};

REGISTER_ACTION(TestAction)

// The numbers are the values of the tests.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

namespace {

// What the runs of ParameterAction do, and what they got.
struct Script final {
  std::function<void(ED_NS::Parameters &)> prepare = [](ED_NS::Parameters &) {};
  std::function<ActionResult(Context &, const ED_NS::Parameters &)> execute =
      [](Context &, const ED_NS::Parameters &) {
        return ActionResult::Success();
      };
  // Of the text parameter: no text can be within them.
  ED_NS::Limits nameLimits;
  // No result by default: a new Execute().
  std::function<std::optional<ActionResult>(Context &,
                                            const ED_NS::Parameters &)>
      update = [](Context &, const ED_NS::Parameters &) {
        return std::optional<ActionResult>();
      };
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

  [[nodiscard]] std::optional<ActionResult>
  Update(Context &ctx, const ED_NS::Parameters &params) const override {
    return TheScript().update(ctx, params);
  }
};

REGISTER_ACTION(ParameterAction)

// Its only parameter has a type without a widget.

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
    return actions.Run(TfType::Find<TestAction>());
  }

  void Undo() const {
    // As in Run().
    // cppcheck-suppress danglingTempReference
    TF_AXIOM(actions.Run(ActionType("UndoAction")) == ActionStatus::Success);
  }

  void Redo() const {
    // As in Run().
    // cppcheck-suppress danglingTempReference
    TF_AXIOM(actions.Run(ActionType("RedoAction")) == ActionStatus::Success);
  }

  void Define(const char *path) const {
    TF_AXIOM(stage->DefinePrim(SdfPath(path)));
  }

  [[nodiscard]] bool Has(const char *path) const {
    return static_cast<bool>(stage->GetPrimAtPath(SdfPath(path)));
  }

  // An action that defines `path`, then returns `result`.
  ActionResult Add(const char *path,
                   const ActionResult &result = ActionResult::Success()) const {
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
  TF_AXIOM(fixture.actions.Undo() == ActionStatus::Success);
  TF_AXIOM(fixture.actions.Redo() == ActionStatus::Success);
  fixture.Undo();
  fixture.Redo();

  TF_AXIOM(fixture.Add("/A") == ActionStatus::Success);
  TF_AXIOM(fixture.stack.GetCommands().size() == 1);
  TF_AXIOM(fixture.stack.GetCurrentCommand().GetText() == "TestAction");
  fixture.Undo();
  TF_AXIOM(!fixture.Has("/A"));
  // The Undo action adds no entry.
  TF_AXIOM(fixture.stack.GetCommands().size() == 1 && fixture.stack.CanRedo());

  // Without edits: no entry, and Redo stays possible.
  TF_AXIOM(fixture.Run([](Context &) { return ActionResult::Success(); }) ==
           ActionStatus::Success);
  TF_AXIOM(fixture.stack.GetCommands().size() == 1);
  TF_AXIOM(fixture.stack.CanRedo());
  fixture.Redo();
  TF_AXIOM(fixture.Has("/A"));

  const TfErrorMark mark;
  TF_AXIOM(fixture.Add("/Cancelled", ActionResult::Cancelled()) ==
           ActionStatus::Cancelled);
  TF_AXIOM(!fixture.Has("/Cancelled") && mark.IsClean());
  CheckFailure(fixture.Add("/Failed", ActionResult::Failed("the test fails")),
               mark, "the test fails");
  TF_AXIOM(!fixture.Has("/Failed"));
  mark.Clear();
  TF_AXIOM(fixture.stack.GetCommands().size() == 1);
}

void TestNested() {
  const Fixture fixture;
  const TfErrorMark mark;
  // An inner action, then an outer edit: one entry. A failed inner action keeps
  // its edits when the outer one succeeds.
  TF_AXIOM(fixture.Run([&](Context &) {
    TF_AXIOM(fixture.Add("/Inner") == ActionStatus::Success);
    TF_AXIOM(fixture.Add("/Failed", ActionResult::Failed("the test fails")) ==
             ActionStatus::Failed);
    fixture.Define("/Outer");
    return ActionResult::Success();
  }) == ActionStatus::Success);
  TF_AXIOM(fixture.Has("/Inner") && fixture.Has("/Failed") &&
           fixture.Has("/Outer"));
  TF_AXIOM(fixture.stack.GetCommands().size() == 1);
  fixture.Undo();
  TF_AXIOM(!fixture.Has("/Inner") && !fixture.Has("/Failed") &&
           !fixture.Has("/Outer"));

  // The outer action fails: all is rolled back. The inner one reports nothing.
  mark.Clear();
  CheckFailure(fixture.Run([&](Context &) {
    return fixture.Add("/A", ActionResult::Failed("the test fails"));
  }),
               mark, "the test fails");
  TF_AXIOM(!fixture.Has("/A"));
  mark.Clear();

  // Undo and Redo in an action are refused, and the record stays correct.
  TF_AXIOM(fixture.Add("/Before") == ActionStatus::Success);
  TF_AXIOM(fixture.Run([&](Context &) {
    fixture.Define("/First");
    TF_AXIOM(fixture.actions.Run(ActionType("UndoAction")) ==
             ActionStatus::Failed);
    TF_AXIOM(fixture.actions.Run(ActionType("RedoAction")) ==
             ActionStatus::Failed);
    TF_AXIOM(fixture.Has("/Before"));
    fixture.Define("/Second");
    return ActionResult::Success();
  }) == ActionStatus::Success);
  TF_AXIOM(mark.IsClean());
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
    return ActionResult::Success();
  };
  TF_AXIOM(fixture.Add("/A") == ActionStatus::Success);
  TF_AXIOM(fixture.Add("/B") == ActionStatus::Success);

  // No edit of its own: no entry, and Redo stays possible.
  TF_AXIOM(fixture.Run(undo) == ActionStatus::Success);
  TF_AXIOM(!fixture.Has("/B") && fixture.stack.CanRedo());
  TF_AXIOM(fixture.stack.GetCommands().size() == 2);

  // Edits after them are recorded, and only these.
  TF_AXIOM(fixture.Run([&](Context &) {
    fixture.Redo();
    fixture.Undo();
    TF_AXIOM(fixture.actions.Redo() == ActionStatus::Success);
    TF_AXIOM(fixture.actions.Undo() == ActionStatus::Success);
    fixture.Define("/C");
    return ActionResult::Success();
  }) == ActionStatus::Success);
  TF_AXIOM(fixture.Has("/A") && !fixture.Has("/B") && fixture.Has("/C"));
  TF_AXIOM(fixture.stack.GetCommands().size() == 2 && !fixture.stack.CanRedo());
  fixture.Undo();
  TF_AXIOM(fixture.Has("/A") && !fixture.Has("/C"));
  fixture.Redo();
  TF_AXIOM(!fixture.Has("/B") && fixture.Has("/C"));

  // In an inner action, then an outer edit.
  TF_AXIOM(fixture.Run([&](Context &) {
    TF_AXIOM(fixture.Run(undo) == ActionStatus::Success);
    fixture.Define("/D");
    return ActionResult::Success();
  }) == ActionStatus::Success);
  TF_AXIOM(!fixture.Has("/C") && fixture.Has("/D"));
  fixture.Undo();
  TF_AXIOM(fixture.Has("/A") && !fixture.Has("/C") && !fixture.Has("/D"));

  // The step stays when the run is rolled back.
  fixture.Redo();
  TF_AXIOM(fixture.Run([&](Context &) {
    fixture.Undo();
    fixture.Define("/Cancelled");
    return ActionResult::Cancelled();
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
    return ActionResult::Success();
  }) == ActionStatus::Success);
  TF_AXIOM(mark.IsClean());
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
      return ActionResult::Success();
    });
  };

  // The layer left the stage: the undo edits it, and it joins again.
  TF_AXIOM(fixture.Run([&](Context &) {
    sub->SetComment("sub");
    root->RemoveSubLayerPath(0);
    return ActionResult::Success();
  }) == ActionStatus::Success);
  TF_AXIOM(undoThenDefine("/A") == ActionStatus::Success);
  TF_AXIOM(sub->GetComment().empty() && root->GetNumSubLayerPaths() == 1);
  TF_AXIOM(fixture.stack.GetCommands().size() == 1 && fixture.stack.CanUndo());

  // The undo removes a layer, which is then destroyed.
  SdfLayerHandle added;
  TF_AXIOM(fixture.Run([&](Context &) {
    const SdfLayerRefPtr layer = SdfLayer::CreateAnonymous();
    added = layer;
    root->InsertSubLayerPath(layer->GetIdentifier());
    return ActionResult::Success();
  }) == ActionStatus::Success);
  TF_AXIOM(added);
  TF_AXIOM(undoThenDefine("/B") == ActionStatus::Success);
  TF_AXIOM(!added && fixture.Has("/B"));
  TF_AXIOM(fixture.stack.GetCommands().size() == 2 && fixture.stack.CanUndo());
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

  TF_AXIOM(edit("/A", ActionResult::Success()) == ActionStatus::Success);
  TF_AXIOM(fixture.Has("/A") && other->GetComment() == "/A");
  TF_AXIOM(!fixture.stack.CanUndo());

  // The recorded edits are rolled back, the others stay.
  TF_AXIOM(edit("/B", ActionResult::Cancelled()) == ActionStatus::Cancelled);
  TF_AXIOM(!fixture.Has("/B") && other->GetComment() == "/B");

  // A layer that cannot be edited any more cannot be rolled back.
  const SdfLayerHandle root = fixture.stage->GetRootLayer();
  TF_AXIOM(fixture.Run([&](Context &) {
    fixture.Define("/C");
    root->SetPermissionToEdit(false);
    return ActionResult::Cancelled();
  }) == ActionStatus::Cancelled);
  TF_AXIOM(fixture.Has("/C"));
}

void TestObsolete() {
  const Fixture fixture;
  TF_AXIOM(fixture.Add("/A") == ActionStatus::Success);
  TF_AXIOM(fixture.Add("/B") == ActionStatus::Success);
  // An edit outside of an action: the undo of "/B" would be partial.
  fixture.Define("/Other");
  fixture.Undo();
  TF_AXIOM(fixture.Has("/B"));
  TF_AXIOM(fixture.stack.GetCommands().size() == 1 && !fixture.stack.CanRedo());

  const Fixture second;
  TF_AXIOM(second.Add("/A") == ActionStatus::Success);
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
  TF_AXIOM(fixture.actions.Run(add) == ActionStatus::Success);
  TF_AXIOM(fixture.Has("/Sphere2"));
  // The undo frees the name.
  fixture.Undo();
  TF_AXIOM(fixture.actions.Run(add) == ActionStatus::Success);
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
  CheckFailure(fixture.actions.Run(add), mark, "cannot define /Sphere");
  mark.Clear();
  TF_AXIOM(!fixture.Has("/Sphere3"));
  CheckFailure(fixture.actions.Run(ActionType("AddManySpheresAction")), mark,
               "cannot hold new root prims");
  mark.Clear();
  TF_AXIOM(!fixture.Has("/Sphere3"));
}

// Both actions fail when the layer of the edit target cannot be edited.
void TestLockedLayer() {
  const Fixture fixture;
  fixture.stage->GetRootLayer()->SetPermissionToEdit(false);
  for (const auto &[name, reason] :
       {std::pair("AddSphereAction", "cannot define /Sphere1"),
        std::pair("AddManySpheresAction", "cannot be edited")}) {
    const TfErrorMark mark;
    CheckFailure(fixture.actions.Run(ActionType(name)), mark, reason);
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
           ActionStatus::Success);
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
           ActionStatus::Success);
  TF_AXIOM(size() == 1.0 && script.got.Get<std::string>(Name()) == "a" &&
           script.got.Get<std::string>(Path()) == "/A");

  // Prepare() sets over the defaults, and the caller over Prepare(). A soft
  // limit does not stop a value.
  script.prepare = [](ED_NS::Parameters &params) {
    params.Set(Size(), VtValue(3.0));
    params.Set(Path(), VtValue(std::string("/Prepared")));
  };
  TF_AXIOM(run({}) == ActionStatus::Success);
  TF_AXIOM(size() == 3.0 && script.got.Get<std::string>(Path()) == "/Prepared");
  TF_AXIOM(run({{Size(), VtValue(10.0)}}) == ActionStatus::Success);
  TF_AXIOM(size() == 10.0);
  TF_AXIOM(run({{Size(), VtValue(0.0)}}) == ActionStatus::Success);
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
    TF_AXIOM(run(wrong) == ActionStatus::Failed);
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
    TF_AXIOM(run({}) == ActionStatus::Failed);
    TF_AXIOM(!mark.IsClean());
    mark.Clear();
  }
  TF_AXIOM(script.executed == executed);

  // A required value that no one gives: Prepare() runs, but not Execute().
  script.prepare = [](ED_NS::Parameters &) {};
  const TfErrorMark mark;
  TF_AXIOM(run({}) == ActionStatus::Failed);
  TF_AXIOM(!mark.IsClean());
  mark.Clear();
  TF_AXIOM(script.executed == executed);
}

// How an update is done.
enum class Way : std::uint8_t { InPlace, ExecuteAgain };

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
    script.prepare = [](ED_NS::Parameters &params) {
      params.Set(Path(), VtValue(std::string("/S")));
    };
    script.execute = [this](Context &, const ED_NS::Parameters &params) {
      return Edit(params);
    };
  }

  ActionResult Edit(const ED_NS::Parameters &params) const {
    const double size = params.Get<double>(Size());
    if (size > 0) {
      fixture.stage->GetRootLayer()->SetComment(std::to_string(size));
      fixture.Define("/S");
    }
    return ActionResult::Success();
  }

  // Update() edits in place when the size stays more than zero.
  void InPlace(ActionResult result = ActionResult::Success()) const {
    script.update = [this, result](Context &, const ED_NS::Parameters &params) {
      TF_AXIOM(Edit(params) == ActionStatus::Success);
      return std::optional(result);
    };
  }

  [[nodiscard]] ActionResult Run(double size = 1.0) const {
    return fixture.actions.Run(TfType::Find<ParameterAction>(),
                               {{Size(), VtValue(size)}});
  }

  [[nodiscard]] ActionResult Update(double size) const {
    return fixture.actions.Update({{Size(), VtValue(size)}});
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

  [[nodiscard]] size_t Entries() const {
    return fixture.stack.GetCommands().size();
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes,cppcoreguidelines-avoid-const-or-ref-data-members)

void TestUpdate(Way way) {
  const bool inPlace = way == Way::InPlace;
  const Fixture fixture;
  const Sized sized(fixture);
  if (inPlace) {
    sized.InPlace();
  }
  const std::string before = sized.Text();
  TF_AXIOM(sized.Run() == ActionStatus::Success);
  TF_AXIOM(sized.Update(2.0) == ActionStatus::Success);
  TF_AXIOM(sized.Update(3.0) == ActionStatus::Success);
  TF_AXIOM(sized.Shows(3.0) && sized.Entries() == 1);
  TF_AXIOM(sized.script.prepared == 1);
  TF_AXIOM(sized.script.executed == (inPlace ? 1 : 3));
  // The values of the run stay.
  TF_AXIOM(fixture.actions.Update({}) == ActionStatus::Success);
  TF_AXIOM(sized.Shows(3.0));

  // A failure and a cancel restore the result and the values.
  const std::string three = sized.Text();
  for (const auto &result :
       {ActionResult::Failed("the test fails"), ActionResult::Cancelled()}) {
    if (inPlace) {
      sized.InPlace(result);
    } else {
      sized.script.execute = [&](Context &, const ED_NS::Parameters &params) {
        TF_AXIOM(sized.Edit(params) == ActionStatus::Success);
        fixture.Define("/Partial");
        return result;
      };
    }
    const TfErrorMark mark;
    TF_AXIOM(sized.Update(4.0) == result.status);
    TF_AXIOM(mark.IsClean() == (result == ActionStatus::Cancelled));
    mark.Clear();
    TF_AXIOM(sized.Text() == three && sized.Entries() == 1);
  }

  fixture.Undo();
  TF_AXIOM(sized.Text() == before);
  fixture.Redo();
  TF_AXIOM(sized.Text() == three);
}

// The entry comes with the first edit, and stays when the edits are gone.
void TestUpdateEmpty(Way way) {
  const bool inPlace = way == Way::InPlace;
  const Fixture fixture;
  const Sized sized(fixture);
  const std::string before = sized.Text();
  TF_AXIOM(fixture.Add("/A") == ActionStatus::Success);
  fixture.Undo();
  if (inPlace) {
    sized.InPlace();
  }
  TF_AXIOM(sized.Run(0.0) == ActionStatus::Success);
  TF_AXIOM(sized.Update(0.0) == ActionStatus::Success);
  // No edit yet: Redo is still possible.
  TF_AXIOM(fixture.stack.CanRedo() && !fixture.stack.CanUndo());
  TF_AXIOM(sized.Update(1.0) == ActionStatus::Success);
  TF_AXIOM(sized.Shows(1.0) && sized.Entries() == 1 &&
           !fixture.stack.CanRedo());

  // Back to the start. An in-place update edits the same things, so the test
  // removes them.
  if (inPlace) {
    sized.script.update = [&](Context &, const ED_NS::Parameters &) {
      TF_AXIOM(
          fixture.stage->GetPseudoRoot().ClearMetadata(SdfFieldKeys->Comment));
      TF_AXIOM(fixture.stage->RemovePrim(SdfPath("/S")));
      return std::optional(ActionResult::Success());
    };
  }
  TF_AXIOM(sized.Update(0.0) == ActionStatus::Success);
  TF_AXIOM(sized.Text() == before && sized.Entries() == 1);
  if (inPlace) {
    sized.InPlace();
  }
  TF_AXIOM(sized.Update(2.0) == ActionStatus::Success);
  TF_AXIOM(sized.Shows(2.0) && sized.Entries() == 1);
  fixture.Undo();
  TF_AXIOM(sized.Text() == before);
}

// An update can edit a layer that the run did not, and give up after an edit.
void TestUpdateLayers() {
  const Fixture fixture;
  const Sized sized(fixture);
  const SdfLayerHandle session = fixture.stage->GetSessionLayer();
  TF_AXIOM(sized.Run() == ActionStatus::Success);
  for (const char *comment : {"first", "second"}) {
    sized.script.update = [&](Context &, const ED_NS::Parameters &) {
      session->SetComment(comment);
      return std::optional(ActionResult::Success());
    };
    TF_AXIOM(sized.Update(1.0) == ActionStatus::Success);
  }
  fixture.Undo();
  TF_AXIOM(session->GetComment().empty() && !fixture.Has("/S"));
  fixture.Redo();
  TF_AXIOM(session->GetComment() == "second" && sized.Shows(1.0));

  // No result after an edit: it is dropped, and Execute() runs.
  TF_AXIOM(sized.Run(3.0) == ActionStatus::Success);
  sized.script.update = [&](Context &, const ED_NS::Parameters &) {
    fixture.Define("/Dropped");
    return std::optional<ActionResult>();
  };
  TF_AXIOM(sized.Update(4.0) == ActionStatus::Success);
  TF_AXIOM(sized.Shows(4.0) && !fixture.Has("/Dropped"));
}

void TestUpdateRefused() {
  const Fixture fixture;
  const Sized sized(fixture);
  const auto refused = [&] {
    const std::string text = sized.Text();
    const size_t entries = sized.Entries();
    const TfErrorMark mark;
    TF_AXIOM(sized.Update(5.0) == ActionStatus::Failed);
    TF_AXIOM(sized.Text() == text && sized.Entries() == entries);
    const bool error = !mark.IsClean();
    mark.Clear();
    return error;
  };
  // Before the first run.
  TF_AXIOM(refused());

  // A run with a wrong value does not end the last one.
  TF_AXIOM(sized.Run() == ActionStatus::Success);
  {
    const TfErrorMark mark;
    TF_AXIOM(sized.Run(-1.0) == ActionStatus::Failed);
    mark.Clear();
  }
  TF_AXIOM(sized.Update(1.0) == ActionStatus::Success);

  // After an other run, also of Undo or Redo, and after the two methods.
  TF_AXIOM(sized.Run() == ActionStatus::Success);
  TF_AXIOM(fixture.Add("/A") == ActionStatus::Success);
  TF_AXIOM(refused());
  for (const bool undo : {true, false}) {
    TF_AXIOM(sized.Run() == ActionStatus::Success);
    undo ? fixture.Undo() : fixture.Redo();
    TF_AXIOM(refused());
    TF_AXIOM(sized.Run() == ActionStatus::Success);
    TF_AXIOM((undo ? fixture.actions.Undo() : fixture.actions.Redo()) ==
             ActionStatus::Success);
    TF_AXIOM(refused());
  }

  // After a run that called Undo, failed, was cancelled, or missed an edit.
  const SdfLayerRefPtr other = SdfLayer::CreateAnonymous();
  const auto run = [&](ActionResult result, const std::function<void()> &edit) {
    sized.script.execute = [&](Context &, const ED_NS::Parameters &) {
      edit();
      return result;
    };
    const TfErrorMark mark;
    TF_AXIOM(sized.Run() == result.status);
    mark.Clear();
    TF_AXIOM(refused());
  };
  run(ActionResult::Success(), [&] { fixture.Undo(); });
  run(ActionResult::Failed("the test fails"), [] {});
  run(ActionResult::Cancelled(), [] {});
  run(ActionResult::Success(), [&] { other->SetComment("missed"); });

  // In an action, in a run and in an update. Undo and Redo too in an update.
  sized.script.execute = [&](Context &, const ED_NS::Parameters &params) {
    const TfErrorMark mark;
    TF_AXIOM(fixture.actions.Update({}) == ActionStatus::Failed);
    mark.Clear();
    return sized.Edit(params);
  };
  TF_AXIOM(sized.Run() == ActionStatus::Success);
  sized.script.update = [&](Context &, const ED_NS::Parameters &) {
    const TfErrorMark mark;
    TF_AXIOM(fixture.actions.Update({}) == ActionStatus::Failed);
    TF_AXIOM(fixture.actions.Undo() == ActionStatus::Failed);
    TF_AXIOM(fixture.actions.Redo() == ActionStatus::Failed);
    mark.Clear();
    return std::optional<ActionResult>();
  };
  TF_AXIOM(sized.Update(2.0) == ActionStatus::Success);
  TF_AXIOM(sized.Shows(2.0));

  // The layers changed: a failure, and the change stays.
  fixture.stage->GetRootLayer()->SetComment("outside");
  TF_AXIOM(refused());
  TF_AXIOM(fixture.stage->GetRootLayer()->GetComment() == "outside");
}

// A missed edit in an update is a failure: the entry stays as it was.
void TestUpdateMissed(Way way) {
  const bool inPlace = way == Way::InPlace;
  const Fixture fixture;
  const Sized sized(fixture);
  const SdfLayerRefPtr other = SdfLayer::CreateAnonymous();
  TF_AXIOM(sized.Run() == ActionStatus::Success);
  const std::string one = sized.Text();
  const auto edit = [&](const ED_NS::Parameters &params) {
    TF_AXIOM(sized.Edit(params) == ActionStatus::Success);
    other->SetComment("missed");
  };
  if (inPlace) {
    sized.script.update = [&](Context &, const ED_NS::Parameters &params) {
      edit(params);
      return std::optional(ActionResult::Success());
    };
  } else {
    sized.script.execute = [&](Context &, const ED_NS::Parameters &params) {
      edit(params);
      return ActionResult::Success();
    };
  }
  const TfErrorMark mark;
  CheckFailure(sized.Update(2.0), mark, "an edit was not recorded");
  mark.Clear();
  TF_AXIOM(sized.Text() == one && other->GetComment() == "missed");
  fixture.Undo();
  TF_AXIOM(!fixture.Has("/S"));
}

// What Update() edited before it gave no result cannot be rolled back: no new
// Execute(), which could not be undone with it.
void TestUpdateGivesUp() {
  const Fixture fixture;
  const Sized sized(fixture);
  const SdfLayerRefPtr other = SdfLayer::CreateAnonymous();
  const SdfLayerHandle session = fixture.stage->GetSessionLayer();
  TF_AXIOM(sized.Run() == ActionStatus::Success);
  const std::string one = sized.Text();
  const auto fails = [&](const std::function<void()> &edit) {
    sized.script.update = [&](Context &, const ED_NS::Parameters &) {
      edit();
      return std::optional<ActionResult>();
    };
    const TfErrorMark mark;
    TF_AXIOM(sized.Update(2.0) == ActionStatus::Failed);
    mark.Clear();
    TF_AXIOM(sized.script.executed == 1 && sized.Text() == one);
  };
  fails([&] { other->SetComment("missed"); });
  // A NaN is not equal to itself: the diff cannot be undone.
  fails([&] {
    const auto prim = SdfCreatePrimInLayer(session, SdfPath("/N"));
    SdfAttributeSpec::New(prim, "x", SdfValueTypeNames->Double)
        ->SetDefaultValue(VtValue(std::numeric_limits<double>::quiet_NaN()));
  });
  fixture.Undo();
  TF_AXIOM(!fixture.Has("/S"));
}

// The new Execute() follows a run that removed one of its layers from the
// stage.
void TestUpdateRemovedLayer() {
  const Fixture fixture;
  const Sized sized(fixture);
  const SdfLayerHandle root = fixture.stage->GetRootLayer();
  const SdfLayerRefPtr sub = SdfLayer::CreateAnonymous();
  root->InsertSubLayerPath(sub->GetIdentifier());
  sized.script.execute = [&](Context &, const ED_NS::Parameters &params) {
    sub->SetComment(std::to_string(params.Get<double>(Size())));
    root->RemoveSubLayerPath(0);
    return ActionResult::Success();
  };
  TF_AXIOM(sized.Run() == ActionStatus::Success);
  TF_AXIOM(sized.Update(2.0) == ActionStatus::Success);
  TF_AXIOM(sub->GetComment() == std::to_string(2.0));
  fixture.Undo();
  TF_AXIOM(sub->GetComment().empty() && root->GetNumSubLayerPaths() == 1);
}

// The previous result cannot come back when the failed update locks its layer.
void TestUpdateLocked() {
  const Fixture fixture;
  const Sized sized(fixture);
  TF_AXIOM(sized.Run() == ActionStatus::Success);
  sized.script.execute = [&](Context &, const ED_NS::Parameters &) {
    fixture.stage->GetRootLayer()->SetPermissionToEdit(false);
    return ActionResult::Cancelled();
  };
  TF_AXIOM(sized.Update(2.0) == ActionStatus::Cancelled);
  TF_AXIOM(!fixture.Has("/S"));
}

// The update of Add Sphere edits in place: it must give the text of a new run
// with the same values.
void TestSphereUpdate() {
  const Fixture fixture;
  const SdfLayerHandle root = fixture.stage->GetRootLayer();
  const auto text = [&] {
    std::string result;
    TF_AXIOM(root->ExportToString(&result));
    return result;
  };
  const TfType add = ActionType("AddSphereAction");
  const ED_NS::ParameterValues values{
      {ED_NS::SphereTokens->radius, VtValue(2.0)},
      {ED_NS::SphereTokens->position, VtValue(GfVec3d(1, 2, 3))}};
  const std::string before = text();
  TF_AXIOM(fixture.actions.Run(add) == ActionStatus::Success);
  const std::string random = text();
  TF_AXIOM(fixture.actions.Update(values) == ActionStatus::Success);
  const std::string updated = text();
  TF_AXIOM(updated != random && fixture.stack.GetCommands().size() == 1);
  fixture.Undo();
  TF_AXIOM(text() == before);
  TF_AXIOM(fixture.actions.Run(add, values) == ActionStatus::Success);
  TF_AXIOM(text() == updated);

  // A NaN is refused: an undo could not check it.
  const double nan = std::numeric_limits<double>::quiet_NaN();
  const TfErrorMark mark;
  TF_AXIOM(fixture.actions.Run(add, {{ED_NS::SphereTokens->position,
                                      VtValue(GfVec3d(0.0, nan, 0.0))}}) ==
           ActionStatus::Failed);
  TF_AXIOM(!mark.IsClean());
  mark.Clear();

  // An update at a locked edit target. The NaN run above did not end the last
  // one.
  const SdfLayerHandle session = fixture.stage->GetSessionLayer();
  session->SetPermissionToEdit(false);
  fixture.stage->SetEditTarget(session);
  CheckFailure(
      fixture.actions.Update({{ED_NS::SphereTokens->radius, VtValue(3.0)}}),
      mark, "cannot change /Sphere");
  mark.Clear();
}

// A new number keeps the spheres that stay, and the random draw is one time.
void TestManySpheresUpdate() {
  const Fixture fixture;
  const auto position = [&](const char *path) {
    GfVec3d result(0.0);
    TF_AXIOM(fixture.stage->GetPrimAtPath(SdfPath(path))
                 .GetAttribute(TfToken("xformOp:translate"))
                 .Get(&result));
    return result;
  };
  const auto number = [&](int count) {
    return fixture.actions.Update(
        {{ED_NS::SphereTokens->number, VtValue(count)}});
  };
  const TfType add = ActionType("AddManySpheresAction");
  // From none: the entry comes with the first sphere.
  TF_AXIOM(fixture.actions.Run(add, {{ED_NS::SphereTokens->number,
                                      VtValue(0)}}) == ActionStatus::Success);
  TF_AXIOM(fixture.stack.GetCommands().empty());
  TF_AXIOM(number(5) == ActionStatus::Success);
  TF_AXIOM(fixture.stack.GetCommands().size() == 1 && fixture.Has("/Sphere5") &&
           !fixture.Has("/Sphere6"));
  const GfVec3d first = position("/Sphere1");
  const GfVec3d fifth = position("/Sphere5");
  TF_AXIOM(first != fifth);
  TF_AXIOM(number(8) == ActionStatus::Success);
  TF_AXIOM(fixture.Has("/Sphere8") && position("/Sphere1") == first &&
           position("/Sphere5") == fifth);
  TF_AXIOM(number(1) == ActionStatus::Success);
  TF_AXIOM(position("/Sphere1") == first && !fixture.Has("/Sphere2"));

  // An other seed moves them. The same seed gives the same positions.
  const auto seed = [&](int value) {
    TF_AXIOM(
        fixture.actions.Update({{ED_NS::SphereTokens->seed, VtValue(value)}}) ==
        ActionStatus::Success);
    return position("/Sphere1");
  };
  const GfVec3d seeded = seed(1);
  TF_AXIOM(seed(2) != seeded);
  TF_AXIOM(seed(1) == seeded);
}

// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

// What the dialog reads of the last run.
// The numbers are the values of the test.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
void TestLastRun() {
  const Fixture fixture;
  const Sized sized(fixture);
  TF_AXIOM(fixture.actions.GetLastRun() == nullptr);
  fixture.actions.EndRun();
  TF_AXIOM(sized.Run() == ActionStatus::Success);
  const ED_NS::ActionState::RunInfo *run = fixture.actions.GetLastRun();
  TF_AXIOM(run != nullptr && run->type == TfType::Find<ParameterAction>());
  TF_AXIOM(run->parameters.size() == 3 &&
           run->values.GetValue(Size()) == VtValue(1.0));
  const auto number = run->number;
  TF_AXIOM(sized.Update(2.0) == ActionStatus::Success);
  TF_AXIOM(run->number == number &&
           run->values.GetValue(Size()) == VtValue(2.0));

  // Not in an action: the update uses the run.
  sized.script.update = [&](Context &, const ED_NS::Parameters &) {
    fixture.actions.EndRun();
    return std::optional<ActionResult>();
  };
  TF_AXIOM(sized.Update(3.0) == ActionStatus::Success);
  TF_AXIOM(fixture.actions.GetLastRun() != nullptr);
  fixture.actions.EndRun();
  TF_AXIOM(fixture.actions.GetLastRun() == nullptr);
  TF_AXIOM(sized.Run() == ActionStatus::Success);
  TF_AXIOM(fixture.actions.GetLastRun()->number != number);

  // Prepare() gives the path, so nothing is missing.
  const TfType type = TfType::Find<ParameterAction>();
  TF_AXIOM(fixture.actions.GetMissingParameters(type, {}).empty());
  sized.script.prepare = [](ED_NS::Parameters &) {};
  const auto missing = fixture.actions.GetMissingParameters(type, {});
  TF_AXIOM(missing.size() == 1 && missing.front().name == Path());
  TF_AXIOM(
      fixture.actions
          .GetMissingParameters(type, {{Path(), VtValue(std::string("/S"))}})
          .empty());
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
  const TfType type = TfType::FindByName("ed::SelectAction");
  const auto select = [&](const SdfPathVector &paths,
                          SelectOperation operation) {
    TF_AXIOM(fixture.actions.Run(
                 type, {{ED_NS::SelectTokens->paths, VtValue(paths)},
                        {ED_NS::SelectTokens->operation,
                         VtValue(operation)}}) == ActionStatus::Success);
    // Never in the file of the user, and the edit target does not change.
    TF_AXIOM(text() == rootBefore);
    TF_AXIOM(fixture.stage->GetEditTarget().GetLayer() == root);
  };
  const auto selected = [&] { return selection.GetIncludedPathSet(); };

  // Nothing to clear: no edit, and no entry.
  TF_AXIOM(ED_NS::CanExecute(fixture.ctx, type));
  TF_AXIOM(fixture.actions.Run(type) == ActionStatus::Success);
  select({first}, SelectOperation::Clear);
  select({first}, SelectOperation::Remove);
  TF_AXIOM(
      !fixture.stage->GetPrimAtPath(ED_NS::StageState::GetSelectionPrimPath()));
  TF_AXIOM(fixture.stack.GetCommands().empty());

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
  TF_AXIOM(fixture.stack.GetCommands().size() == 5);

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
  CheckFailure(fixture.actions.Run(type, {{ED_NS::SelectTokens->paths,
                                           VtValue(SdfPathVector{SdfPath()})}}),
               mark, "USD refused the paths to select");
  mark.Clear();

  // A locked session layer: a failure, not a crash.
  fixture.stage->GetSessionLayer()->SetPermissionToEdit(false);
  CheckFailure(fixture.actions.Run(type, {{ED_NS::SelectTokens->paths,
                                           VtValue(SdfPathVector{second})}}),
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
  const TfType type = TfType::FindByName("ed::ActivateAction");
  const auto run = [&](const SdfPathVector &paths,
                       ActivateOperation operation) {
    TF_AXIOM(fixture.actions.Run(
                 type, {{ED_NS::ActivateTokens->paths, VtValue(paths)},
                        {ED_NS::ActivateTokens->operation,
                         VtValue(operation)}}) == ActionStatus::Success);
  };

  // Nothing is selected. Activating an active prim adds no entry.
  TF_AXIOM(!ED_NS::CanExecute(fixture.ctx, type));
  run({other}, ActivateOperation::Activate);
  TF_AXIOM(fixture.stack.GetCommands().empty());

  // The child before the parent, which removes it from the stage: one entry.
  run({parent, child, other, other, SdfPath("/Missing")},
      ActivateOperation::Deactivate);
  TF_AXIOM(!active(parent) && !active(other));
  TF_AXIOM(fixture.stack.GetCommands().size() == 1);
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
  TF_AXIOM(fixture.actions.Run(TfType::FindByName("ed::SelectAction"),
                               {{ED_NS::SelectTokens->paths,
                                 VtValue(SdfPathVector{child, other})}}) ==
           ActionStatus::Success);
  TF_AXIOM(ED_NS::CanExecute(fixture.ctx, type));
  const ED_NS::ParameterValues toggle{
      {ED_NS::ActivateTokens->operation, VtValue(ActivateOperation::Toggle)}};
  TF_AXIOM(fixture.actions.Run(type, toggle) == ActionStatus::Success);
  TF_AXIOM(!active(child) && !active(other));
  TF_AXIOM(fixture.actions.Run(type, toggle) == ActionStatus::Success);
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
      fixture.actions.Run(
          type, {{ED_NS::ActivateTokens->paths,
                  VtValue(SdfPathVector{SdfPath("/Instance/Part"), other})},
                 {ED_NS::ActivateTokens->operation,
                  VtValue(ActivateOperation::Deactivate)}}),
      mark, "cannot deactivate /Instance/Part");
  TF_AXIOM(active(other));
  mark.Clear();
  CheckFailure(fixture.actions.Run(
                   type, {{ED_NS::ActivateTokens->paths,
                           VtValue(SdfPathVector{SdfPath("/Instance/Off")})}}),
               mark, "cannot activate /Instance/Off");
  mark.Clear();

  // A locked layer.
  root->SetPermissionToEdit(false);
  CheckFailure(
      fixture.actions.Run(type, {{ED_NS::ActivateTokens->operation,
                                  VtValue(ActivateOperation::Deactivate)}}),
      mark, "the layer of the edit target cannot be edited");
  mark.Clear();
}

void TestCanExecute() {
  Fixture fixture;
  Context &ctx = fixture.ctx;
  const TfType undo = ActionType("UndoAction");
  const TfType redo = ActionType("RedoAction");
  TF_AXIOM(!ED_NS::CanExecute(ctx, undo) && !ED_NS::CanExecute(ctx, redo));
  TF_AXIOM(fixture.Add("/A") == ActionStatus::Success);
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

// The button of an action: what stays open when a run is refused or fails.
void TestDialog() {
  Fixture fixture;
  auto &dialog = fixture.ctx.Get<ED_NS::DialogState>();
  const TfType type = TfType::Find<ParameterAction>();
  Script &script = TheScript();
  script = Script();
  const ED_NS::ParameterValues path{{Path(), VtValue(std::string("/A"))}};

  // All the required values are there: Prepare() runs one time.
  dialog.Run(type, path);
  TF_AXIOM(script.prepared == 1 && script.executed == 1);
  TF_AXIOM(dialog.GetRun() != nullptr);

  // A wrong value: the last run and its dialog stay.
  {
    const TfErrorMark mark;
    dialog.Run(type,
               {{Size(), VtValue(-1.0)}, {Path(), VtValue(std::string("/A"))}});
    TF_AXIOM(!mark.IsClean());
    mark.Clear();
  }
  TF_AXIOM(dialog.GetRun() != nullptr && script.executed == 1);

  // A run of a request that fails: the request stays, with its values.
  dialog.Run(type);
  ED_NS::DialogState::Request *request = dialog.GetRequest();
  TF_AXIOM(request != nullptr && dialog.GetRun() == nullptr);
  request->values[Path()] = VtValue(std::string("/Typed"));
  script.execute = [](Context &, const ED_NS::Parameters &) {
    return ActionResult::Failed("the test fails");
  };
  {
    const TfErrorMark mark;
    dialog.Accept();
    TF_AXIOM(!mark.IsClean());
    mark.Clear();
  }
  request = dialog.GetRequest();
  TF_AXIOM(request != nullptr);
  TF_AXIOM(request->values.at(Path()) == VtValue(std::string("/Typed")));
  // A cancelled one closes it.
  script.execute = [](Context &, const ED_NS::Parameters &) {
    return ActionResult::Cancelled();
  };
  dialog.Accept();
  TF_AXIOM(dialog.GetRequest() == nullptr && dialog.GetRun() == nullptr);
  dialog.Accept();
  TF_AXIOM(script.executed == 3);

  // A value without a widget: Accept() does not ask again, the run fails.
  dialog.Run(type);
  {
    const TfErrorMark mark;
    dialog.Accept();
    TF_AXIOM(!mark.IsClean());
    mark.Clear();
  }
  TF_AXIOM(dialog.GetRequest() != nullptr);
  dialog.Close();

  script = Script();
}

// New Stage asks before it loses changes, and makes a new context.
void TestNewStage() {
  auto &manager = ED_NS::ContextManager::GetInstance();
  const TfType type = TfType::FindByName("ed::NewStageAction");
  Context &ctx = manager.GetCurrentContext();
  auto &dialog = ctx.Get<ED_NS::DialogState>();
  auto &actions = ctx.Get<ED_NS::ActionState>();
  const auto stage = ED_NS::GetValidStage(ctx);
  const auto next = [&] {
    manager.UpdateCurrentContextIfNeeded();
    return manager.GetCurrentContext().GetId();
  };
  const auto first = ctx.GetId();

  // A selection is not a change to save.
  TF_AXIOM(actions.Run(TfType::FindByName("ed::SelectAction"),
                       {{ED_NS::SelectTokens->paths,
                         VtValue(SdfPathVector{SdfPath("/Prim")})}}) ==
           ActionStatus::Success);
  TF_AXIOM(ED_NS::StageState::GetUnsavedLayers(stage).empty());

  TF_AXIOM(stage->DefinePrim(SdfPath("/Prim")));
  dialog.Run(type);
  TF_AXIOM(dialog.GetRequest() != nullptr);
  TF_AXIOM(!dialog.GetRequest()->question.empty());
  // A cancel changes nothing.
  dialog.Close();
  TF_AXIOM(next() == first);
  TF_AXIOM(stage->GetPrimAtPath(SdfPath("/Prim")));
  TF_AXIOM(actions.GetCommandStack().CanUndo());

  dialog.Run(type);
  dialog.Accept();
  // Not before the end of the iteration of the main loop.
  TF_AXIOM(manager.GetCurrentContext().GetId() == first);
  TF_AXIOM(next() != first);
  // The old context, and its stage, are gone.
  TF_AXIOM(!stage);

  Context &fresh = manager.GetCurrentContext();
  auto &newActions = fresh.Get<ED_NS::ActionState>();
  TF_AXIOM(!ED_NS::GetValidStage(fresh)->GetPrimAtPath(SdfPath("/Prim")));
  TF_AXIOM(!newActions.GetCommandStack().CanUndo());
  TF_AXIOM(newActions.Undo() == ActionStatus::Success);
  // No change to lose: no question.
  const auto freshId = fresh.GetId();
  fresh.Get<ED_NS::DialogState>().Run(type);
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
    return fixture.actions.Run(type,
                               {{ED_NS::StageTokens->path, VtValue(path)}});
  };
  const auto text = [&] {
    std::string result;
    TF_AXIOM(root->ExportToString(&result));
    return result;
  };
  const auto add = [&] {
    TF_AXIOM(fixture.actions.Run(ActionType("AddSphereAction")) ==
             ActionStatus::Success);
  };
  add();
  add();
  fixture.Undo();
  TF_AXIOM(
      fixture.actions.Run(TfType::FindByName("ed::SelectAction"),
                          {{ED_NS::SelectTokens->paths,
                            VtValue(SdfPathVector{SdfPath("/Sphere1")})}}) ==
      ActionStatus::Success);
  fixture.Undo();

  // Each failure leaves the layer in memory, with its content and its changes.
  TF_AXIOM(TfMakeDir(dir + "/folder.usda"));
  TF_AXIOM(TfMakeDir(dir + "/locked"));
  TF_AXIOM(ArchChmod((dir + "/locked").c_str(), 0500) == 0);
  const SdfLayerRefPtr open = SdfLayer::CreateNew(dir + "/open.usda");
  const std::string before = text();
  for (const auto &[path, reason] :
       std::initializer_list<std::pair<std::string, std::string>>{
           {std::string(), "must end with .usda"},
           {dir + "/stage.txt", "must end with .usda"},
           {dir + "/stage.usdc", "must end with .usda"},
           {dir + "/missing/stage.usda", "there is no such folder"},
           {dir + "/folder.usda", "cannot write"},
           {dir + "/locked/stage.usda", "cannot write"},
           {dir + "/open.usda", "a layer of this file is open"},
           {"anon:0x1:stage.usda", "this is not the name of a file"},
           {dir + "/stage.usda:SDF_FORMAT_ARGS:a=b", "must end with .usda"}}) {
    const TfErrorMark mark;
    CheckFailure(save(path), mark, reason);
    mark.Clear();
    TF_AXIOM(root->GetIdentifier() == anonymous);
    TF_AXIOM(text() == before);
    TF_AXIOM(root->IsDirty());
  }
  TF_AXIOM(!TfPathExists(file) && !TfPathExists(dir + "/missing"));

  // The first save. No entry, and the redo stays.
  const auto commands = fixture.stack.GetCommands().size();
  TF_AXIOM(save(file) == ActionStatus::Success);
  TF_AXIOM(root->GetIdentifier() == file);
  TF_AXIOM(fixture.stage->GetRootLayer() == root);
  TF_AXIOM(!root->IsDirty());
  TF_AXIOM(fixture.actions.GetLastRun() == nullptr);
  TF_AXIOM(fixture.stack.GetCommands().size() == commands);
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
  TF_AXIOM(fixture.actions.Run(type) == ActionStatus::Success);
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
    CheckFailure(fixture.actions.Run(type), mark, "cannot save");
    mark.Clear();
  }
  root->SetPermissionToSave(true);

  // The other layers with changes too.
  root->InsertSubLayerPath(open->GetIdentifier());
  SdfCreatePrimInLayer(open, SdfPath("/InSublayer"));
  TF_AXIOM(fixture.actions.Run(type) == ActionStatus::Success);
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
    CheckFailure(fixture.actions.Run(type), mark,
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
    TF_AXIOM(
        other.actions.Run(type, {{ED_NS::StageTokens->path, VtValue(path)}}) ==
        ActionStatus::Success);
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

  TF_AXIOM(ArchChmod((dir + "/locked").c_str(), 0700) == 0);
  TfRmTree(dir);
}

// A click asks an action of a plugin that is not loaded whether it can run.
void TestLazyPlugin() {
  Fixture fixture;
  auto &dialog = fixture.ctx.Get<ED_NS::DialogState>();
  TF_AXIOM(
      !PlugRegistry::GetInstance().RegisterPlugins(ED_LAZY_PLUGINFO).empty());
  const TfType type = TfType::FindByName("LazyAction");
  // The UI draws its button enabled: it does not load the plugin for that.
  TF_AXIOM(ED_NS::CanExecute(fixture.ctx, type));
  dialog.Run(type);
  TF_AXIOM(!ED_NS::CanExecute(fixture.ctx, type));
  TF_AXIOM(fixture.stack.GetCommands().empty());
  TF_AXIOM(fixture.actions.GetLastRun() == nullptr);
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
  TestSphereUpdate();
  TestManySpheresUpdate();
  TestLockedLayer();
  TestParameters();
  for (const Way way : {Way::InPlace, Way::ExecuteAgain}) {
    TestUpdate(way);
    TestUpdateEmpty(way);
    TestUpdateMissed(way);
  }
  TestUpdateLayers();
  TestUpdateRefused();
  TestUpdateGivesUp();
  TestUpdateRemovedLayer();
  TestUpdateLocked();
  TestLastRun();
  TestCanExecute();
  TestDialog();
  TestLazyPlugin();
  TestNewStage();
  TestSaveStage();
  TestSelect();
  TestActivate();
  TF_AXIOM(mark.IsClean());
}
