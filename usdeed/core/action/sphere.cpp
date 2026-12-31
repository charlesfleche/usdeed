// The default check level of cppcheck does not follow all the branches of this
// file. It reports this as a finding, which fails tools/check.sh.
// cppcheck-suppress-file normalCheckLevelMaxBranches

#include "usdeed/core/action/sphere.h"
#include "usdeed/core/context/stage.h"

#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/parameter.h>
#include <usdeed/base/action/registry.h>
#include <usdeed/base/context/context.h>

#include <pxr/base/gf/vec3d.h>
#include <pxr/base/tf/staticTokens.h>
#include <pxr/base/tf/type.h>
#include <pxr/base/vt/types.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>
#include <pxr/usd/sdf/attributeSpec.h>
#include <pxr/usd/sdf/changeBlock.h>
#include <pxr/usd/sdf/declareHandles.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/sdf/primSpec.h>
#include <pxr/usd/sdf/schema.h>
#include <pxr/usd/sdf/types.h>
#include <pxr/usd/usd/common.h>
#include <pxr/usd/usd/editContext.h>
#include <pxr/usd/usd/editTarget.h>
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usd/stage.h>
#include <pxr/usd/usdGeom/sphere.h>
#include <pxr/usd/usdGeom/tokens.h>
#include <pxr/usd/usdGeom/xformOp.h>

#include <algorithm>
#include <cstddef>
#include <random>
#include <string>
#include <utility>
#include <vector>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

// The macro of OpenUSD declares it so.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
TF_DEFINE_PUBLIC_TOKENS(SphereTokens, (radius)(position)(number)(seed));

namespace {

constexpr double DefaultRadius = 0.5;
constexpr double SmallRadius = 0.1;
constexpr double LargeRadius = 5.0;
constexpr int DefaultNumber = 100;
constexpr int LargeNumber = 1'000;
constexpr int MaxNumber = 100'000;
constexpr const char *LeftStage = "the layer of the spheres left the stage";

[[nodiscard]] ParameterDescription RadiusParameter() {
  return {.name = SphereTokens->radius,
          .text = "Radius",
          .defaultValue = VtValue(DefaultRadius),
          .soft = {.min = SmallRadius, .max = LargeRadius},
          .hard = {.min = 0.0}};
}

[[nodiscard]] GfVec3d RandomPosition(std::mt19937 &rng) {
  constexpr double max = 5.0;
  std::uniform_real_distribution<double> distance(-max, max);
  // In this order: the order of the arguments of a call is not defined.
  const double first = distance(rng);
  const double second = distance(rng);
  const double third = distance(rng);
  return {first, second, third};
}

// The first root prim "/Sphere<i>", from `index`, that the stage does not have.
// It reads the stage, not a counter: an undo frees a name, and a file can have
// one. `index` is then the next one to try.
[[nodiscard]] SdfPath FreeSpherePath(const UsdStageWeakPtr &stage, int &index) {
  for (;;) {
    SdfPath path("/Sphere" + std::to_string(index++));
    if (!stage->GetPrimAtPath(path)) {
      return path;
    }
  }
}

// A sphere as AddSphereAction makes it, with Sdf only: in an SdfChangeBlock the
// stage does not see the edits.
void DefineSphere(const SdfLayerHandle &layer, const SdfPath &path,
                  double radius, const GfVec3d &position) {
  const auto prim = SdfCreatePrimInLayer(layer, path);
  prim->SetSpecifier(SdfSpecifierDef);
  prim->SetTypeName(UsdGeomTokens->Sphere);
  SdfAttributeSpec::New(prim, UsdGeomTokens->radius, SdfValueTypeNames->Double)
      ->SetDefaultValue(VtValue(radius));
  const TfToken translate =
      UsdGeomXformOp::GetOpName(UsdGeomXformOp::TypeTranslate);
  SdfAttributeSpec::New(prim, translate, SdfValueTypeNames->Double3)
      ->SetDefaultValue(VtValue(position));
  SdfAttributeSpec::New(prim, UsdGeomTokens->xformOpOrder,
                        SdfValueTypeNames->TokenArray, SdfVariabilityUniform)
      ->SetDefaultValue(VtValue(VtTokenArray{translate}));
}

} // namespace

class AddSphereAction final : public ActionBase {
public:
  AddSphereAction() {
    AddParameter(RadiusParameter());
    // Random by default.
    AddParameter({.name = SphereTokens->position,
                  .text = "Position",
                  .type = TfType::Find<GfVec3d>()});
  }
  [[nodiscard]] static bool CanExecute(Context & /*ctx*/) { return true; }
  ActionResult Execute(Context &ctx) override;

private:
  // The sphere that Execute() made, and where.
  SdfPath _path;
  UsdEditTarget _target;
};

