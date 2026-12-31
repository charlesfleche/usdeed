// The default check level of cppcheck does not follow all the branches of this
// file. It reports this as a finding, which fails tools/check.sh.
// cppcheck-suppress-file normalCheckLevelMaxBranches
#include "usdeed/core/action/transform.h"
#include "usdeed/core/context/stage.h"
#include "usdeed/core/tool/angles.h"

#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/parameter.h>
#include <usdeed/base/action/registry.h>
#include <usdeed/base/context/context.h>

#include <pxr/base/gf/math.h>
#include <pxr/base/gf/matrix4d.h>
#include <pxr/base/gf/rotation.h>
#include <pxr/base/gf/vec3d.h>
#include <pxr/base/gf/vec3f.h>
#include <pxr/base/tf/diagnostic.h>
#include <pxr/base/tf/staticTokens.h>
#include <pxr/base/tf/token.h>
#include <pxr/base/tf/type.h>
#include <pxr/base/vt/types.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>
#include <pxr/usd/sdf/declareHandles.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/sdf/schema.h>
#include <pxr/usd/sdf/types.h>
#include <pxr/usd/sdf/valueTypeName.h>
#include <pxr/usd/usd/attribute.h>
#include <pxr/usd/usd/common.h>
#include <pxr/usd/usd/editContext.h>
#include <pxr/usd/usd/editTarget.h>
#include <pxr/usd/usd/prim.h>
#include <pxr/usd/usd/stage.h>
#include <pxr/usd/usd/timeCode.h>
#include <pxr/usd/usdGeom/imageable.h>
#include <pxr/usd/usdGeom/tokens.h>
#include <pxr/usd/usdGeom/xformCommonAPI.h>
#include <pxr/usd/usdGeom/xformOp.h>
#include <pxr/usd/usdGeom/xformable.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <map>
#include <numeric>
#include <optional>
#include <ranges>
#include <string>
#include <utility>
#include <vector>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

// The macro of OpenUSD declares it so.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
TF_DEFINE_PUBLIC_TOKENS(TransformTokens, (paths)(move)(rotate)(scale));

