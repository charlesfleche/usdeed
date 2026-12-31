#include "usdeed/core/panel/overlay.h"

#include "usdeed/core/context/viewport.h"
#include "usdeed/ed.h"

#include <pxr/base/gf/frustum.h>
#include <pxr/base/gf/matrix4d.h>
#include <pxr/base/gf/rect2i.h>
#include <pxr/base/gf/vec2i.h>
#include <pxr/base/gf/vec3d.h>
#include <pxr/base/gf/vec4d.h>
#include <pxr/base/gf/vec4f.h>
#include <pxr/base/tf/nullPtr.h>
#include <pxr/base/tf/refPtr.h>
#include <pxr/base/tf/token.h>
#include <pxr/imaging/garch/glApi.h>
#include <pxr/imaging/hd/dataSource.h>
#include <pxr/imaging/hd/driver.h>
#include <pxr/imaging/hd/mergingSceneIndex.h>
#include <pxr/imaging/hd/sceneIndex.h>
#include <pxr/imaging/hd/sceneIndexPluginRegistry.h>
#include <pxr/imaging/hd/tokens.h>
#include <pxr/pxr.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/usd/prim.h> // IWYU pragma: keep
#include <pxr/usd/usd/stage.h>
#include <pxr/usd/usd/timeCode.h>
#include <pxr/usdImaging/usdImagingGL/engine.h>
#include <pxr/usdImaging/usdImagingGL/renderParams.h>

#include <memory>
#include <mutex>
#include <string>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

namespace {

// The scene index of the engine that is being made, or null.
[[nodiscard]] HdSceneIndexBaseRefPtr &PendingSceneIndex() {
  static HdSceneIndexBaseRefPtr pending;
  return pending;
}

// Each engine calls this when it makes its renderer, with its scene index. It
// uses the scene index that we return in its place. For our engine, that is a
// merge: one scene index that shows the prims of two. The engine of the scene
// keeps its own.
HdSceneIndexBaseRefPtr
AppendToolPrims(const std::string & /*renderInstanceId*/,
                const HdSceneIndexBaseRefPtr &input,
                const HdContainerDataSourceHandle & /*inputArgs*/) {
  const HdSceneIndexBaseRefPtr &tools = PendingSceneIndex();
  if (!tools) {
    return input;
  }
  const HdMergingSceneIndexRefPtr merged = HdMergingSceneIndex::New();
  merged->AddInputScene(input, SdfPath::AbsoluteRootPath());
  merged->AddInputScene(tools, SdfPath::AbsoluteRootPath());
  return merged;
}

} // namespace

void ToolOverlay::Draw(const ViewportState &viewport) {
  auto rect = viewport.GetMeshesRect();
  if (!rect) {
    // Storm frees what a removed mesh used only when it renders: one more
    // time, on one pixel, after the last mesh.
    if (!_drawn || viewport.HasMeshes() ||
        _sceneIndex != viewport.GetSceneIndex()) {
      return;
    }
    rect = GfRect2i(GfVec2i(0, 0), 1, 1);
  }
  _drawn = viewport.HasMeshes();

  // A new context has its own prims.
  if (_sceneIndex != viewport.GetSceneIndex()) {
    // Once, for all the engines of the process. An empty name: any renderer.
    static std::once_flag registered;
    std::call_once(registered, [] {
      HdSceneIndexPluginRegistry::GetInstance().RegisterSceneIndexForRenderer(
          std::string(), &AppendToolPrims, nullptr, 0,
          HdSceneIndexPluginRegistry::InsertionOrderAtEnd);
    });
    _sceneIndex = viewport.GetSceneIndex();
    _stage = UsdStage::CreateInMemory();
    PendingSceneIndex() = _sceneIndex;
    _engine = std::make_unique<UsdImagingGLEngine>(
        HdDriver(), TfToken("HdStormRendererPlugin"));
    PendingSceneIndex() = TfNullPtr;
    // An AOV is an image that the renderer makes, in a buffer of its own. The
    // one of Storm has 4 samples for each pixel, which smooths the edges.
    // Without it, Storm draws into the window, which has one sample.
    _engine->SetRendererAov(HdAovTokens->color);
  }

  const GfVec2i &size = viewport.GetSize();
  const GfVec2i &min = rect->GetMin();
  const int width = rect->GetWidth();
  const int height = rect->GetHeight();

  // The depth of the scene would hide our prims.
  glEnable(GL_SCISSOR_TEST);
  glScissor(min[0], min[1], width, height);
  glClear(GL_DEPTH_BUFFER_BIT);
  glDisable(GL_SCISSOR_TEST);

  // Render only the rectangle: the projection shows only its part of the image
  // of the camera. It scales and moves the result, after the perspective.
  const GfVec3d scale(static_cast<double>(size[0]) / width,
                      static_cast<double>(size[1]) / height, 1.0);
  const GfVec3d move(
      static_cast<double>(size[0] - (2 * min[0]) - width) / width,
      static_cast<double>(size[1] - (2 * min[1]) - height) / height, 0.0);
  const GfMatrix4d crop =
      GfMatrix4d().SetScale(scale) * GfMatrix4d().SetTranslate(move);

  UsdImagingGLRenderParams params;
  params.frame = UsdTimeCode::Default();
  params.enableLighting = false;
  // Transparent: Hydra blends its image over the scene.
  params.clearColor = GfVec4f(0.0F);

  const GfFrustum &camera = viewport.GetCamera();
  _engine->SetRenderViewport(GfVec4d(min[0], min[1], width, height));
  _engine->SetCameraState(camera.ComputeViewMatrix(),
                          camera.ComputeProjectionMatrix() * crop);
  _engine->Render(_stage->GetPseudoRoot(), params);
}

ED_NAMESPACE_CLOSE_SCOPE
