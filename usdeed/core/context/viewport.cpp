// The default check level of cppcheck does not follow all the branches of this
// file. It reports this as a finding, which fails tools/check.sh.
// cppcheck-suppress-file normalCheckLevelMaxBranches
#include "usdeed/core/context/viewport.h"

#include "usdeed/ed.h"
#include <usdeed/base/context/state.h>
#include <usdeed/base/context/stateregistry.h>

#include <pxr/base/gf/frustum.h>
#include <pxr/base/gf/matrix4d.h>
#include <pxr/base/gf/rect2i.h>
#include <pxr/base/gf/vec2d.h>
#include <pxr/base/gf/vec2i.h>
#include <pxr/base/gf/vec3d.h>
#include <pxr/base/gf/vec3f.h> // IWYU pragma: keep
#include <pxr/base/gf/vec4d.h>
#include <pxr/base/tf/token.h>
#include <pxr/base/vt/types.h>
#include <pxr/base/vt/value.h>
#include <pxr/imaging/hd/dataSource.h>
#include <pxr/imaging/hd/meshSchema.h>
#include <pxr/imaging/hd/meshTopologySchema.h>
#include <pxr/imaging/hd/primOriginSchema.h>
#include <pxr/imaging/hd/primvarSchema.h>
#include <pxr/imaging/hd/primvarsSchema.h>
#include <pxr/imaging/hd/retainedDataSource.h>
#include <pxr/imaging/hd/sceneIndexObserver.h>
#include <pxr/imaging/hd/tokens.h>
#include <pxr/imaging/hd/xformSchema.h>
#include <pxr/pxr.h>
#include <pxr/usd/sdf/path.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

namespace {

// A data source is one value of a prim in a scene index, as an attribute in
// USD. Hydra asks for the value when it needs it. This one reads a matrix that
// we can change: with a "dirty" notice, Hydra reads it again, and keeps the
// rest of the prim.
class MatrixDataSource final : public HdTypedSampledDataSource<GfMatrix4d> {
public:
  // Made with std::make_shared, not with HD_DECLARE_DATASOURCE: the macro adds
  // functions that nothing here calls.
  explicit MatrixDataSource(std::shared_ptr<GfMatrix4d> matrix)
      : _matrix(std::move(matrix)) {}

  VtValue GetValue(Time /*shutterOffset*/) override {
    return VtValue(*_matrix);
  }
  GfMatrix4d GetTypedValue(Time /*shutterOffset*/) override { return *_matrix; }
  // The value does not change with the time of the shutter.
  bool GetContributingSampleTimesForInterval(
      Time /*startTime*/, Time /*endTime*/,
      std::vector<Time> * /*outSampleTimes*/) override {
    return false;
  }

private:
  std::shared_ptr<GfMatrix4d> _matrix;
};

template <class T>
[[nodiscard]] typename HdRetainedTypedSampledDataSource<T>::Handle
Retained(const T &value) {
  return HdRetainedTypedSampledDataSource<T>::New(value);
}

[[nodiscard]] HdContainerDataSourceHandle
Primvar(const HdSampledDataSourceHandle &value, const TfToken &interpolation,
        const TfToken &role) {
  return HdPrimvarSchema::Builder()
      .SetPrimvarValue(value)
      .SetInterpolation(
          HdPrimvarSchema::BuildInterpolationDataSource(interpolation))
      .SetRole(HdPrimvarSchema::BuildRoleDataSource(role))
      .Build();
}

[[nodiscard]] HdContainerDataSourceHandle
MeshPrim(const SdfPath &path, const ToolMesh &mesh,
         const std::shared_ptr<GfMatrix4d> &matrix) {
  // A schema names the data sources that a prim of one kind has.
  return HdRetainedContainerDataSource::New(
      HdMeshSchema::GetSchemaToken(),
      HdMeshSchema::Builder()
          .SetTopology(
              HdMeshTopologySchema::Builder()
                  .SetFaceVertexCounts(Retained(mesh.faceVertexCounts))
                  .SetFaceVertexIndices(Retained(mesh.faceVertexIndices))
                  .Build())
          // The faces as they are, without subdivision.
          .SetSubdivisionScheme(Retained(TfToken("none")))
          .SetDoubleSided(Retained(true))
          .Build(),
      HdPrimvarsSchema::GetSchemaToken(),
      HdRetainedContainerDataSource::New(
          HdTokens->points,
          Primvar(Retained(mesh.points), HdPrimvarSchemaTokens->vertex,
                  HdPrimvarSchemaTokens->point),
          HdTokens->displayColor,
          Primvar(Retained(VtVec3fArray{mesh.color}),
                  HdPrimvarSchemaTokens->constant,
                  HdPrimvarSchemaTokens->color)),
      HdXformSchema::GetSchemaToken(),
      HdXformSchema::Builder()
          .SetMatrix(std::make_shared<MatrixDataSource>(matrix))
          .SetResetXformStack(Retained(true))
          .Build(),
      // The path that a pick returns. Without it, the path is empty.
      HdPrimOriginSchema::GetSchemaToken(),
      HdRetainedContainerDataSource::New(
          HdPrimOriginSchemaTokens->scenePath,
          Retained(HdPrimOriginSchema::OriginPath(path))));
}

} // namespace

