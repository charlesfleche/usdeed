#include "usdeed/core/action/sphere.h"
#include "usdeed/core/context/stage.h"

#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/parameter.h>
#include <usdeed/base/action/registry.h>
#include <usdeed/base/context/context.h>

#include <pxr/base/gf/vec3d.h>
#include <pxr/base/tf/staticTokens.h>
#include <pxr/base/vt/types.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>
#include <pxr/usd/sdf/attributeSpec.h>
#include <pxr/usd/sdf/changeBlock.h>
#include <pxr/usd/sdf/declareHandles.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/sdf/primSpec.h>
#include <pxr/usd/sdf/types.h>
#include <pxr/usd/usd/common.h>
#include <pxr/usd/usd/editTarget.h>
#include <pxr/usd/usd/stage.h>
#include <pxr/usd/usdGeom/sphere.h>
#include <pxr/usd/usdGeom/tokens.h>
#include <pxr/usd/usdGeom/xformOp.h>

#include <cstddef>
#include <optional>
#include <random>
#include <string>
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

[[nodiscard]] Parameter RadiusParameter() {
  return {.name = SphereTokens->radius,
          .text = "Radius",
          .value = VtValue(DefaultRadius),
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
  [[nodiscard]] std::vector<Parameter> GetParameters() const override {
    return {RadiusParameter(),
            {.name = SphereTokens->position,
             .text = "Position",
             .value = VtValue(GfVec3d(0.0))}};
  }
  void Prepare(Context &ctx, Parameters &params) override;
  ActionResult Execute(Context &ctx, const Parameters &params) override;
  [[nodiscard]] std::optional<ActionResult>
  Update(Context &ctx, const Parameters &params) const override;

private:
  // The sphere that Execute() made.
  SdfPath _path;
};

void AddSphereAction::Prepare(Context & /*ctx*/, Parameters &params) {
  std::mt19937 rng(std::random_device{}());
  params.Set(SphereTokens->position, VtValue(RandomPosition(rng)));
}

ActionResult AddSphereAction::Execute(Context &ctx, const Parameters &params) {
  const auto stage = GetValidStage(ctx);
  int index = 1;
  _path = FreeSpherePath(stage, index);
  auto sphere = UsdGeomSphere::Define(stage, _path);
  // The edit target can be unable to hold this path.
  if (!sphere) {
    return ActionResult::Failed("cannot define " + _path.GetString() +
                                " at the edit target");
  }
  sphere.CreateRadiusAttr(params.GetValue(SphereTokens->radius));
  sphere.AddTranslateOp().Set(params.GetValue(SphereTokens->position));
  return ActionResult::Success();
}

// The same sphere, with the two attributes set again.
std::optional<ActionResult>
AddSphereAction::Update(Context &ctx, const Parameters &params) const {
  const UsdPrim prim = GetValidStage(ctx)->GetPrimAtPath(_path);
  const bool set = prim.GetAttribute(UsdGeomTokens->radius)
                       .Set(params.GetValue(SphereTokens->radius)) &&
                   prim.GetAttribute(UsdGeomXformOp::GetOpName(
                                         UsdGeomXformOp::TypeTranslate))
                       .Set(params.GetValue(SphereTokens->position));
  return set ? ActionResult::Success()
             : ActionResult::Failed("cannot change " + _path.GetString());
}

class AddManySpheresAction final : public ActionBase {
public:
  [[nodiscard]] std::vector<Parameter> GetParameters() const override {
    return {RadiusParameter(),
            {.name = SphereTokens->number,
             .text = "Number",
             .value = VtValue(DefaultNumber),
             .soft = {.min = 1, .max = LargeNumber},
             .hard = {.min = 0, .max = MaxNumber}},
            {.name = SphereTokens->seed, .text = "Seed", .value = VtValue(0)}};
  }
  void Prepare(Context &ctx, Parameters &params) override;
  ActionResult Execute(Context &ctx, const Parameters &params) override;
};

void AddManySpheresAction::Prepare(Context & /*ctx*/, Parameters &params) {
  params.Set(SphereTokens->seed,
             VtValue(static_cast<int>(std::random_device{}())));
}

ActionResult AddManySpheresAction::Execute(Context &ctx,
                                           const Parameters &params) {
  const int count = params.Get<int>(SphereTokens->number);
  const double radius = params.Get<double>(SphereTokens->radius);
  const auto stage = GetValidStage(ctx);
  const UsdEditTarget &target = stage->GetEditTarget();
  // Sdf makes no spec there: SdfCreatePrimInLayer() would return null.
  if (!target.GetLayer()->PermissionToEdit()) {
    return ActionResult::Failed(
        "the layer of the edit target cannot be edited");
  }
  // All the names before the block: the stage must be up to date.
  std::vector<SdfPath> paths;
  paths.reserve(static_cast<std::size_t>(count));
  int index = 1;
  for (int i = 0; i < count; ++i) {
    paths.push_back(target.MapToSpecPath(FreeSpherePath(stage, index)));
    // The edit target can be unable to hold this path.
    if (paths.back().IsEmpty()) {
      return ActionResult::Failed("the edit target cannot hold new root prims");
    }
  }

  std::mt19937 rng(static_cast<std::mt19937::result_type>(
      params.Get<int>(SphereTokens->seed)));
  const SdfChangeBlock block;
  for (const SdfPath &path : paths) {
    DefineSphere(target.GetLayer(), path, radius, RandomPosition(rng));
  }
  return ActionResult::Success();
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_ACTION(ED_NS::AddManySpheresAction)
REGISTER_ACTION(ED_NS::AddSphereAction)
