#pragma once

#include "usdeed/ed.h"
#include <usdeed/base/context/state.h>

#include <pxr/base/gf/frustum.h>
#include <pxr/base/gf/matrix4d.h>
#include <pxr/base/gf/ray.h>
#include <pxr/base/gf/rect2i.h>
#include <pxr/base/gf/vec2d.h>
#include <pxr/base/gf/vec2i.h>
#include <pxr/base/gf/vec3d.h>
#include <pxr/base/gf/vec3f.h>
#include <pxr/base/vt/array.h> // IWYU pragma: keep
#include <pxr/base/vt/types.h>
#include <pxr/imaging/hd/retainedSceneIndex.h>
#include <pxr/pxr.h>
#include <pxr/usd/sdf/path.h>

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <utility>

ED_NAMESPACE_OPEN_SCOPE

// A mesh that a tool draws over the scene. It is never in a stage.
// The members are public: a tool fills the struct, and the viewport reads it.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct ToolMesh final {
  // In the space of `matrix`.
  PXR_NS::VtVec3fArray points;
  // The corners of each face, then their indices in `points`, as in
  // UsdGeomMesh.
  PXR_NS::VtIntArray faceVertexCounts;
  PXR_NS::VtIntArray faceVertexIndices;
  // Drawn as it is, without lighting.
  PXR_NS::GfVec3f color{1.0F};
  // To the space of the world.
  PXR_NS::GfMatrix4d matrix{1.0};

  [[nodiscard]] bool operator==(const ToolMesh &) const = default;
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// The left button of the mouse over the viewport, in this frame. What ImGui
// takes is not here.
struct ViewportMouse final {
  // In the viewport: -1 to 1, x to the right and y up.
  PXR_NS::GfVec2d position{0.0};
  // The press, in its frame only.
  bool pressed = false;
  // From the press to the release, also over a panel.
  bool held = false;
  // The release of a press on the viewport, in its frame only.
  bool released = false;
};

// The pixel of a point, with y up as in OpenGL, in an image of `size` pixels.
// `toClip` takes the point to the clip space of the camera. Nothing behind the
// eye.
[[nodiscard]] std::optional<PXR_NS::GfVec2d>
ToPixel(const PXR_NS::GfMatrix4d &toClip, const PXR_NS::GfVec3d &point,
        const PXR_NS::GfVec2i &size);

// The length, in the world, of one pixel of an image of `height` pixels, at
// `depth` along the view of a perspective camera.
[[nodiscard]] double PixelLength(const PXR_NS::GfFrustum &camera, int height,
                                 double depth);

// What the pick of the scene finds. A pick asks Hydra, the part of OpenUSD
// that draws, which prim is under a pixel: it is a small render.
struct SceneHit final {
  PXR_NS::SdfPath path;
  // On the surface, in the space of the world.
  PXR_NS::GfVec3d point{0.0};
};

// What a tool needs from the viewport: the camera, the mouse, the pick of the
// scene, and the prims to draw over it. The viewport fills it before it updates
// the active tool.
class ViewportState final : public ContextStateBase {
public:
  explicit ViewportState(Context &ctx);
  ~ViewportState() override = default;

  // The camera that draws the scene, and the size of its image in pixels.
  void SetCamera(const PXR_NS::GfFrustum &camera, const PXR_NS::GfVec2i &size) {
    _camera = camera;
    _size = size;
  }
  [[nodiscard]] const PXR_NS::GfFrustum &GetCamera() const { return _camera; }
  [[nodiscard]] const PXR_NS::GfVec2i &GetSize() const { return _size; }

  // A new press is not used by any tool. A drag lasts one frame.
  void SetMouse(const ViewportMouse &mouse);
  [[nodiscard]] const ViewportMouse &GetMouse() const { return _mouse; }
  // From the eye of the camera through the mouse.
  [[nodiscard]] PXR_NS::GfRay GetMouseRay() const {
    return _camera.ComputePickRay(_mouse.position);
  }

  // The active tool keeps the current press: its click does not select.
  void UsePress() { _pressUsed = true; }
  [[nodiscard]] bool IsPressUsed() const { return _pressUsed; }

  // The active tool edits with the mouse in this frame: the panel of the
  // parameters of its action stays hidden.
  void SetDragging() { _dragging = true; }
  [[nodiscard]] bool IsDragging() const { return _dragging; }

  using ScenePick = std::function<std::optional<SceneHit>()>;
  void SetScenePick(ScenePick pick) { _scenePick = std::move(pick); }
  // The prim of the scene under the mouse, or nothing.
  [[nodiscard]] std::optional<SceneHit> PickScene() const {
    return _scenePick ? _scenePick() : std::nullopt;
  }

  // Adds or changes the mesh at `path`. Call it in each frame: a mesh with the
  // same data costs nothing, and a new matrix alone moves it.
  void SetMesh(const PXR_NS::SdfPath &path, const ToolMesh &mesh);
  // Removes all the meshes. A change of the active tool does this.
  void ClearMeshes();
  [[nodiscard]] bool HasMeshes() const { return !_meshes.empty(); }

  // The prims for Hydra. A scene index is the list of the things to draw that
  // Hydra reads, a tree of prims in memory. This one is "retained": it keeps
  // what we give it, and tells its readers about each change.
  [[nodiscard]] const PXR_NS::HdRetainedSceneIndexRefPtr &
  GetSceneIndex() const {
    return _sceneIndex;
  }

  // The pixels that the meshes cover, with y up as in OpenGL. It is inside the
  // image. Nothing when no mesh is in the image.
  [[nodiscard]] std::optional<PXR_NS::GfRect2i> GetMeshesRect() const;

private:
  ED_DISABLE_COPY_AND_ASSIGN(ViewportState);

  struct Entry final {
    ToolMesh mesh;
    // The matrix that the data source of the prim reads.
    std::shared_ptr<PXR_NS::GfMatrix4d> matrix;
  };

  PXR_NS::GfFrustum _camera;
  PXR_NS::GfVec2i _size{0, 0};
  ViewportMouse _mouse;
  bool _pressUsed = false;
  bool _dragging = false;
  ScenePick _scenePick;
  std::map<PXR_NS::SdfPath, Entry> _meshes;
  PXR_NS::HdRetainedSceneIndexRefPtr _sceneIndex =
      PXR_NS::HdRetainedSceneIndex::New();
};

ED_NAMESPACE_CLOSE_SCOPE
