// The default check level of cppcheck does not follow all the branches of this
// file. It reports this as a finding, which fails tools/check.sh.
// cppcheck-suppress-file normalCheckLevelMaxBranches
// The action Transform: the parameters, the bake, the axes, the center, the
// prims that it edits, and undo.

// cppcheck does not see that a run changes what a reference gives, nor that
// TF_AXIOM stops the test.
// cppcheck-suppress-file knownConditionTrueFalse

#include "usdeed/core/action/transform.h"
#include "usdeed/core/action/types.h"
#include "usdeed/core/context/action.h"
#include "usdeed/core/context/stage.h"
#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/registry.h>
#include <usdeed/base/command/stack.h>
#include <usdeed/base/context/context.h>

#include <pxr/base/gf/math.h>
#include <pxr/base/gf/matrix3d.h>
#include <pxr/base/gf/matrix4d.h>
#include <pxr/base/gf/rotation.h>
#include <pxr/base/gf/vec3d.h>
#include <pxr/base/gf/vec3f.h>
#include <pxr/base/tf/callContext.h>
#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/diagnosticMgr.h>
#include <pxr/base/tf/error.h>
#include <pxr/base/tf/errorMark.h>
#include <pxr/base/tf/status.h>
#include <pxr/base/tf/token.h>
#include <pxr/base/tf/warning.h>
#include <pxr/base/ts/spline.h>
#include <pxr/base/vt/types.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>
#include <pxr/usd/pcp/node.h>
#include <pxr/usd/pcp/primIndex.h>
#include <pxr/usd/sdf/declareHandles.h>
#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/sdf/primSpec.h>
#include <pxr/usd/sdf/types.h>
#include <pxr/usd/usd/attribute.h>
#include <pxr/usd/usd/collectionAPI.h>
#include <pxr/usd/usd/common.h>
#include <pxr/usd/usd/editTarget.h>
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usd/references.h>
#include <pxr/usd/usd/stage.h>
#include <pxr/usd/usd/timeCode.h>
#include <pxr/usd/usdGeom/imageable.h>
#include <pxr/usd/usdGeom/scope.h>
#include <pxr/usd/usdGeom/xform.h>
#include <pxr/usd/usdGeom/xformCommonAPI.h>
#include <pxr/usd/usdGeom/xformOp.h>
#include <pxr/usd/usdGeom/xformable.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <memory>
#include <string>
#include <utility>
#include <vector>

PXR_NAMESPACE_USING_DIRECTIVE

using ED_NS::ActionResult;
using ED_NS::ActionStatus;
using ED_NS::Context;
using ED_NS::TransformTokens;

// The numbers are the values of the tests.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

namespace {

using Values = std::vector<std::pair<TfToken, VtValue>>;

// NOLINTBEGIN(misc-non-private-member-variables-in-classes): the members are
// what the tests use.
struct Fixture final {
  Context ctx;
  UsdStageWeakPtr stage = ED_NS::GetValidStage(ctx);
  // The context owns the state as long as the fixture: cppcheck is wrong.
  // cppcheck-suppress danglingTempReference
  ED_NS::ActionState &actions = ctx.Get<ED_NS::ActionState>();
  const ED_NS::CommandStack &stack = actions.GetCommandStack();

  [[nodiscard]] UsdGeomXform Define(const char *path) const {
    auto xform = UsdGeomXform::Define(stage, SdfPath(path));
    TF_AXIOM(xform);
    return xform;
  }

  [[nodiscard]] UsdPrim Prim(const char *path) const {
    return stage->GetPrimAtPath(SdfPath(path));
  }

  [[nodiscard]] GfMatrix4d World(const char *path) const {
    // Not UsdGeomXformCache: see transform.cpp.
    return UsdGeomImageable(Prim(path))
        .ComputeLocalToWorldTransform(UsdTimeCode::Default());
  }

  [[nodiscard]] std::string Text() const {
    std::string text;
    TF_AXIOM(stage->GetRootLayer()->ExportToString(&text));
    return text;
  }

  void Select(const std::vector<const char *> &paths) const {
    const auto collection = ED_NS::StageState::MakeSelectionCollection(stage);
    for (const char *path : paths) {
      TF_AXIOM(collection.IncludePath(SdfPath(path)));
    }
  }

