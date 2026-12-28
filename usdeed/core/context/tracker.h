#pragma once

#include "usdeed/core/undo/diff.h"
#include "usdeed/core/undo/recorder.h"
#include "usdeed/ed.h"
#include <usdeed/base/context/state.h>

#include <pxr/base/tf/refPtr.h>
#include <pxr/base/tf/weakBase.h>
#include <pxr/pxr.h>
#include <pxr/usd/sdf/declareHandles.h>
#include <pxr/usd/sdf/notice.h>
#include <pxr/usd/usd/common.h>
#include <pxr/usd/usd/notice.h>

#include <map>

ED_NAMESPACE_OPEN_SCOPE

// Keeps a Recorder on each layer that the stage of the context uses, and
// records all of them together.
class TrackerState final : public ContextStateBase, public PXR_NS::TfWeakBase {
public:
  struct Record {
    LayersDiff diff;
    // An edit was not recorded: the diff is not all that changed.
    bool missed = false;
  };

  explicit TrackerState(Context &ctx);
  ~TrackerState() override = default;

  void Start();
  [[nodiscard]] bool IsRecording() const;
  // What changed since Start(). Call it outside of an SdfChangeBlock: the
  // notices of the block come at its end.
  [[nodiscard]] Record Stop();

private:
  ED_DISABLE_COPY_AND_ASSIGN(TrackerState);

  void Add(const PXR_NS::SdfLayerHandle &layer);
  // Adds the new layers. Outside of a recording, also removes the old ones.
  void Sync();

  void OnObjectsChanged(const PXR_NS::UsdNotice::ObjectsChanged &notice);
  void OnLayersDidChange(const PXR_NS::SdfNotice::LayersDidChange &notice);

  PXR_NS::UsdStageWeakPtr _stage;
  std::map<PXR_NS::SdfLayerHandle, PXR_NS::TfRefPtr<Recorder>> _recorders;
  bool _recording = false;
  bool _missed = false;
};

ED_NAMESPACE_CLOSE_SCOPE
