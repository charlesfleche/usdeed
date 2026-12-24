#pragma once

#include <pxr/pxr.h>
#include <usdeed/base/context/state.h>

#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/usd/collectionAPI.h>
#include <pxr/usd/usd/stage.h>

ED_NAMESPACE_OPEN_SCOPE

PXR_NS::SdfLayerRefPtr GetEditTargetLayer(Context &);

class StageState : public ContextStateBase {
public:
  StageState(Context &);
  virtual ~StageState() = default;

  PXR_NS::UsdStageWeakPtr GetStage();

  // The prim that holds the selection. It can be missing from the stage.
  static const PXR_NS::SdfPath &GetSelectionPrimPath();

  PXR_NS::UsdCollectionAPI GetSelectionCollection();

  static PXR_NS::UsdCollectionAPI
      GetSelectionCollection(PXR_NS::UsdStageWeakPtr);

private:
  // Set once, by the first GetStage(), then never changed: a context keeps its
  // stage. A new stage needs a new context.
  PXR_NS::UsdStageRefPtr _stage;
};

PXR_NS::UsdStageWeakPtr GetValidStage(Context &ctx);

ED_NAMESPACE_CLOSE_SCOPE
