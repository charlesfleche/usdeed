#include <pxr/base/tf/token.h>
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/registry.h>
#include <usdeed/base/context/context.h>

#include "usdeed/core/context/stage.h"

#include <pxr/base/gf/transform.h>
#include <pxr/base/tf/diagnostic.h>
#include <pxr/base/tf/stringUtils.h>
#include <pxr/usd/sdf/changeBlock.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/usd/editContext.h>
#include <pxr/usd/usdGeom/cylinder_1.h>

#include <atomic>
#include <random>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

class CylinderAction : public ActionBase {
public:
  void Execute(Context &) override;
};

static GfMatrix4d _RandomTransform() {
  thread_local static std::mt19937 rng(std::random_device{}());
  thread_local static std::uniform_real_distribution<double> posDist(-2.0, 2.0);
  thread_local static std::uniform_real_distribution<double> rotDist(-180.0,
                                                                     180.0);
  thread_local static std::uniform_real_distribution<double> scaleDist(0.5,
                                                                       .75);

  GfTransform transform;

  transform.SetTranslation(GfVec3d(posDist(rng), posDist(rng), posDist(rng)));

  transform.SetRotation(GfRotation(
      GfVec3d(rotDist(rng), rotDist(rng), rotDist(rng)).GetNormalized(),
      rotDist(rng) // angle in degrees
      ));

  transform.SetScale(GfVec3d(scaleDist(rng)));

  return transform.GetMatrix();
}

static unsigned int _NextIndex() {
  static std::atomic<unsigned int> idx{1};
  return idx.fetch_add(1);
}

void CylinderAction::Execute(Context &ctx) {
  thread_local static std::mt19937 rng(std::random_device{}());
  thread_local static std::uniform_int_distribution<uint> count(3, 7);

  const auto c = count(rng);
  for (uint i = 0; i < c; ++i) {
    const auto path = SdfPath::AbsoluteRootPath().AppendChild(
        TfToken(TfStringPrintf("Cylinder%u", _NextIndex())));
    auto cyl = UsdGeomCylinder_1::Define(GetValidStage(ctx), path);
    TF_AXIOM(cyl);

    cyl.AddTransformOp().Set(_RandomTransform());
  }
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_ACTION(ED_NS::CylinderAction)