namespace {

// After a scale of zero, no later scale brings the shape back.
constexpr double MinScale = 0.001;

// The ops of UsdGeomXformCommonAPI, as bits of a mask. The API applies them to
// a point from the last to the first: it subtracts the pivot, scales, rotates,
// adds the pivot, and translates.
constexpr unsigned Translate = 1U;
constexpr unsigned Pivot = 2U;
constexpr unsigned Rotate = 4U;
constexpr unsigned Scale = 8U;

using RotationOrder = UsdGeomXformCommonAPI::RotationOrder;

// The values of these ops.
struct Components final {
  GfVec3d translate{0.0};
  GfVec3d pivot{0.0};
  GfVec3d rotate{0.0};
  GfVec3d scale{1.0};
};

// A prim as it was before the first edit.
// The initializers are not redundant: without them, a designated initializer
// that does not name the member is a warning.
// NOLINTBEGIN(readability-redundant-member-init)
struct Start final {
  SdfPath path;
  Components value{};
  RotationOrder order = UsdGeomXformCommonAPI::RotationOrderXYZ;
  // From the space of the parent to the world.
  GfMatrix4d parent{1.0};
  // The ops that the prim has, when they are those of the API.
  unsigned ops = 0;
  // Its ops are replaced.
  bool bake = false;
  bool sheared = false;
  bool reset = false;
};

// A spec that the edit can write, in the layer of the edit target, before the
// first edit. The edit only writes default values.
struct Property final {
  SdfPath path;
  bool existed;
  // Empty: the spec had no default value.
  VtValue value;
};

// All that an edit starts from, and what it takes to go back there.
struct Drag final {
  UsdEditTarget target;
  // The parameter, as given.
  SdfPathVector paths;
  std::vector<Start> prims{};
  // Of move and rotate, in the world.
  std::array<GfVec3d, 3> axes{GfVec3d::XAxis(), GfVec3d::YAxis(),
                              GfVec3d::ZAxis()};
  // The center of a rotation, in the world.
  GfVec3d center{0.0};
  // The specs, and the prim specs that the layer did not have. In memory, not
  // in a layer of their own: the editor records each layer that an action
  // edits, and an edit of an other layer makes the run impossible to undo.
  std::vector<Property> properties{};
  SdfPathVector missing{};
};
// NOLINTEND(readability-redundant-member-init)

// The selected prims. The selection is read here only: #241 changes it.
[[nodiscard]] SdfPathSet SelectedPaths(const UsdStageWeakPtr &stage) {
  return StageState::GetSelectedPaths(stage);
}

[[nodiscard]] TfToken TranslateName() {
  return UsdGeomXformOp::GetOpName(UsdGeomXformOp::TypeTranslate);
}
[[nodiscard]] TfToken PivotName(bool inverse = false) {
  return UsdGeomXformOp::GetOpName(UsdGeomXformOp::TypeTranslate,
                                   UsdGeomTokens->pivot, inverse);
}
[[nodiscard]] TfToken RotateName(RotationOrder order) {
  return UsdGeomXformOp::GetOpName(
      UsdGeomXformCommonAPI::ConvertRotationOrderToOpType(order));
}
[[nodiscard]] TfToken ScaleName() {
  return UsdGeomXformOp::GetOpName(UsdGeomXformOp::TypeScale);
}

[[nodiscard]] GfMatrix4d RotationMatrix(RotationOrder order,
                                        const GfVec3d &angles) {
  return UsdGeomXformOp::GetOpTransform(
      UsdGeomXformCommonAPI::ConvertRotationOrderToOpType(order),
      VtValue(angles));
}

// The value of an op, or `fallback` when it has none. It can have any
// precision.
[[nodiscard]] GfVec3d OpValue(const UsdAttribute &attribute,
                              const GfVec3d &fallback) {
  VtValue value;
  if (!attribute.Get(&value) || !value.Cast<GfVec3d>().IsHolding<GfVec3d>()) {
    return fallback;
  }
  return value.UncheckedGet<GfVec3d>();
}

// UsdGeomXformCommonAPI accepts ops of any precision, but its getters and
// setters only work with its own one: for others, they read the identity and
// write nothing. So the values are read from the attributes.
void ReadCompatible(const UsdGeomXformable &xformable, Start &start) {
  bool resets = false;
  for (const UsdGeomXformOp &xformOp : xformable.GetOrderedXformOps(&resets)) {
    if (xformOp.IsInverseOp()) {
      continue;
    }
    const UsdAttribute attribute = xformOp.GetAttr();
    Components &value = start.value;
    if (xformOp.GetOpName() == TranslateName()) {
      start.ops |= Translate;
      value.translate = OpValue(attribute, value.translate);
    } else if (xformOp.GetOpName() == PivotName()) {
      start.ops |= Pivot;
      value.pivot = OpValue(attribute, value.pivot);
    } else if (xformOp.GetOpName() == ScaleName()) {
      start.ops |= Scale;
      value.scale = OpValue(attribute, value.scale);
    } else {
      // The only other xformOp of the API is a rotation on three axes.
      start.ops |= Rotate;
      start.order = UsdGeomXformCommonAPI::ConvertOpTypeToRotationOrder(
          xformOp.GetOpType());
      value.rotate = OpValue(attribute, value.rotate);
    }
  }
}

// The values that replace the ops of a prim that the API cannot read. A pivot
// is kept when OpenUSD can find it.
void ReadIncompatible(const UsdGeomXformable &xformable, Start &start) {
  GfVec3f rotate(0);
  GfVec3f scale(1);
  GfVec3f pivot(0);
  Components &value = start.value;
  UsdGeomXformCommonAPI(xformable.GetPrim())
      .GetXformVectorsByAccumulation(&value.translate, &rotate, &scale, &pivot,
                                     &start.order, UsdTimeCode::Default());
  value.rotate = GfVec3d(rotate);
  value.scale = GfVec3d(scale);
  value.pivot = GfVec3d(pivot);
  start.bake = true;

  // OpenUSD drops a shear without a word: compare the two matrices.
  const GfMatrix4d kept =
      GfMatrix4d().SetTranslate(-value.pivot) *
      GfMatrix4d().SetScale(value.scale) *
      RotationMatrix(start.order, value.rotate) *
      GfMatrix4d().SetTranslate(value.pivot + value.translate);
  GfMatrix4d local(1.0);
  bool resets = false;
  xformable.GetLocalTransformation(&local, &resets);
  // The API holds floats.
  constexpr double Tolerance = 1e-4;
  for (int row = 0; row < 4; ++row) {
    for (int column = 0; column < 4; ++column) {
      const double wanted = local.GetRow(row)[static_cast<std::size_t>(column)];
      start.sheared =
          start.sheared ||
          !GfIsClose(kept.GetRow(row)[static_cast<std::size_t>(column)], wanted,
                     Tolerance * std::max(1.0, std::abs(wanted)));
    }
  }
}

// The viewport shows the default time only: a bake would lose the animation.
[[nodiscard]] bool IsAnimated(const UsdGeomXformable &xformable) {
  bool resets = false;
  return std::ranges::any_of(
      xformable.GetOrderedXformOps(&resets), [](const UsdGeomXformOp &xformOp) {
        return xformOp.GetAttr().GetNumTimeSamples() > 0 ||
               xformOp.GetAttr().HasSpline();
      });
}

// Not UsdGeomXformCache: its inline code, in our Clang build, does not agree
// with the OpenUSD library on the type of its hash map, and it writes outside
// of its memory.
[[nodiscard]] GfMatrix4d ParentToWorld(const UsdPrim &prim) {
  return UsdGeomImageable(prim).ComputeParentToWorldTransform(
      UsdTimeCode::Default());
}

// The prims to edit, in the order of their paths, each with the transform from
// the space of its parent to the world. It is computed once: it costs much, and
// the tool reads the selected prims at each frame.
using ParentTransforms = std::map<SdfPath, GfMatrix4d>;

// The prims to edit among `paths`, without their descendants: they move with
// them.
[[nodiscard]] ParentTransforms PrimsToEdit(const UsdStageWeakPtr &stage,
                                           const SdfPathVector &paths) {
  ParentTransforms prims;
  for (const SdfPath &path : paths) {
    const UsdPrim prim = stage->GetPrimAtPath(path);
    // In an instance, a prim cannot be edited.
    if (!prim || !prim.IsActive() || prim.IsInstanceProxy() ||
        prim.IsInPrototype() || !prim.IsA<UsdGeomXformable>()) {
      continue;
    }
    // A parent without an inverse, with a scale of zero, has no way from the
    // world to its space.
    const GfMatrix4d parent = ParentToWorld(prim);
    if (std::abs(parent.GetDeterminant()) >=
        std::numeric_limits<double>::min()) {
      prims.emplace(path, parent);
    }
  }
  // The descendants of a path come right after it.
  for (auto kept = prims.begin(); kept != prims.end(); ++kept) {
    auto next = std::next(kept);
    while (next != prims.end() && next->first.HasPrefix(kept->first)) {
      next = prims.erase(next);
    }
  }
  return prims;
}

// Reads a prim of PrimsToEdit().
[[nodiscard]] Start ReadPrim(const UsdStageWeakPtr &stage, const SdfPath &path,
                             const GfMatrix4d &parent) {
  const UsdPrim prim = stage->GetPrimAtPath(path);
  const UsdGeomXformable xformable(prim);
  Start start{.path = path};
  start.reset = xformable.GetResetXformStack();
  if (!start.reset) {
    start.parent = parent;
  }
  if (UsdGeomXformCommonAPI(prim)) {
    ReadCompatible(xformable, start);
  } else {
    ReadIncompatible(xformable, start);
  }
  return start;
}

// Keeps what the layer of the edit target has, among the specs that an edit of
// `start` can write. False when the target cannot hold them.
[[nodiscard]] bool BackUp(const Start &start, Drag &drag) {
  const SdfLayerHandle &layer = drag.target.GetLayer();
  const SdfPath primPath = drag.target.MapToSpecPath(start.path);
  if (primPath.IsEmpty()) {
    return false;
  }
  for (const SdfPath &prefix : primPath.GetPrefixes()) {
    if (!layer->GetPrimAtPath(prefix)) {
      drag.missing.push_back(prefix);
    }
  }
  for (const TfToken &name :
       {UsdGeomTokens->xformOpOrder, TranslateName(), PivotName(),
        RotateName(start.order), ScaleName()}) {
    const SdfPath path = primPath.AppendProperty(name);
    drag.properties.push_back(
        {.path = path,
         .existed = static_cast<bool>(layer->GetPropertyAtPath(path)),
         .value = layer->GetField(path, SdfFieldKeys->Default)});
  }
  return true;
}

// Removes all that the edits of `drag` wrote.
void Restore(const Drag &drag) {
  const SdfLayerHandle &layer = drag.target.GetLayer();
  for (const auto &[path, existed, value] : drag.properties) {
    if (const SdfPropertySpecHandle spec = layer->GetPropertyAtPath(path);
        static_cast<bool>(spec) && !existed) {
      layer->GetPrimAtPath(path.GetPrimPath())->RemoveProperty(spec);
    } else if (existed && value.IsEmpty()) {
      layer->EraseField(path, SdfFieldKeys->Default);
    } else if (existed) {
      layer->SetField(path, SdfFieldKeys->Default, value);
    }
  }
  // A child before its parent. Not RemovePrimIfInert(): it also removes the
  // parents that were there before.
  const SdfPathSet missing(drag.missing.begin(), drag.missing.end());
  for (const SdfPath &path : std::views::reverse(missing)) {
    if (const SdfPrimSpecHandle prim = layer->GetPrimAtPath(path)) {
      prim->GetRealNameParent()->RemoveNameChild(prim);
    }
  }
}

// Set() returns true on a spec that exists in a locked layer, and only posts an
// error.
constexpr const char *Locked = "the layer of the edit target cannot be edited";

// The center of a rotation, and the axes of move and rotate, in the world.
// `prims` is not empty.
void SetFrame(const std::vector<Start> &prims, GfVec3d &center,
              std::array<GfVec3d, 3> &axes) {
  const GfVec3d pivots = std::accumulate(
      prims.begin(), prims.end(), GfVec3d(0.0),
      [](const GfVec3d &sum, const Start &start) {
        return sum + start.parent.Transform(start.value.translate +
                                            start.value.pivot);
      });
  center = pivots / static_cast<double>(prims.size());
  axes = {GfVec3d::XAxis(), GfVec3d::YAxis(), GfVec3d::ZAxis()};
  // With one prim, the axes are its own, without its scale.
  if (prims.size() == 1) {
    const Start &only = prims.front();
    const GfMatrix4d rotation = RotationMatrix(only.order, only.value.rotate);
    for (std::size_t i = 0; i < 3; ++i) {
      axes.at(i) =
          only.parent.TransformDir(rotation.TransformDir(GfVec3d::Axis(i)))
              .GetNormalized();
    }
  }
}

// Why `layer`, the one of the edit target, cannot be written, or an empty
// string.
[[nodiscard]] std::string TargetRefusal(const UsdStageWeakPtr &stage,
                                        const SdfLayerHandle &layer) {
  // Muting destroys a layer that only the stage holds. The edit target has no
  // layer then, and a call on its handle would stop the program.
  if (!layer) {
    return "the layer of the edit target is gone";
  }
  // Something else can keep a muted layer alive. The stage does not use it.
  if (stage->IsLayerMuted(layer->GetIdentifier())) {
    return "the layer of the edit target is muted";
  }
  return layer->PermissionToEdit() ? std::string() : std::string(Locked);
}

// Reads the prims into `drag`, which has its target and paths. It returns why
// it cannot, or an empty string.
[[nodiscard]] std::string Gather(const UsdStageWeakPtr &stage, Drag &drag) {
  const ParentTransforms prims = PrimsToEdit(stage, drag.paths);
  if (prims.empty()) {
    return "there is no prim to transform";
  }
  for (const auto &[path, parent] : prims) {
    if (IsAnimated(UsdGeomXformable(stage->GetPrimAtPath(path)))) {
      return "the transform of " + path.GetString() + " is animated";
    }
    const Start start = ReadPrim(stage, path, parent);
    if (!BackUp(start, drag)) {
      return "the edit target cannot hold " + path.GetString();
    }
    drag.prims.push_back(start);
  }
  SetFrame(drag.prims, drag.center, drag.axes);
  return {};
}

// What the parameters give. The members are public: it only holds them.
// NOLINTBEGIN(misc-non-private-member-variables-in-classes)
struct Change final {
  GfVec3d move;
  GfVec3d rotate;
  GfVec3d scale;

