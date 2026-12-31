#pragma once

#include "usdeed/ed.h"
#include <pxr/pxr.h>

#include <pxr/base/tf/token.h>
#include <pxr/base/vt/value.h>
#include <pxr/usd/sdf/declareHandles.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/sdf/types.h>

#include <cstdint>
#include <map>
#include <vector>

ED_NAMESPACE_OPEN_SCOPE

// The way of a step in the history.
enum class Direction : std::uint8_t { Undo, Redo };

// What changed in one layer between Recorder::Start() and Recorder::Stop(): for
// each path and field, the value before and the value after. It holds its
// layer.
class Diff final {
public:
  [[nodiscard]] bool IsEmpty() const;

  // True if the layer is still as the diff left it: all the values of the diff
  // are the ones after (to undo), or before (to redo).
  [[nodiscard]] bool CanUndo() const;
  [[nodiscard]] bool CanRedo() const;

  // False, and the layer does not change, if it cannot be done.
  bool Undo();
  bool Redo();

  // Adds a diff of the same layer, recorded after this one.
  void Merge(const Diff &later);

private:
  friend class Recorder;
  friend class LayersDiff;

  template <typename T> struct Change {
    T before{};
    T after{};
  };

  using Samples = std::map<double, Change<PXR_NS::VtValue>>;

  struct Spec {
    // SdfSpecTypeUnknown: there is no spec.
    Change<PXR_NS::SdfSpecType> type;
    std::map<PXR_NS::TfToken, Change<PXR_NS::VtValue>> fields;
    // Never together with the timeSamples field, which holds all of them.
    Samples samples;
    // All the fields that the spec had before are in `fields`: an other one did
    // not exist. Only used while recording.
    bool complete = false;
  };

  explicit Diff(const PXR_NS::SdfLayerHandle &layer);

  // Read the values before an edit. Only the first call for a value counts.
  [[nodiscard]] Spec &Record(const PXR_NS::SdfPath &path);
  void RecordField(const PXR_NS::SdfPath &path, const PXR_NS::TfToken &field);
  void RecordSample(const PXR_NS::SdfPath &path, double time);
  // All of a spec that is made, deleted, or moved.
  void RecordSpec(const PXR_NS::SdfPath &path);
  // Reads the values after the edits.
  void Finish();

  // Removes what did not change.
  void Prune();

  [[nodiscard]] PXR_NS::VtValue Sample(const PXR_NS::SdfPath &path,
                                       double time) const;
  // The value of the timeSamples field with `samples` set in it.
  [[nodiscard]] static PXR_NS::VtValue
  WithSamples(const PXR_NS::VtValue &field, const Samples &samples,
              PXR_NS::VtValue Change<PXR_NS::VtValue>::*side);

  [[nodiscard]] bool CanApply(Direction direction) const;
  // Without a check: CanApply() must be true.
  void Apply(Direction direction);

  PXR_NS::SdfLayerRefPtr _layer;
  // Sorted: a path comes before all the paths below it.
  std::map<PXR_NS::SdfPath, Spec> _specs;
};

// What changed in several layers: at most one diff for each.
class LayersDiff final {
public:
  [[nodiscard]] bool IsEmpty() const;

  // True if it is true for all the layers.
  [[nodiscard]] bool CanUndo() const;
  [[nodiscard]] bool CanRedo() const;

  // False, and no layer changes, if one of them cannot be done.
  bool Undo();
  bool Redo();

  // Adds the changes of a layer that has none here yet.
  void Add(Diff diff);

  // The layers that changed.
  [[nodiscard]] std::vector<PXR_NS::SdfLayerHandle> GetLayers() const;

  // Adds changes that were recorded after these ones, in any layers.
  void Merge(LayersDiff later);

private:
  // Checks all the layers before the first change.
  bool Apply(Direction direction);

  std::vector<Diff> _diffs;
};

ED_NAMESPACE_CLOSE_SCOPE
