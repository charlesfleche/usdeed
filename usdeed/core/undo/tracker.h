#pragma once

#include "usdeed/core/undo/diff.h"
#include "usdeed/core/undo/recorder.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/refPtr.h>
#include <pxr/base/tf/weakBase.h>
#include <pxr/pxr.h>
#include <pxr/usd/sdf/declareHandles.h>
#include <pxr/usd/sdf/notice.h>
#include <pxr/usd/usd/common.h>
#include <pxr/usd/usd/notice.h>

#include <map>

ED_NAMESPACE_OPEN_SCOPE

// Keeps a Recorder on each layer that a stage uses, and on the one of its edit
// target, and records all of them together.
class LayerTracker final : public PXR_NS::TfWeakBase {
public:
  struct Record {
    LayersDiff diff;
    // An edit was not recorded: the diff is not all that changed.
    bool missed = false;
  };

  explicit LayerTracker(PXR_NS::UsdStageWeakPtr stage);
  ~LayerTracker() = default;

  void Start();
  [[nodiscard]] bool IsRecording() const;
  // What changed since Start(). Call it outside of an SdfChangeBlock: the
  // notices of the block come at its end.
  [[nodiscard]] Record Stop();

  // Also records `layer`, which the stage can have left. It stays up to the
  // next recording.
  void Add(const PXR_NS::SdfLayerHandle &layer);

  // True if a layer, also one that is not tracked, was edited outside of a
  // recording since the last call.
  [[nodiscard]] bool TakeOutsideEdit();

  // True if no layer was edited since Start(), also without a record of it.
  [[nodiscard]] bool IsUntouched() const;

private:
  ED_DISABLE_COPY_AND_ASSIGN(LayerTracker);

  // Adds the new layers. Outside of a recording, also removes the old ones.
  void Sync();

  void OnObjectsChanged(const PXR_NS::UsdNotice::ObjectsChanged &notice);
  void OnLayersDidChange(const PXR_NS::SdfNotice::LayersDidChange &notice);

  PXR_NS::UsdStageWeakPtr _stage;
  std::map<PXR_NS::SdfLayerHandle, PXR_NS::TfRefPtr<Recorder>> _recorders;
  bool _recording = false;
  bool _missed = false;
  bool _outsideEdit = false;
};

ED_NAMESPACE_CLOSE_SCOPE