  // The ops whose values differ from those of the start.
  [[nodiscard]] unsigned Ops(const Drag &drag) const {
    unsigned ops = 0;
    if (move != GfVec3d(0.0)) {
      ops |= Translate;
    }
    // Several prims also go around the center.
    if (rotate != GfVec3d(0.0)) {
      ops |= drag.prims.size() > 1 ? Rotate | Translate : Rotate;
    }
    if (scale != GfVec3d(1.0)) {
      ops |= Scale;
    }
    return ops;
  }
};
// NOLINTEND(misc-non-private-member-variables-in-classes)

// `value`, in the axes of the drag, as a vector of the world.
[[nodiscard]] GfVec3d InWorld(const Drag &drag, const GfVec3d &value) {
  return drag.axes[0] * value[0] + drag.axes[1] * value[1] +
         drag.axes[2] * value[2];
}

// The rotation of one prim alone, in its own space: the gizmo has its axes. It
// applies before the rotation that the prim has, so no matrix of the parent is
// in it. A parent with a scale that differs on its axes cannot tilt it.
[[nodiscard]] GfMatrix4d OwnRotation(const Start &start,
                                     const GfMatrix4d &parent,
                                     const GfVec3d &rotate) {
  const GfMatrix4d own = RotationMatrix(start.order, start.value.rotate);
  // `rotate` is on the axes of the gizmo, which have a length of 1. The parent
  // gives each axis of the prim another length: divide by it, so that any
  // direction (the outer ring) stays the same in the world.
  GfVec3d axis(0.0);
  for (std::size_t i = 0; i < 3; ++i) {
    axis[i] =
        rotate[i] /
        parent.TransformDir(own.TransformDir(GfVec3d::Axis(i))).GetLength();
  }
  // A mirrored parent turns the other way in the world.
  const double angle =
      parent.GetDeterminant() < 0 ? -rotate.GetLength() : rotate.GetLength();
  return GfMatrix4d().SetRotate(GfRotation(axis, angle)) * own;
}

// The values of a prim after `change`.
[[nodiscard]] Components Apply(const Drag &drag, const Start &start,
                               const Change &change) {
  Components value = start.value;
  GfMatrix4d parent = start.parent;
  parent.SetTranslateOnly(GfVec3d(0.0));
  const GfMatrix4d inverse = parent.GetInverse();

  // In the world: of several prims around their center.
  GfMatrix4d rotation(1.0);
  if (change.rotate != GfVec3d(0.0) && drag.prims.size() == 1) {
    value.rotate = ToAngles(OwnRotation(start, parent, change.rotate),
                            start.order, value.rotate);
  } else if (change.rotate != GfVec3d(0.0)) {
    rotation.SetRotate(
        GfRotation(InWorld(drag, change.rotate), change.rotate.GetLength()));
    // The same rotation in the space of the parent. With a parent whose scale
    // differs on its axes, it is not a pure rotation: keep its rotation part.
    GfMatrix4d local = parent * rotation * inverse;
    local.Orthonormalize(false);
    value.rotate = ToAngles(RotationMatrix(start.order, value.rotate) * local,
                            start.order, value.rotate);
  }

  // The pivot moves in the world, then the translation gets the same move in
  // the space of the parent.
  const GfVec3d arm =
      start.parent.Transform(value.translate + start.value.pivot) - drag.center;
  value.translate += inverse.TransformDir(rotation.TransformDir(arm) - arm +
                                          InWorld(drag, change.move));

  value.scale = GfCompMult(value.scale, change.scale);
  return value;
}

// How a write ended. Hidden: a layer stronger than the edit target sets the
// same attribute, so its value wins and the write has no effect.
enum class Written : std::uint8_t { Yes, No, Hidden };

// Writes an attribute, and reads it back: the stage must give what the layer of
// the edit target now has.
[[nodiscard]] Written Set(const UsdAttribute &attribute, const VtValue &value) {
  if (!attribute || !attribute.Set(value)) {
    return Written::No;
  }
  const UsdEditTarget &target = attribute.GetStage()->GetEditTarget();
  VtValue composed;
  return attribute.Get(&composed) &&
                 composed == target.GetLayer()->GetField(
                                 target.MapToSpecPath(attribute.GetPath()),
                                 SdfFieldKeys->Default)
             ? Written::Yes
             : Written::Hidden;
}

// Writes one op, in the precision that its attribute has.
[[nodiscard]] Written SetOp(const UsdPrim &prim, const TfToken &name,
                            const SdfValueTypeName &type,
                            const GfVec3d &value) {
  UsdAttribute attribute = prim.GetAttribute(name);
  if (!attribute) {
    attribute = prim.CreateAttribute(name, type, false);
  }
  return Set(attribute, attribute
                            ? VtValue::CastToTypeOf(
                                  VtValue(value),
                                  attribute.GetTypeName().GetDefaultValue())
                            : VtValue());
}

// Writes the ops `ops` of a prim, and its op order when it gets new ops.
[[nodiscard]] Written Write(const UsdPrim &prim, const Start &start,
                            const Components &value, unsigned ops) {
  // A bake writes all the values: the old ones are not read any more.
  if (start.bake) {
    ops = Translate | Rotate | Scale;
    if (value.pivot != GfVec3d(0.0)) {
      ops |= Pivot;
    }
  }
  Written written = Written::Yes;
  // The first write that does not end well stops the others.
  const auto write = [&](unsigned bit, const TfToken &name,
                         const SdfValueTypeName &type, const GfVec3d &what) {
    if (written == Written::Yes && (ops & bit) != 0) {
      written = SetOp(prim, name, type, what);
    }
  };
  write(Translate, TranslateName(), SdfValueTypeNames->Double3,
        value.translate);
  write(Pivot, PivotName(), SdfValueTypeNames->Float3, value.pivot);
  write(Rotate, RotateName(start.order), SdfValueTypeNames->Float3,
        value.rotate);
  write(Scale, ScaleName(), SdfValueTypeNames->Float3, value.scale);
  if (written != Written::Yes) {
    return written;
  }
  const unsigned all = start.ops | ops;
  if (!start.bake && all == start.ops) {
    return Written::Yes;
  }
  VtTokenArray order;
  if (start.reset) {
    order.push_back(UsdGeomXformOpTypes->resetXformStack);
  }
  if ((all & Translate) != 0) {
    order.push_back(TranslateName());
  }
  if ((all & Pivot) != 0) {
    order.push_back(PivotName());
  }
  if ((all & Rotate) != 0) {
    order.push_back(RotateName(start.order));
  }
  if ((all & Scale) != 0) {
    order.push_back(ScaleName());
  }
  if ((all & Pivot) != 0) {
    order.push_back(PivotName(true));
  }
  return Set(UsdGeomXformable(prim).CreateXformOpOrderAttr(), VtValue(order));
}

// Whether WriteAll() says that a shear is lost.
enum class Shears : std::uint8_t { Known, Warn };

// Writes the values after `change` to all the prims, in the edit target of the
// drag. It returns why it cannot, or an empty string.
[[nodiscard]] std::string WriteAll(const UsdStageWeakPtr &stage,
                                   const Drag &drag, const Change &change,
                                   unsigned ops, Shears shears) {
  const UsdEditContext context(stage, drag.target);
  for (const Start &start : drag.prims) {
    const UsdPrim prim = stage->GetPrimAtPath(start.path);
    // The next Execute() of a drag does not gather the prims again: an edit
    // from outside can have removed one, for example with the deactivation of
    // an ancestor.
    const Written written =
        prim ? Write(prim, start, Apply(drag, start, change), ops)
             : Written::No;
    if (written == Written::No) {
      return "cannot change " + start.path.GetString();
    }
    if (written == Written::Hidden) {
      return "a stronger layer sets the transform of " + start.path.GetString();
    }
    if (start.sheared && shears == Shears::Warn) {
      TF_WARN("The shear of the transform of %s is lost", start.path.GetText());
    }
  }
  return {};
}

} // namespace

