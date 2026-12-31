#pragma once

#include "usdeed/ed.h"

#include <pxr/imaging/hd/retainedSceneIndex.h>
#include <pxr/pxr.h>
#include <pxr/usd/usd/common.h>
#include <pxr/usdImaging/usdImagingGL/engine.h>

#include <memory>

ED_NAMESPACE_OPEN_SCOPE

class ViewportState;

// Draws the meshes of the tools over the image of the scene, with an engine of
// its own. An engine reads a scene index, and asks one renderer, here Storm,
// for an image. The scene keeps its engine and its renderer: the tools look the
// same with any of them, and nothing of the scene hides them.
class ToolOverlay final {
public:
  ToolOverlay() = default;
  ~ToolOverlay() = default;

  // Over what is in the current framebuffer, of the size of the viewport. It
  // does nothing without a mesh: the first one makes the engine.
  void Draw(const ViewportState &viewport);

private:
  ED_DISABLE_COPY_AND_ASSIGN(ToolOverlay);

  // The prims that the engine reads: those of one context.
  PXR_NS::HdRetainedSceneIndexRefPtr _sceneIndex;
  // Empty: the engine must have a stage, and ours has nothing to draw.
  PXR_NS::UsdStageRefPtr _stage;
  std::unique_ptr<PXR_NS::UsdImagingGLEngine> _engine;
  // The last render had meshes.
  bool _drawn = false;
};

ED_NAMESPACE_CLOSE_SCOPE
