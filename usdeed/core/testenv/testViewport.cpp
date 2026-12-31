// What a tool gets from the viewport: the mouse, the pick, and its meshes for
// Hydra. No window.

#include "usdeed/core/context/viewport.h"
#include "usdeed/ed.h"
#include <usdeed/base/context/context.h>

#include <pxr/base/gf/frustum.h>
#include <pxr/base/gf/matrix4d.h>
#include <pxr/base/gf/ray.h>
#include <pxr/base/gf/vec2d.h>
#include <pxr/base/gf/vec2i.h>
#include <pxr/base/gf/vec3d.h>
#include <pxr/base/gf/vec3f.h>
#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/errorMark.h>
#include <pxr/base/vt/value.h>
#include <pxr/imaging/hd/dataSource.h>
#include <pxr/imaging/hd/primOriginSchema.h>
#include <pxr/imaging/hd/sceneIndex.h>
#include <pxr/imaging/hd/sceneIndexObserver.h>
#include <pxr/imaging/hd/tokens.h>
#include <pxr/imaging/hd/xformSchema.h>
#include <pxr/pxr.h>
#include <pxr/usd/sdf/path.h>

#include <optional>
#include <vector>

PXR_NAMESPACE_USING_DIRECTIVE

// The numbers are the values of the tests.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// What a scene index tells its readers.
class Notices final : public HdSceneIndexObserver {
public:
  void PrimsAdded(const HdSceneIndexBase & /*sender*/,
                  const AddedPrimEntries &entries) override {
    added += static_cast<int>(entries.size());
  }
  void PrimsRemoved(const HdSceneIndexBase & /*sender*/,
                    const RemovedPrimEntries &entries) override {
    removed += static_cast<int>(entries.size());
  }
  void PrimsDirtied(const HdSceneIndexBase & /*sender*/,
                    const DirtiedPrimEntries &entries) override {
    for (const auto &entry : entries) {
      TF_AXIOM(
          entry.dirtyLocators.Contains(HdXformSchema::GetDefaultLocator()));
      ++dirtied;
    }
  }
  void PrimsRenamed(const HdSceneIndexBase & /*sender*/,
                    const RenamedPrimEntries & /*entries*/) override {
    TF_AXIOM(false);
  }

  // The tests read them.
  // NOLINTBEGIN(misc-non-private-member-variables-in-classes)
  int added = 0;
  int removed = 0;
  int dirtied = 0;
  // NOLINTEND(misc-non-private-member-variables-in-classes)
};

// A triangle in the plane z = 0.
[[nodiscard]] ED_NS::ToolMesh Triangle() {
  ED_NS::ToolMesh mesh;
  mesh.points = {GfVec3f(-1.01F, -1.01F, 0), GfVec3f(1.01F, -1.01F, 0),
                 GfVec3f(1.01F, 1.01F, 0)};
  mesh.faceVertexCounts = {3};
  mesh.faceVertexIndices = {0, 1, 2};
  return mesh;
}

[[nodiscard]] GfMatrix4d Translation(double alongX, double alongY,
                                     double alongZ) {
  return GfMatrix4d().SetTranslate(GfVec3d(alongX, alongY, alongZ));
}

[[nodiscard]] GfMatrix4d Xform(const HdSceneIndexPrim &prim) {
  return HdXformSchema::GetFromParent(prim.dataSource)
      .GetMatrix()
      ->GetTypedValue(0);
}

void TestPrims() {
  ED_NS::Context ctx;
  auto &viewport = ctx.Get<ED_NS::ViewportState>();
  const auto &scene = viewport.GetSceneIndex();
  Notices notices;
  scene->AddObserver(HdSceneIndexObserverPtr(&notices));
  const SdfPath path("/Tool/Triangle");
  auto mesh = Triangle();

  TF_AXIOM(!viewport.HasMeshes());
  viewport.SetMesh(path, mesh);
  TF_AXIOM(viewport.HasMeshes());
  TF_AXIOM(notices.added == 1);
  const HdSceneIndexPrim prim = scene->GetPrim(path);
  TF_AXIOM(prim.primType == HdPrimTypeTokens->mesh);
  // A pick returns this path.
  TF_AXIOM(HdPrimOriginSchema::GetFromParent(prim.dataSource)
               .GetOriginPath(HdPrimOriginSchemaTokens->scenePath) == path);

  // The same data: the prim does not change.
  viewport.SetMesh(path, mesh);
  TF_AXIOM(notices.added == 1 && notices.dirtied == 0);

  // A new matrix: the same prim, with a new matrix.
  mesh.matrix = Translation(1, 2, 3);
  viewport.SetMesh(path, mesh);
  TF_AXIOM(notices.added == 1 && notices.dirtied == 1);
  TF_AXIOM(scene->GetPrim(path).dataSource == prim.dataSource);
  TF_AXIOM(Xform(prim) == mesh.matrix);
  const VtValue value =
      HdXformSchema::GetFromParent(prim.dataSource).GetMatrix()->GetValue(0);
  TF_AXIOM(value.Get<GfMatrix4d>() == mesh.matrix);
  std::vector<HdSampledDataSource::Time> times;
  TF_AXIOM(!HdXformSchema::GetFromParent(prim.dataSource)
                .GetMatrix()
                ->GetContributingSampleTimesForInterval(0, 1, &times));

  // An other color: a new prim.
  mesh.color = GfVec3f(1, 0, 0);
  viewport.SetMesh(path, mesh);
  TF_AXIOM(notices.added == 2 && notices.dirtied == 1);
  TF_AXIOM(Xform(scene->GetPrim(path)) == mesh.matrix);

  viewport.ClearMeshes();
  TF_AXIOM(!viewport.HasMeshes());
  TF_AXIOM(notices.removed == 1);
  TF_AXIOM(!scene->GetPrim(path).dataSource);
  scene->RemoveObserver(HdSceneIndexObserverPtr(&notices));
}