std::optional<TransformTarget>
ReadTransformTarget(const UsdStageWeakPtr &stage) {
  const SdfPathSet selected = SelectedPaths(stage);
  const ParentTransforms parents =
      PrimsToEdit(stage, {selected.begin(), selected.end()});
  if (parents.empty()) {
    return std::nullopt;
  }
  TransformTarget target;
  std::vector<Start> prims;
  for (const auto &[path, parent] : parents) {
    target.prims.push_back(path);
    prims.push_back(ReadPrim(stage, path, parent));
  }
  SetFrame(prims, target.center, target.axes);
  const Components &first = prims.front().value;
  target.translate = first.translate;
  target.rotate = first.rotate;
  target.scale = first.scale;
  return target;
}

// Moves, rotates, and scales prims, in the layer of the edit target.
//
// All the values come from the prims as they were before the first edit, never
// from the result of the last Execute(). So many Execute() give the same result
// as one. When an op that was written is not needed any more, for example when
// a drag comes back to where it started, the specs of the layer go back to what
// they were, and the edit starts again.
class TransformAction final : public ActionBase {
public:
  TransformAction() {
    AddParameter({.name = TransformTokens->paths,
                  .text = "Prims",
                  .type = TfType::Find<SdfPathVector>()});
    AddParameter({.name = TransformTokens->move,
                  .text = "Move",
                  .defaultValue = VtValue(GfVec3d(0.0))});
    AddParameter({.name = TransformTokens->rotate,
                  .text = "Rotate",
                  .defaultValue = VtValue(GfVec3d(0.0))});
    AddParameter({.name = TransformTokens->scale,
                  .text = "Scale",
                  .defaultValue = VtValue(GfVec3d(1.0))});
  }
  // For the selected prims: a caller that gives the prims does not need it.
  [[nodiscard]] static bool CanExecute(Context &ctx) {
    return !SelectedPaths(GetValidStage(ctx)).empty();
  }
  ActionResult Execute(Context &ctx) override;

private:
  // Of the edits of the last Execute(). Empty when nothing is edited.
  std::optional<Drag> _drag;
  unsigned _ops = 0;
};

