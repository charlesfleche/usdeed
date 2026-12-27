#include "usdeed/core/context/stage.h"

#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/registry.h>
#include <usdeed/base/context/context.h>

#include <pxr/base/gf/vec3d.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/usd/common.h>
#include <pxr/usd/usd/stage.h>
#include <pxr/usd/usdGeom/sphere.h>
#include <pxr/usd/usdGeom/xformOp.h>

#include <random>
#include <string>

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

} // namespace

class AddSphereAction final : public ActionBase {
public:
  ActionResult Execute(Context &ctx) override;
};

ActionResult AddSphereAction::Execute(Context &ctx) {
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

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_ACTION(ED_NS::AddSphereAction)