  // cppcheck-suppress danglingTempReference
  void Undo() const { TF_AXIOM(actions.Undo() == ActionStatus::Done); }
  // cppcheck-suppress danglingTempReference
  void Redo() const { TF_AXIOM(actions.Redo() == ActionStatus::Done); }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

[[nodiscard]] std::pair<TfToken, VtValue>
Paths(const std::vector<const char *> &paths) {
  SdfPathVector value;
  std::ranges::transform(paths, std::back_inserter(value),
                         [](const char *path) { return SdfPath(path); });
  return {TransformTokens->paths, VtValue(value)};
}

[[nodiscard]] std::pair<TfToken, VtValue> Move(double alongX, double alongY,
                                               double alongZ) {
  return {TransformTokens->move, VtValue(GfVec3d(alongX, alongY, alongZ))};
}
[[nodiscard]] std::pair<TfToken, VtValue> Rotate(double alongX, double alongY,
                                                 double alongZ) {
  return {TransformTokens->rotate, VtValue(GfVec3d(alongX, alongY, alongZ))};
}
[[nodiscard]] std::pair<TfToken, VtValue> Scale(double alongX, double alongY,
                                                double alongZ) {
  return {TransformTokens->scale, VtValue(GfVec3d(alongX, alongY, alongZ))};
}

[[nodiscard]] std::unique_ptr<ED_NS::ActionBase> Make(const Values &values) {
  auto action =
      ED_NS::ActionRegistry::CreateAction(ED_NS::ActionTypeTokens->transform);
  TF_AXIOM(action);
  for (const auto &[name, value] : values) {
    TF_AXIOM(action->SetParameter(name, value));
  }
  return action;
}

void Run(const Fixture &fixture, const Values &values) {
  TF_AXIOM(fixture.actions.Run(Make(values)) == ActionStatus::Adjustable);
}

// Executes the active action again, with these values.
void Again(const Fixture &fixture, const Values &values) {
  const auto *active = fixture.actions.GetActive();
  TF_AXIOM(active != nullptr);
  for (const auto &[name, value] : values) {
    TF_AXIOM(active->action->SetParameter(name, value));
  }
  TF_AXIOM(fixture.actions.RunActiveAction() == ActionStatus::Adjustable);
}

// It fails with `reason`, and nothing changes.
void CheckFails(const Fixture &fixture, const Values &values,
                const std::string &reason) {
  const std::string before = fixture.Text();
  const TfErrorMark mark;
  const ActionResult result = fixture.actions.Run(Make(values));
  TF_AXIOM(result == ActionStatus::Failed);
  TF_AXIOM(result.message.find(reason) != std::string::npos);
  mark.Clear();
  TF_AXIOM(fixture.Text() == before);
  TF_AXIOM(fixture.actions.GetActive() == nullptr);
}

[[nodiscard]] bool Near(const GfVec3d &one, const GfVec3d &other) {
  return GfIsClose(one, other, 1e-4);
}
[[nodiscard]] bool Near(const GfMatrix4d &one, const GfMatrix4d &other) {
  return GfIsClose(one, other, 1e-4);
}

[[nodiscard]] GfVec3d Attribute(const UsdPrim &prim, const char *name) {
  VtValue value;
  TF_AXIOM(prim.GetAttribute(TfToken(name)).Get(&value));
  return value.Cast<GfVec3d>().Get<GfVec3d>();
}

[[nodiscard]] std::vector<std::string> Order(const UsdPrim &prim) {
  VtTokenArray order;
  UsdGeomXformable(prim).GetXformOpOrderAttr().Get(&order);
  std::vector<std::string> names;
  std::ranges::transform(order, std::back_inserter(names),
                         [](const TfToken &name) { return name.GetString(); });
  return names;
}
using Names = std::vector<std::string>;

[[nodiscard]] GfMatrix4d Rotation(const GfVec3d &axis, double angle) {
  return GfMatrix4d().SetRotate(GfRotation(axis, angle));
}
[[nodiscard]] GfMatrix4d Translation(const GfVec3d &move) {
  return GfMatrix4d().SetTranslate(move);
}

// Counts the warnings with "shear".
class Warnings final : public TfDiagnosticMgr::Delegate {
public:
  Warnings() { TfDiagnosticMgr::GetInstance().AddDelegate(this); }
  ~Warnings() override { TfDiagnosticMgr::GetInstance().RemoveDelegate(this); }
  void IssueError(const TfError & /*error*/) override {}
  void IssueFatalError(const TfCallContext & /*context*/,
                       const std::string & /*text*/) override {}
  void IssueStatus(const TfStatus & /*status*/) override {}
  void IssueWarning(const TfWarning &warning) override {
    if (warning.GetCommentary().find("shear") != std::string::npos) {
      ++_count;
    }
  }
  [[nodiscard]] int Count() const { return _count; }

private:
  ED_DISABLE_COPY_AND_ASSIGN(Warnings);
  int _count = 0;
};

// The selected prim by default. A press edits nothing. A move adds only the op
// that it needs, and undo and redo work.
void TestMove() {
  Fixture fixture;
  auto primA = fixture.Define("/A");
  primA.AddRotateXYZOp().Set(GfVec3f(0, 0, 90));
  const TfType type = TfType::FindByName("ed::TransformAction");
  TF_AXIOM(!ED_NS::ActionRegistry::CanExecute(fixture.ctx, type));
  fixture.Select({"/A"});
  TF_AXIOM(ED_NS::ActionRegistry::CanExecute(fixture.ctx, type));
  const std::string before = fixture.Text();

  Run(fixture, {});
  TF_AXIOM(fixture.Text() == before && !fixture.stack.CanUndo());
  TF_AXIOM(fixture.actions.GetActive()->action->Get<SdfPathVector>(
               TransformTokens->paths) == SdfPathVector{SdfPath("/A")});

  // On the axes of the prim: its X is the Y of the world.
  Again(fixture, {Move(2, 0, 0)});
  TF_AXIOM(Near(Attribute(fixture.Prim("/A"), "xformOp:translate"),
                GfVec3d(0, 2, 0)));
  TF_AXIOM((Order(fixture.Prim("/A")) ==
            Names{"xformOp:translate", "xformOp:rotateXYZ"}));
  const std::string after = fixture.Text();
  TF_AXIOM(fixture.stack.GetSize() == 1);
  fixture.Undo();
  TF_AXIOM(fixture.Text() == before);
  fixture.Redo();
  TF_AXIOM(fixture.Text() == after);
}

// The angles of the prim stay close to what they were.
void TestRotateOne() {
  const Fixture fixture;
  auto primA = fixture.Define("/A");
  primA.AddTranslateOp().Set(GfVec3d(1, 2, 3));
  primA.AddTranslateOp(UsdGeomXformOp::PrecisionFloat, TfToken("pivot"))
      .Set(GfVec3f(1, 0, 0));
  primA.AddRotateXYZOp().Set(GfVec3f(0, 80, 0));
  primA.AddTranslateOp(UsdGeomXformOp::PrecisionFloat, TfToken("pivot"), true);
  const GfMatrix4d before = fixture.World("/A");
  // Around its own pivot, at (2, 2, 3) in the world, and its own Y axis.
  Run(fixture, {Paths({"/A"}), Rotate(0, 30, 0)});
  TF_AXIOM(Near(fixture.World("/A"), before * Translation(GfVec3d(-2, -2, -3)) *
                                         Rotation(GfVec3d::YAxis(), 30) *
                                         Translation(GfVec3d(2, 2, 3))));
  TF_AXIOM(Near(Attribute(fixture.Prim("/A"), "xformOp:rotateXYZ"),
                GfVec3d(0, 110, 0)));
  // One prim turns around its pivot: it does not move.
  TF_AXIOM(Attribute(fixture.Prim("/A"), "xformOp:translate") ==
           GfVec3d(1, 2, 3));
  TF_AXIOM(Order(fixture.Prim("/A")).size() == 4);
}

// The rotation order of the prim stays, and a scale is on its axes. A scale
// stops at a small positive value.
void TestOrderAndScale() {
  const Fixture fixture;
  auto primA = fixture.Define("/A");
  primA.AddRotateZYXOp().Set(GfVec3f(10, 20, 30));
  const GfMatrix4d before = fixture.World("/A");
  // Around the Z axis of the prim.
  const GfVec3d axis = before.TransformDir(GfVec3d::ZAxis());
  Run(fixture, {Paths({"/A"}), Rotate(0, 0, 45)});
  TF_AXIOM(Near(fixture.World("/A"), before * Rotation(axis, 45)));
  TF_AXIOM((Order(fixture.Prim("/A")) == Names{"xformOp:rotateZYX"}));

  Again(fixture, {Rotate(0, 0, 0), Scale(2, 0, -5)});
  TF_AXIOM(Near(Attribute(fixture.Prim("/A"), "xformOp:scale"),
                GfVec3d(2, 0.001, 0.001)));
  TF_AXIOM((Order(fixture.Prim("/A")) ==
            Names{"xformOp:rotateZYX", "xformOp:scale"}));
}

// With several prims: the axes of the world, through the parents, and the
// average of the pivots. Each prim scales around its own pivot.
void TestSeveral() {
  const Fixture fixture;
  auto parent = fixture.Define("/P");
  parent.AddTranslateOp().Set(GfVec3d(0, 0, 5));
  parent.AddRotateXYZOp().Set(GfVec3f(0, 0, 90));
  parent.AddScaleOp().Set(GfVec3f(2, 2, 2));
  fixture.Define("/P/A").AddTranslateOp().Set(GfVec3d(1, 0, 0));
  fixture.Define("/B").AddTranslateOp().Set(GfVec3d(4, 0, 0));
  const GfMatrix4d primA = fixture.World("/P/A");
  const GfMatrix4d primB = fixture.World("/B");
  const Values paths{Paths({"/P/A", "/B"})};

  Run(fixture, {paths[0], Move(1, 2, 3)});
  TF_AXIOM(Near(fixture.World("/P/A"), primA * Translation(GfVec3d(1, 2, 3))));
  TF_AXIOM(Near(fixture.World("/B"), primB * Translation(GfVec3d(1, 2, 3))));

  // The pivots are at (0, 2, 5) and (4, 0, 0).
  const GfVec3d center(2, 1, 2.5);
  const GfMatrix4d around = Translation(-center) *
                            Rotation(GfVec3d::XAxis(), 90) *
                            Translation(center);
  Run(fixture, {paths[0], Move(-1, -2, -3), Rotate(0, 0, 0)});
  Run(fixture, {paths[0], Rotate(90, 0, 0)});
  TF_AXIOM(Near(fixture.World("/P/A"), primA * around));
  TF_AXIOM(Near(fixture.World("/B"), primB * around));

  fixture.Undo();
  Run(fixture, {paths[0], Scale(3, 1, 1)});
  TF_AXIOM(Near(fixture.World("/P/A").ExtractTranslation(),
                primA.ExtractTranslation()));
  TF_AXIOM(Near(fixture.World("/B").ExtractTranslation(),
                primB.ExtractTranslation()));
  TF_AXIOM(
      Near(Attribute(fixture.Prim("/P/A"), "xformOp:scale"), GfVec3d(3, 1, 1)));
  TF_AXIOM(
      Near(Attribute(fixture.Prim("/B"), "xformOp:scale"), GfVec3d(3, 1, 1)));
}

// A parent whose scale differs on its axes: a move is exact, and a
// rotation stays a rotation.
void TestSkewedParent() {
  // Several prims turn around the Z axis of the world. In the space of a parent
  // with another scale along Y, this is not a pure rotation: X turns by
  // atan(s / (3 c)) and Y by atan(3 s / c). Its rotation part is the mean.
  {
    const Fixture fixture;
    fixture.Define("/P").AddScaleOp().Set(GfVec3f(1, 3, 1));
    fixture.Define("/P/A").AddRotateXYZOp().Set(GfVec3f(0, 0, 30));
    fixture.Define("/P/B").AddTranslateOp().Set(GfVec3d(1, 1, 1));
    const GfMatrix4d primB = fixture.World("/P/B");
    Run(fixture, {Paths({"/P/A", "/P/B"}), Move(0, 6, 0)});
    TF_AXIOM(
        Near(fixture.World("/P/B"), primB * Translation(GfVec3d(0, 6, 0))));
    Again(fixture, {Rotate(0, 0, 40)});
    const double angle = GfDegreesToRadians(40.0);
    const double turned = GfRadiansToDegrees(
        (std::atan(std::tan(angle) / 3) + std::atan(std::tan(angle) * 3)) / 2);
    TF_AXIOM(Near(Attribute(fixture.Prim("/P/A"), "xformOp:rotateXYZ"),
                  GfVec3d(0, 0, 30 + turned)));
    TF_AXIOM(Near(Attribute(fixture.Prim("/P/B"), "xformOp:rotateXYZ"),
                  GfVec3d(0, 0, turned)));
  }
  // One prim turns around its own X axis, which keeps its direction.
  {
    const Fixture fixture;
    fixture.Define("/P").AddScaleOp().Set(GfVec3f(1, 3, 1));
    fixture.Define("/P/A").AddRotateXYZOp().Set(GfVec3f(0, 0, 30));
    const GfVec3d axis =
        fixture.World("/P/A").TransformDir(GfVec3d::XAxis()).GetNormalized();
    Run(fixture, {Paths({"/P/A"}), Rotate(40, 0, 0)});
    TF_AXIOM(Near(Attribute(fixture.Prim("/P/A"), "xformOp:rotateXYZ"),
                  GfVec3d(40, 0, 30)));
    TF_AXIOM(Near(
        fixture.World("/P/A").TransformDir(GfVec3d::XAxis()).GetNormalized(),
        axis));
  }
  // Around any axis of the world, as with the outer ring: the axis stays. The
  // parameter is on the axes of the gizmo, which are not at right angles.
  {
    const Fixture fixture;
    fixture.Define("/P").AddScaleOp().Set(GfVec3f(1, 3, 1));
    fixture.Define("/P/A").AddRotateXYZOp().Set(GfVec3f(0, 0, 30));
    fixture.Select({"/P/A"});
    const ED_NS::TransformTarget target =
        ED_NS::ReadTransformTarget(fixture.stage)
            .value_or(ED_NS::TransformTarget{});
    GfMatrix3d axes(1.0);
    for (int row = 0; row < 3; ++row) {
      axes.SetRow(row, target.axes.at(static_cast<std::size_t>(row)));
    }
    const GfVec3d world = GfVec3d(1, 1, 1).GetNormalized();
    const GfVec3d rotate = (world * axes.GetInverse()).GetNormalized() * 40;
    const GfMatrix4d before = fixture.World("/P/A");
    Run(fixture, {Paths({"/P/A"}), Rotate(rotate[0], rotate[1], rotate[2])});
    const GfMatrix4d moved = before.GetInverse() * fixture.World("/P/A");
    TF_AXIOM(Near(moved.TransformDir(world), world));
    // It turns the positive way around this axis.
    const GfVec3d across = GfCross(world, GfVec3d::XAxis());
    TF_AXIOM(GfDot(GfCross(across, moved.TransformDir(across)), world) > 0.1);
  }
  // A mirrored parent: the rotation in the world has the same direction.
  {
    const Fixture fixture;
    fixture.Define("/P").AddScaleOp().Set(GfVec3f(-1, 1, 1));
    fixture.Define("/P/A").AddRotateXYZOp().Set(GfVec3f(0, 0, 0));
    const GfMatrix4d before = fixture.World("/P/A");
    Run(fixture, {Paths({"/P/A"}), Rotate(0, 0, 40)});
    TF_AXIOM(Near(before.GetInverse() * fixture.World("/P/A"),
                  Rotation(GfVec3d::ZAxis(), 40)));
  }
}

// The ops of a prim that the API cannot read are replaced, at the same
// place in the world. resetXformStack stays.
void TestBake() {
  const Fixture fixture;
  fixture.Define("/P").AddTranslateOp().Set(GfVec3d(100, 0, 0));
  const GfMatrix4d matrix =
      Rotation(GfVec3d(1, 1, 0), 40) * Translation(GfVec3d(1, 2, 3));
  fixture.Define("/P/Matrix").AddTransformOp().Set(matrix);
  auto reset = fixture.Define("/P/Reset");
  reset.AddRotateZOp().Set(30.0F);
  TF_AXIOM(reset.SetResetXformStack(true));
  // A pivot and a single-axis rotation: OpenUSD keeps the pivot.
  auto pivot = fixture.Define("/P/Pivot");
  pivot.AddTranslateOp(UsdGeomXformOp::PrecisionFloat, TfToken("pivot"))
      .Set(GfVec3f(1, 0, 0));
  pivot.AddRotateZOp().Set(90.0F);
  pivot.AddTranslateOp(UsdGeomXformOp::PrecisionFloat, TfToken("pivot"), true);
  // The names of the ops of the API, with other precisions.
  auto other = fixture.Define("/P/Other");
  other.AddScaleOp(UsdGeomXformOp::PrecisionDouble).Set(GfVec3d(2, 2, 2));
  other.AddTranslateOp(UsdGeomXformOp::PrecisionFloat).Set(GfVec3f(1, 2, 3));
  const std::string before = fixture.Text();

  for (const char *path : {"/P/Matrix", "/P/Reset", "/P/Pivot", "/P/Other"}) {
    const GfMatrix4d world = fixture.World(path);
    const Warnings warnings;
    Run(fixture, {Paths({path}), Scale(1, 1, 1), Move(0, 0, 0)});
    TF_AXIOM(fixture.Text() == before);
    // A move of one along the X axis of the prim.
    Again(fixture, {Move(1, 0, 0)});
    const GfVec3d axis = world.TransformDir(GfVec3d::XAxis()).GetNormalized();
    TF_AXIOM(Near(fixture.World(path), world * Translation(axis)));
    TF_AXIOM(warnings.Count() == 0);
    TF_AXIOM(UsdGeomXformCommonAPI(fixture.Prim(path)));
    fixture.Undo();
    TF_AXIOM(fixture.Text() == before);
  }
  Run(fixture, {Paths({"/P/Reset"}), Move(1, 0, 0)});
  TF_AXIOM((Order(fixture.Prim("/P/Reset")) ==
            Names{"!resetXformStack!", "xformOp:translate", "xformOp:rotateXYZ",
                  "xformOp:scale"}));
  Run(fixture, {Paths({"/P/Pivot"}), Move(1, 0, 0)});
  TF_AXIOM(Attribute(fixture.Prim("/P/Pivot"), "xformOp:translate:pivot") ==
           GfVec3d(1, 0, 0));
  TF_AXIOM(Order(fixture.Prim("/P/Pivot")).size() == 5);
}

// A compatible prim keeps its ops, also with another precision than the one
// that the API reads.
void TestPrecision() {
  const Fixture fixture;
  auto primA = fixture.Define("/A");
  primA.AddTranslateOp(UsdGeomXformOp::PrecisionFloat).Set(GfVec3f(1, 2, 3));
  primA.AddRotateXYZOp(UsdGeomXformOp::PrecisionDouble).Set(GfVec3d(0, 0, 10));
  primA.AddScaleOp(UsdGeomXformOp::PrecisionHalf);
  Run(fixture, {Paths({"/A"}), Rotate(0, 0, 20), Scale(2, 1, 1)});
  Again(fixture, {Move(1, 0, 0)});
  const UsdPrim prim = fixture.Prim("/A");
  TF_AXIOM(Near(Attribute(prim, "xformOp:rotateXYZ"), GfVec3d(0, 0, 30)));
  // Along the X axis of the prim, at 10 degrees at the start.
  TF_AXIOM(Near(Attribute(prim, "xformOp:translate"),
                GfVec3d(1.984808, 2.173648, 3)));
  TF_AXIOM(Near(Attribute(prim, "xformOp:scale"), GfVec3d(2, 1, 1)));
}

// A shear is lost, with a warning, at the first edit only.
void TestShear() {
  const Fixture fixture;
  GfMatrix4d shear(1.0);
  shear.SetRow3(1, GfVec3d(0.5, 1, 0));
  fixture.Define("/A").AddTransformOp().Set(shear);
  const Warnings warnings;
  Run(fixture, {Paths({"/A"})});
  TF_AXIOM(warnings.Count() == 0);
  Again(fixture, {Move(1, 0, 0)});
  TF_AXIOM(warnings.Count() == 1);
  Again(fixture, {Move(2, 0, 0)});
  TF_AXIOM(warnings.Count() == 1);
}

// Several Execute() give the same text as one Execute() of a new action with
// the last values: also when an op is not needed any more, and when the specs
// of the edit target come and go.
void TestSameAsNew() {
  const Fixture fixture;
  // Prims of a sublayer: the root layer, the edit target, has no spec of them.
  const SdfLayerRefPtr sub = SdfLayer::CreateAnonymous(".usda");
  TF_AXIOM(sub->ImportFromString(R"(#usda 1.0
def Xform "P"
{
    def Xform "A"
    {
        matrix4d xformOp:transform = ((1,0,0,0), (0,1,0,0), (0,0,1,0), (1,0,0,1))
        uniform token[] xformOpOrder = ["xformOp:transform"]
    }
}
def Xform "B"
{
    double3 xformOp:translate = (4, 0, 0)
    uniform token[] xformOpOrder = ["xformOp:translate"]
}
)"));
  fixture.stage->GetRootLayer()->InsertSubLayerPath(sub->GetIdentifier());
  // The root layer has a part of them: an empty spec, and a value.
  SdfCreatePrimInLayer(fixture.stage->GetRootLayer(), SdfPath("/P"));
  TF_AXIOM(fixture.Prim("/B")
               .GetAttribute(TfToken("xformOp:translate"))
               .Set(GfVec3d(5, 0, 0)));
  // And an op without a value.
  TF_AXIOM(fixture.Prim("/B").CreateAttribute(
      TfToken("xformOp:scale"), SdfValueTypeNames->Float3, false));
  const std::string before = fixture.Text();

  const Values paths{Paths({"/P/A", "/B"})};
  const std::vector<Values> steps{
      {Move(1, 0, 0)},
      {Rotate(0, 0, 90)},
      {Scale(2, 2, 2)},
      {Rotate(0, 0, 0)},
      {Move(0, 0, 0)},
      {Scale(1, 1, 1)},
      {Rotate(0, 30, 0)},
      {Paths({"/B"})},
      {Move(0, 2, 0), Paths({"/P/A", "/B"})},
  };
  Run(fixture, paths);
  Values values = paths;
  for (const Values &step : steps) {
    Again(fixture, step);
    values.insert(values.end(), step.begin(), step.end());
    const std::string after = fixture.Text();
    // Also the entry of the undo stack.
    if (fixture.stack.CanUndo()) {
      fixture.Undo();
      TF_AXIOM(fixture.Text() == before);
      fixture.Redo();
      TF_AXIOM(fixture.Text() == after);
      fixture.Undo();
    }
    TF_AXIOM(fixture.Text() == before);
    Run(fixture, values);
    TF_AXIOM(fixture.Text() == after);
    // Go on with an action that got the values one by one.
    fixture.Undo();
    Run(fixture, paths);
    for (auto it = values.begin() + 1; it != values.end(); ++it) {
      Again(fixture, {*it});
    }
    TF_AXIOM(fixture.Text() == after);
  }
  TF_AXIOM(fixture.stack.GetSize() == 1);
}

void TestAnimated() {
  const Fixture fixture;
  fixture.Define("/A").AddTranslateOp().Set(GfVec3d(1, 0, 0));
  fixture.Define("/B").AddTranslateOp().Set(GfVec3d(1, 0, 0), 1.0);
  CheckFails(fixture, {Paths({"/A", "/B"}), Move(1, 0, 0)}, "/B is animated");
  auto primC = fixture.Define("/C").AddRotateXOp();
  const TsSpline spline(TfType::Find<float>());
  TF_AXIOM(primC.GetAttr().SetSpline(spline));
  CheckFails(fixture, {Paths({"/C"})}, "/C is animated");
}

// The prims that are ignored.
void TestIgnored() {
  const Fixture fixture;
  fixture.Define("/A").AddTranslateOp().Set(GfVec3d(0, 0, 0));
  fixture.Define("/A/Child").AddTranslateOp().Set(GfVec3d(0, 0, 0));
  TF_AXIOM(UsdGeomScope::Define(fixture.stage, SdfPath("/Scope")));
  fixture.Define("/Scope/Child").AddTranslateOp();
  fixture.Define("/Off").GetPrim().SetActive(false);
  fixture.Define("/Flat").AddScaleOp().Set(GfVec3f(0, 1, 1));
  fixture.Define("/Flat/Child").AddTranslateOp();
  fixture.Define("/Source/Child").AddTranslateOp();
  const UsdPrim instance = fixture.stage->DefinePrim(SdfPath("/Instance"));
  TF_AXIOM(instance.GetReferences().AddInternalReference(SdfPath("/Source")));
  instance.SetInstanceable(true);

  CheckFails(fixture,
             {Paths({"/Scope", "/Off", "/Missing", "/Instance/Child",
                     "/Flat/Child", "/"}),
              Move(1, 0, 0)},
             "no prim");
  CheckFails(fixture, {}, "no prim");
  Run(fixture, {Paths({"/A/Child", "/A", "/Scope", "/Scope/Child", "/Off"}),
                Move(1, 0, 0)});
  TF_AXIOM(Attribute(fixture.Prim("/A"), "xformOp:translate") ==
           GfVec3d(1, 0, 0));
  TF_AXIOM(Attribute(fixture.Prim("/A/Child"), "xformOp:translate") ==
           GfVec3d(0, 0, 0));
  // A Scope has no transform, so its child moves by itself.
  TF_AXIOM(Attribute(fixture.Prim("/Scope/Child"), "xformOp:translate") ==
           GfVec3d(1, 0, 0));
}

void TestLocked() {
  const Fixture fixture;
  fixture.Define("/A").AddTranslateOp();
  const Values values{Paths({"/A"}), Move(1, 0, 0)};
  fixture.stage->GetRootLayer()->SetPermissionToEdit(false);
  CheckFails(fixture, values, "cannot be edited");

  // Also the active action.
  fixture.stage->GetRootLayer()->SetPermissionToEdit(true);
  Run(fixture, values);
  fixture.stage->GetRootLayer()->SetPermissionToEdit(false);
  const std::string before = fixture.Text();
  const TfErrorMark mark;
  const ActionResult result = fixture.actions.RunActiveAction();
  TF_AXIOM(result == ActionStatus::Failed);
  TF_AXIOM(result.message.find("cannot be edited") != std::string::npos);
  mark.Clear();
  TF_AXIOM(fixture.Text() == before);
}

// A layer stronger than the edit target sets the transform: the edit would have
// no effect, so it fails.
void TestStrongerLayer() {
  const Fixture fixture;
  auto primA = fixture.Define("/A");
  primA.AddTranslateOp().Set(GfVec3d(1, 0, 0));
  auto primB = fixture.Define("/B");
  primB.AddTranslateOp().Set(GfVec3d(1, 0, 0));
  const SdfLayerRefPtr weak = SdfLayer::CreateAnonymous();
  fixture.stage->GetRootLayer()->InsertSubLayerPath(weak->GetIdentifier());
  fixture.stage->SetEditTarget(weak);
  const auto text = [&weak] {
    std::string layer;
    TF_AXIOM(weak->ExportToString(&layer));
    return layer;
  };
  const std::string before = text();
  // The value of the translation.
  CheckFails(fixture, {Paths({"/A"}), Move(1, 0, 0)},
             "a stronger layer sets the transform of /A");
  // The order of the ops: the new rotate op is not in the stronger one.
  CheckFails(fixture, {Paths({"/B"}), Rotate(0, 0, 40)},
             "a stronger layer sets the transform of /B");
  // What the edits wrote there is gone.
  TF_AXIOM(text() == before);
}

// An edit from outside removes the sublayer of the last edit.
void TestLeftLayer() {
  const Fixture fixture;
  const SdfLayerHandle root = fixture.stage->GetRootLayer();
  // No op in the root layer: it would be stronger than the sublayer.
  TF_AXIOM(fixture.Define("/A"));
  const SdfLayerRefPtr sub = SdfLayer::CreateAnonymous();
  root->InsertSubLayerPath(sub->GetIdentifier());
  fixture.stage->SetEditTarget(sub);
  Run(fixture, {Paths({"/A"}), Rotate(0, 0, 1)});
  root->RemoveSubLayerPath(0);
  fixture.stage->SetEditTarget(root);
  const TfErrorMark mark;
  const ActionResult result = fixture.actions.RunActiveAction();
  TF_AXIOM(result == ActionStatus::Failed);
  TF_AXIOM(result.message.find("left the stage") != std::string::npos);
  mark.Clear();
}

// Muting destroys a layer that only the stage holds. When it was the edit
// target, the target has no layer.
void TestDestroyedLayer() {
  const Fixture fixture;
  TF_AXIOM(fixture.Define("/A"));
  std::string identifier;
  {
    const SdfLayerRefPtr sub = SdfLayer::CreateAnonymous(".usda");
    identifier = sub->GetIdentifier();
    fixture.stage->GetRootLayer()->InsertSubLayerPath(identifier);
    fixture.stage->SetEditTarget(UsdEditTarget(sub));
  }
  fixture.stage->MuteLayer(identifier);
  TF_AXIOM(!fixture.stage->GetEditTarget().GetLayer());
  CheckFails(fixture, {Paths({"/A"}), Move(1, 0, 0)},
             "the layer of the edit target is gone");
}

// A muted layer that something else holds.
void TestMutedLayer() {
  const Fixture fixture;
  TF_AXIOM(fixture.Define("/A"));
  const SdfLayerRefPtr sub = SdfLayer::CreateAnonymous(".usda");
  fixture.stage->GetRootLayer()->InsertSubLayerPath(sub->GetIdentifier());
  fixture.stage->SetEditTarget(UsdEditTarget(sub));
  fixture.stage->MuteLayer(sub->GetIdentifier());
  CheckFails(fixture, {Paths({"/A"}), Move(1, 0, 0)},
             "the layer of the edit target is muted");
}

// An edit from outside removes a prim between two steps of a drag.
void TestRemovedPrim() {
  const Fixture fixture;
  TF_AXIOM(fixture.Define("/P/A"));
  Run(fixture, {Paths({"/P/A"}), Move(1, 0, 0)});
  TF_AXIOM(fixture.Prim("/P").SetActive(false));
  const std::string before = fixture.Text();
  const TfErrorMark mark;
  const ActionResult result = fixture.actions.RunActiveAction();
  TF_AXIOM(result == ActionStatus::Failed);
  TF_AXIOM(result.message.find("cannot change /P/A") != std::string::npos);
  mark.Clear();
  TF_AXIOM(fixture.Text() == before);
}

// The edit target cannot hold the prim, or an op cannot be written.
void TestCannotWrite() {
  const Fixture fixture;
  const SdfLayerRefPtr asset = SdfLayer::CreateAnonymous(".usda");
  TF_AXIOM(asset->ImportFromString(
      "#usda 1.0\n(defaultPrim = \"A\")\ndef \"A\" {}\n"));
  const UsdPrim prim = fixture.stage->DefinePrim(SdfPath("/R"));
  TF_AXIOM(prim.GetReferences().AddReference(asset->GetIdentifier()));
  auto primA = fixture.Define("/A");
  primA.AddTranslateOp();
  const PcpNodeRef node =
      *prim.GetPrimIndex().GetRootNode().GetChildrenRange().first;
  fixture.stage->SetEditTarget(UsdEditTarget(asset, node));
  CheckFails(fixture, {Paths({"/A"}), Move(1, 0, 0)}, "cannot hold /A");

  fixture.stage->SetEditTarget(fixture.stage->GetRootLayer());
  // An attribute with the name of an op, which is not one.
  auto primB = fixture.Define("/B");
  primB.AddRotateZOp().Set(1.0F);
  TF_AXIOM(primB.GetPrim().CreateAttribute(TfToken("xformOp:translate"),
                                           SdfValueTypeNames->String));
  CheckFails(fixture, {Paths({"/A", "/B"}), Move(1, 0, 0)}, "cannot change /B");
}

// Where the Transform tool puts its gizmo.
void TestTarget() {
  const Fixture fixture;
  TF_AXIOM(!ED_NS::ReadTransformTarget(fixture.stage));
  // A Scope cannot be edited.
  TF_AXIOM(fixture.stage->DefinePrim(SdfPath("/Scope"), TfToken("Scope")));
  fixture.Select({"/Scope"});
  TF_AXIOM(!ED_NS::ReadTransformTarget(fixture.stage));

  // With one prim: its pivot, its axes, and its values.
  const UsdGeomXform one = fixture.Define("/One");
  const UsdGeomXformCommonAPI api(one.GetPrim());
  TF_AXIOM(api.SetTranslate(GfVec3d(1, 2, 3)));
  TF_AXIOM(api.SetPivot(GfVec3f(1, 0, 0)));
  TF_AXIOM(api.SetRotate(GfVec3f(0, 0, 90)));
  TF_AXIOM(api.SetScale(GfVec3f(2, 2, 2)));
  fixture.Select({"/One"});
  auto target = ED_NS::ReadTransformTarget(fixture.stage);
  TF_AXIOM(target && target.value_or(ED_NS::TransformTarget{}).prims ==
                         SdfPathVector{SdfPath("/One")});
  TF_AXIOM(
      Near(target.value_or(ED_NS::TransformTarget{}).center, GfVec3d(2, 2, 3)));
  TF_AXIOM(Near(target.value_or(ED_NS::TransformTarget{}).axes[0],
                GfVec3d(0, 1, 0)));
  TF_AXIOM(Near(target.value_or(ED_NS::TransformTarget{}).axes[1],
                GfVec3d(-1, 0, 0)));
  TF_AXIOM(Near(target.value_or(ED_NS::TransformTarget{}).translate,
                GfVec3d(1, 2, 3)));
  TF_AXIOM(Near(target.value_or(ED_NS::TransformTarget{}).rotate,
                GfVec3d(0, 0, 90)));
  TF_AXIOM(
      Near(target.value_or(ED_NS::TransformTarget{}).scale, GfVec3d(2, 2, 2)));

  // With several: the average of the pivots, and the axes of the world. An
  // animated prim counts: the action refuses it, with the reason.
  const UsdGeomXform two = fixture.Define("/Two");
  TF_AXIOM(two.AddTranslateOp().Set(GfVec3d(4, 0, 1), UsdTimeCode(1)));
  fixture.Select({"/Two"});
  target = ED_NS::ReadTransformTarget(fixture.stage);
  TF_AXIOM(target &&
           target.value_or(ED_NS::TransformTarget{}).prims.size() == 2);
  TF_AXIOM(Near(target.value_or(ED_NS::TransformTarget{}).center,
                GfVec3d(1, 1, 1.5)));
  TF_AXIOM(target.value_or(ED_NS::TransformTarget{}).axes[0] ==
           GfVec3d(1, 0, 0));
}

} // namespace

int main() {
  const TfErrorMark mark;
  TestMove();
  TestRotateOne();
  TestOrderAndScale();
  TestSeveral();
  TestSkewedParent();
  TestBake();
  TestPrecision();
  TestShear();
  TestSameAsNew();
  TestAnimated();
  TestIgnored();
  TestLocked();
  TestStrongerLayer();
  TestLeftLayer();
  TestDestroyedLayer();
  TestMutedLayer();
  TestRemovedPrim();
  TestCannotWrite();
  TestTarget();
  TF_AXIOM(mark.IsClean());
}

// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