ActionResult AddSphereAction::Execute(Context &ctx) {
  if (FindParameter(SphereTokens->position)->GetValue().IsEmpty()) {
    std::mt19937 rng(std::random_device{}());
    SetParameter(SphereTokens->position, VtValue(RandomPosition(rng)));
  }
  const auto stage = GetValidStage(ctx);
  SdfPath path = _path;
  // The sphere stays where it was made, also when the edit target changes.
  const UsdEditTarget target =
      path.IsEmpty() ? stage->GetEditTarget() : _target;
  // An edit from outside can remove the layer of the sphere.
  if (!path.IsEmpty() && !stage->HasLocalLayer(target.GetLayer())) {
    return {.status = ActionStatus::Failed, .message = LeftStage};
  }
  // Set() returns true there for a spec that exists, and only posts an error.
  if (!path.IsEmpty() && !target.GetLayer()->PermissionToEdit()) {
    return {.status = ActionStatus::Failed,
            .message = "the layer of the edit target cannot be edited"};
  }
  const UsdEditContext context(stage, target);
  if (path.IsEmpty()) {
    int index = 1;
    path = FreeSpherePath(stage, index);
    auto sphere = UsdGeomSphere::Define(stage, path);
    // The edit target can be unable to hold this path.
    if (!sphere) {
      return {.status = ActionStatus::Failed,
              .message =
                  "cannot define " + path.GetString() + " at the edit target"};
    }
    sphere.CreateRadiusAttr();
    sphere.AddTranslateOp();
  }
  const UsdPrim prim = stage->GetPrimAtPath(path);
  const bool set = prim.GetAttribute(UsdGeomTokens->radius)
                       .Set(FindParameter(SphereTokens->radius)->GetValue()) &&
                   prim.GetAttribute(UsdGeomXformOp::GetOpName(
                                         UsdGeomXformOp::TypeTranslate))
                       .Set(FindParameter(SphereTokens->position)->GetValue());
  if (!set) {
    return {.status = ActionStatus::Failed,
            .message = "cannot change " + path.GetString()};
  }
  _path = path;
  _target = target;
  return {.status = ActionStatus::Adjustable};
}

class AddManySpheresAction final : public ActionBase {
public:
  AddManySpheresAction() {
    AddParameter(RadiusParameter());
    AddParameter({.name = SphereTokens->number,
                  .text = "Number",
                  .defaultValue = VtValue(DefaultNumber),
                  .soft = {.min = 1, .max = LargeNumber},
                  .hard = {.min = 0, .max = MaxNumber}});
    // Random by default.
    AddParameter({.name = SphereTokens->seed,
                  .text = "Seed",
                  .type = TfType::Find<int>()});
  }
  [[nodiscard]] static bool CanExecute(Context & /*ctx*/) { return true; }
  ActionResult Execute(Context &ctx) override;

private:
  // The specs of the spheres that Execute() made, and where.
  std::vector<SdfPath> _paths;
  UsdEditTarget _target;
};

ActionResult AddManySpheresAction::Execute(Context &ctx) {
  if (FindParameter(SphereTokens->seed)->GetValue().IsEmpty()) {
    SetParameter(SphereTokens->seed,
                 VtValue(static_cast<int>(std::random_device{}())));
  }
  const auto count = static_cast<std::size_t>(Get<int>(SphereTokens->number));
  const double radius = Get<double>(SphereTokens->radius);
  const auto stage = GetValidStage(ctx);
  // The spheres that are there stay where they were made.
  const UsdEditTarget target =
      _paths.empty() ? stage->GetEditTarget() : _target;
  const SdfLayerHandle &layer = target.GetLayer();
  if (!_paths.empty() && !stage->HasLocalLayer(layer)) {
    return {.status = ActionStatus::Failed, .message = LeftStage};
  }
  // The stage does not see a muted layer: the names that are free there can be
  // taken in it. The layer is null when the muting destroyed it.
  if (!layer || stage->IsLayerMuted(layer->GetIdentifier())) {
    return {.status = ActionStatus::Failed,
            .message = "the layer of the edit target is muted"};
  }
  // Sdf makes no spec there: SdfCreatePrimInLayer() would return null.
  if (!layer->PermissionToEdit()) {
    return {.status = ActionStatus::Failed,
            .message = "the layer of the edit target cannot be edited"};
  }
  // All the names before the block: the stage must be up to date. The spheres
  // that are there keep theirs, and the new ones take the next free ones.
  const std::size_t kept = std::min(count, _paths.size());
  std::vector<SdfPath> paths(
      _paths.begin(), _paths.begin() + static_cast<std::ptrdiff_t>(kept));
  paths.reserve(count);
  int index = 1;
  while (paths.size() < count) {
    paths.push_back(target.MapToSpecPath(FreeSpherePath(stage, index)));
    // The edit target can be unable to hold this path.
    if (paths.back().IsEmpty()) {
      return {.status = ActionStatus::Failed,
              .message = "the edit target cannot hold new root prims"};
    }
  }

  std::mt19937 rng(
      static_cast<std::mt19937::result_type>(Get<int>(SphereTokens->seed)));
  const SdfChangeBlock block;
  // shortcut: each removal reads all the root prims, so a much smaller number
  // is slow with many thousands of spheres. Remove them in one edit then.
  for (std::size_t i = _paths.size(); i > kept; --i) {
    const SdfPrimSpecHandle prim = layer->GetPrimAtPath(_paths[i - 1]);
    prim->GetRealNameParent()->RemoveNameChild(prim);
  }
  const TfToken translate =
      UsdGeomXformOp::GetOpName(UsdGeomXformOp::TypeTranslate);
  for (std::size_t i = 0; i < paths.size(); ++i) {
    const GfVec3d position = RandomPosition(rng);
    if (i >= kept) {
      DefineSphere(layer, paths[i], radius, position);
      continue;
    }
    layer->SetField(paths[i].AppendProperty(UsdGeomTokens->radius),
                    SdfFieldKeys->Default, VtValue(radius));
    layer->SetField(paths[i].AppendProperty(translate), SdfFieldKeys->Default,
                    VtValue(position));
  }
  _paths = std::move(paths);
  _target = target;
  return {.status = ActionStatus::Adjustable};
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_ACTION(ED_NS::AddManySpheresAction)
REGISTER_ACTION(ED_NS::AddSphereAction)