ActionResult TransformAction::Execute(Context &ctx) {
  const auto stage = GetValidStage(ctx);
  // The selected prims by default. They stay, also when the selection changes.
  if (FindParameter(TransformTokens->paths)->GetValue().IsEmpty()) {
    const SdfPathSet selected = SelectedPaths(stage);
    SetParameter(TransformTokens->paths,
                 VtValue(SdfPathVector(selected.begin(), selected.end())));
  }
  const auto &paths = Get<SdfPathVector>(TransformTokens->paths);
  Change change{.move = Get<GfVec3d>(TransformTokens->move),
                .rotate = Get<GfVec3d>(TransformTokens->rotate),
                .scale = Get<GfVec3d>(TransformTokens->scale)};
  for (std::size_t i = 0; i < 3; ++i) {
    change.scale[i] = std::max(change.scale[i], MinScale);
  }

  // HasLocalLayer() is false for a layer that only a reference brings. So with
  // an edit target in a reference, which nothing in the editor sets, one
  // Execute() works, and the next one fails.
  if (_drag) {
    // An edit from outside can remove the layer of the last edit.
    if (!stage->HasLocalLayer(_drag->target.GetLayer())) {
      return {.status = ActionStatus::Failed,
              .message = "the layer of the edit target left the stage"};
    }
    if (!_drag->target.GetLayer()->PermissionToEdit()) {
      return {.status = ActionStatus::Failed, .message = Locked};
    }
  }
  // The start of the last edit is still right, or a new one.
  // To restore and write again in each Execute() would need less state here.
  // But it removes the specs that the edit made and creates them again: USD
  // then sends a notice of a structure change at each move of the mouse, and
  // the stage, Hydra and the panels do work for it. So the specs stay, and go
  // only when one is not needed any more. Without Hydra, one Execute() takes
  // 0.03 ms instead of 0.05 ms for 1 prim, and 20 ms instead of 32 ms for 1000
  // prims. The cost in Hydra, the main reason, is not measured.
  std::optional<Drag> fresh;
  const bool reuse =
      _drag && _drag->paths == paths && (_ops & ~change.Ops(*_drag)) == 0;
  if (!reuse) {
    if (_drag) {
      Restore(*_drag);
    }
    fresh = Drag{.target = stage->GetEditTarget(), .paths = paths};
    std::string refusal = TargetRefusal(stage, fresh->target.GetLayer());
    if (refusal.empty()) {
      refusal = Gather(stage, *fresh);
    }
    if (!refusal.empty()) {
      return {.status = ActionStatus::Failed, .message = std::move(refusal)};
    }
  }
  const Drag &drag = reuse ? *_drag : *fresh;
  const unsigned ops = change.Ops(drag);
  // Without a change, for example at a press, nothing is edited or baked.
  if (ops != 0) {
    // Once: the later Execute() of the drag reuse the start.
    std::string failure = WriteAll(stage, drag, change, ops,
                                   reuse ? Shears::Known : Shears::Warn);
    if (!failure.empty()) {
      return {.status = ActionStatus::Failed, .message = std::move(failure)};
    }
  }
  // Only now: nothing can fail any more.
  if (ops == 0) {
    _drag.reset();
  } else if (fresh) {
    _drag = std::move(fresh);
  }
  _ops = ops;
  return {.status = ActionStatus::Adjustable};
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_ACTION(ED_NS::TransformAction)