// An image of 100 x 100 pixels, seen from z = 5: at z = 0, it goes from -5 to 5
// in x and y.
void TestRect() {
  ED_NS::Context ctx;
  auto &viewport = ctx.Get<ED_NS::ViewportState>();
  GfFrustum camera;
  camera.SetPerspective(90.0, 1.0, 1.0, 100.0);
  camera.SetPosition(GfVec3d(0, 0, 5));
  viewport.SetCamera(camera, GfVec2i(100, 100));
  TF_AXIOM(viewport.GetCamera() == camera);
  TF_AXIOM(viewport.GetSize() == GfVec2i(100, 100));
  TF_AXIOM(!viewport.GetMeshesRect());

  const SdfPath path("/Tool/Triangle");
  auto mesh = Triangle();
  const auto rect = [&](double alongX, double alongY, double alongZ) {
    mesh.matrix = Translation(alongX, alongY, alongZ);
    viewport.SetMesh(path, mesh);
    return viewport.GetMeshesRect();
  };
  // From 39.9 to 60.1, and 2 pixels around.
  auto found = rect(0, 0, 0);
  TF_AXIOM(found && found->GetMin() == GfVec2i(37) &&
           found->GetMax() == GfVec2i(63));
  // On the border of the image: inside it.
  found = rect(-5, -5, 0);
  TF_AXIOM(found && found->GetMin() == GfVec2i(0) &&
           found->GetMax() == GfVec2i(13));
  found = rect(5, 5, 0);
  TF_AXIOM(found && found->GetMin() == GfVec2i(87) &&
           found->GetMax() == GfVec2i(99));
  // Out of the image.
  TF_AXIOM(!rect(20, 0, 0));
  // Behind the eye: all the image.
  found = rect(0, 0, 6);
  TF_AXIOM(found && found->GetMin() == GfVec2i(0) &&
           found->GetMax() == GfVec2i(99));
}

void TestMouseAndPick() {
  ED_NS::Context ctx;
  auto &viewport = ctx.Get<ED_NS::ViewportState>();
  TF_AXIOM(!viewport.PickScene());
  viewport.SetScenePick([] {
    return std::optional<ED_NS::SceneHit>(
        ED_NS::SceneHit{.path = SdfPath("/Hit"), .point = GfVec3d(1)});
  });
  TF_AXIOM(viewport.PickScene().value_or(ED_NS::SceneHit{}).path ==
           SdfPath("/Hit"));

  // A press that a tool uses stays used until the next press.
  viewport.SetMouse({.pressed = true, .held = true});
  TF_AXIOM(!viewport.IsPressUsed());
  viewport.UsePress();
  viewport.SetMouse({.released = true});
  TF_AXIOM(viewport.GetMouse().released && viewport.IsPressUsed());
  viewport.SetMouse({.pressed = true});
  TF_AXIOM(!viewport.IsPressUsed());

  // The ray of the center of the image goes along the view.
  GfFrustum camera;
  camera.SetPosition(GfVec3d(0, 0, 5));
  viewport.SetCamera(camera, GfVec2i(100, 100));
  viewport.SetMouse({.position = GfVec2d(0, 0)});
  TF_AXIOM(viewport.GetMouseRay().GetDirection() == GfVec3d(0, 0, -1));
}

} // namespace

int main() {
  const TfErrorMark mark;
  TestPrims();
  TestRect();
  TestMouseAndPick();
  TF_AXIOM(mark.IsClean());
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