std::optional<GfVec2d> ToPixel(const GfMatrix4d &toClip, const GfVec3d &point,
                               const GfVec2i &size) {
  const GfVec4d clip = GfVec4d(point[0], point[1], point[2], 1.0) * toClip;
  if (clip[3] <= 0.0) {
    return std::nullopt;
  }
  return GfVec2d(((clip[0] / clip[3]) + 1.0) / 2 * size[0],
                 ((clip[1] / clip[3]) + 1.0) / 2 * size[1]);
}

double PixelLength(const GfFrustum &camera, int height, double depth) {
  // The projection maps the height of the image to 2.
  return 2 * depth / (camera.ComputeProjectionMatrix().GetRow(1)[1] * height);
}

ViewportState::ViewportState(Context &ctx) : ContextStateBase(ctx) {}

void ViewportState::SetMouse(const ViewportMouse &mouse) {
  _mouse = mouse;
  _dragging = false;
  if (mouse.pressed) {
    _pressUsed = false;
  }
}

void ViewportState::SetMesh(const SdfPath &path, const ToolMesh &mesh) {
  const auto found = _meshes.find(path);
  if (found != _meshes.end()) {
    Entry &entry = found->second;
    if (entry.mesh == mesh) {
      return;
    }
    ToolMesh moved = entry.mesh;
    moved.matrix = mesh.matrix;
    if (moved == mesh) {
      entry.mesh = mesh;
      *entry.matrix = mesh.matrix;
      _sceneIndex->DirtyPrims({{path, HdXformSchema::GetDefaultLocator()}});
      return;
    }
  }
  auto matrix = std::make_shared<GfMatrix4d>(mesh.matrix);
  // Also replaces a prim at this path.
  _sceneIndex->AddPrims({{.primPath = path,
                          .primType = HdPrimTypeTokens->mesh,
                          .dataSource = MeshPrim(path, mesh, matrix)}});
  _meshes.insert_or_assign(path,
                           Entry{.mesh = mesh, .matrix = std::move(matrix)});
}

void ViewportState::ClearMeshes() {
  for (const auto &[path, entry] : _meshes) {
    _sceneIndex->RemovePrims({{path}});
  }
  _meshes.clear();
}

std::optional<GfRect2i> ViewportState::GetMeshesRect() const {
  if (_meshes.empty()) {
    return std::nullopt;
  }
  const GfRect2i image(GfVec2i(0, 0), _size[0], _size[1]);
  const GfMatrix4d viewProjection =
      _camera.ComputeViewMatrix() * _camera.ComputeProjectionMatrix();
  GfVec2d low(std::numeric_limits<double>::max());
  GfVec2d high(std::numeric_limits<double>::lowest());
  for (const auto &[path, entry] : _meshes) {
    const GfMatrix4d toClip = entry.mesh.matrix * viewProjection;
    for (const GfVec3f &corner : entry.mesh.points) {
      const auto pixel = ToPixel(toClip, GfVec3d(corner), _size);
      // Behind the eye, a point has no place in the image: take all of it.
      if (!pixel) {
        return image;
      }
      for (std::size_t axis = 0; axis < 2; ++axis) {
        low[axis] = std::min(low[axis], (*pixel)[axis]);
        high[axis] = std::max(high[axis], (*pixel)[axis]);
      }
    }
  }
  // Some pixels around, for the edges.
  const int margin = 2;
  GfVec2i min(0, 0);
  GfVec2i max(0, 0);
  for (std::size_t axis = 0; axis < 2; ++axis) {
    // Clamped before the cast: a point near the eye is very far in pixels.
    const double limit = _size[axis] + margin;
    min[axis] =
        static_cast<int>(std::floor(std::clamp(low[axis], -limit, limit))) -
        margin;
    max[axis] =
        static_cast<int>(std::ceil(std::clamp(high[axis], -limit, limit))) +
        margin;
  }
  const GfRect2i rect = GfRect2i(min, max).GetIntersection(image);
  if (rect.IsEmpty()) {
    return std::nullopt;
  }
  return rect;
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_CONTEXT_STATE(ED_NS::ViewportState)
