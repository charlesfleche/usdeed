#include "usdeed/ed.h"
#include <pxr/base/tf/token.h>
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/registry.h>
#include <usdeed/base/context/context.h>

#include "usdeed/core/context/stage.h"

#include <pxr/base/gf/transform.h>
#include <pxr/pxr.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/usdGeom/cylinder_1.h>

#include <atomic>
#include <random>
#include <string>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

class CylinderAction final : public ActionBase {
public:
  [[nodiscard]] static bool CanExecute(Context & /*ctx*/) { return true; }
  ActionResult Execute(Context &ctx) override;
};

namespace {

[[nodiscard]] GfMatrix4d RandomTransform() {
  constexpr double maxTranslation = 2.0;
  constexpr double maxAngle = 180.0;
  constexpr double minScale = 0.5;
  constexpr double maxScale = .75;

  thread_local static std::mt19937 rng(std::random_device{}());
  thread_local static std::uniform_real_distribution<double> posDist(
      -maxTranslation, maxTranslation);
  thread_local static std::uniform_real_distribution<double> rotDist(-maxAngle,
                                                                     maxAngle);
  thread_local static std::uniform_real_distribution<double> scaleDist(
      minScale, maxScale);

  GfTransform transform;

  transform.SetTranslation(GfVec3d(posDist(rng), posDist(rng), posDist(rng)));

  transform.SetRotation(GfRotation(
      GfVec3d(rotDist(rng), rotDist(rng), rotDist(rng)).GetNormalized(),
      rotDist(rng) // angle in degrees
      ));

  transform.SetScale(GfVec3d(scaleDist(rng)));

  return transform.GetMatrix();
}

[[nodiscard]] unsigned int NextIndex() {
  static std::atomic<unsigned int> idx{1};
  return idx.fetch_add(1);
}

} // namespace

ActionResult CylinderAction::Execute(Context &ctx) {
  thread_local static std::mt19937 rng(std::random_device{}());
  constexpr unsigned int minCylinders = 3;
  constexpr unsigned int maxCylinders = 7;
  thread_local static std::uniform_int_distribution<unsigned int> count(
      minCylinders, maxCylinders);

  const auto cylinderCount = count(rng);
  for (unsigned int i = 0; i < cylinderCount; ++i) {
    const auto path = SdfPath::AbsoluteRootPath().AppendChild(
        TfToken("Cylinder" + std::to_string(NextIndex())));
    auto cyl = UsdGeomCylinder_1::Define(GetValidStage(ctx), path);
    // The layer of the edit target can refuse the edit.
    if (!cyl) {
      return {.status = ActionStatus::Failed,
              .message =
                  "cannot define " + path.GetString() + " at the edit target"};
    }

    cyl.AddTransformOp().Set(RandomTransform());
  }
  return {.status = ActionStatus::Done};
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_ACTION(ED_NS::CylinderAction)
