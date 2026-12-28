#include "usdeed/core/context/stage.h"

#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/registry.h>
#include <usdeed/base/context/context.h>

#include <pxr/base/gf/vec3d.h>
#include <pxr/base/tf/token.h>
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

#include <random>
#include <string>
#include <vector>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

namespace {

constexpr double Radius = 0.5;

[[nodiscard]] GfVec3d RandomPosition() {
  constexpr double max = 5.0;
  thread_local static std::mt19937 rng(std::random_device{}());
  thread_local static std::uniform_real_distribution<double> distance(-max,
                                                                      max);
  return {distance(rng), distance(rng), distance(rng)};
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
void DefineSphere(const SdfLayerHandle &layer, const SdfPath &path) {
  const auto prim = SdfCreatePrimInLayer(layer, path);
  prim->SetSpecifier(SdfSpecifierDef);
  prim->SetTypeName(UsdGeomTokens->Sphere);
  SdfAttributeSpec::New(prim, UsdGeomTokens->radius, SdfValueTypeNames->Double)
      ->SetDefaultValue(VtValue(Radius));
  const TfToken translate =
      UsdGeomXformOp::GetOpName(UsdGeomXformOp::TypeTranslate);
  SdfAttributeSpec::New(prim, translate, SdfValueTypeNames->Double3)
      ->SetDefaultValue(VtValue(RandomPosition()));
  SdfAttributeSpec::New(prim, UsdGeomTokens->xformOpOrder,
                        SdfValueTypeNames->TokenArray, SdfVariabilityUniform)
      ->SetDefaultValue(VtValue(VtTokenArray{translate}));
}

} // namespace

class AddSphereAction final : public ActionBase {
public:
  ActionResult Execute(Context &ctx, const Parameters &params) override;
};

ActionResult AddSphereAction::Execute(Context &ctx,
                                      const Parameters & /*params*/) {
  const auto stage = GetValidStage(ctx);
  int index = 1;
  auto sphere = UsdGeomSphere::Define(stage, FreeSpherePath(stage, index));
  // The edit target can be unable to hold this path.
  if (!sphere) {
    return ActionResult::Failed;
  }
  sphere.CreateRadiusAttr(VtValue(Radius));
  sphere.AddTranslateOp().Set(RandomPosition());
  return ActionResult::Success;
}

class AddManySpheresAction final : public ActionBase {
public:
  ActionResult Execute(Context &ctx, const Parameters &params) override;
};

ActionResult AddManySpheresAction::Execute(Context &ctx,
                                           const Parameters & /*params*/) {
  constexpr int count = 100;
  const auto stage = GetValidStage(ctx);
  const UsdEditTarget &target = stage->GetEditTarget();
  // Sdf makes no spec there: SdfCreatePrimInLayer() would return null.
  if (!target.GetLayer()->PermissionToEdit()) {
    return ActionResult::Failed;
  }
  // All the names before the block: the stage must be up to date.
  std::vector<SdfPath> paths;
  paths.reserve(count);
  int index = 1;
  for (int i = 0; i < count; ++i) {
    paths.push_back(target.MapToSpecPath(FreeSpherePath(stage, index)));
    // The edit target can be unable to hold this path.
    if (paths.back().IsEmpty()) {
      return ActionResult::Failed;
    }
  }

  const SdfChangeBlock block;
  for (const SdfPath &path : paths) {
    DefineSphere(target.GetLayer(), path);
  }
  return ActionResult::Success;
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_ACTION(ED_NS::AddManySpheresAction)
REGISTER_ACTION(ED_NS::AddSphereAction)
