#pragma once

#include "usdeed/ed.h"
#include <pxr/pxr.h>
#include <usdeed/base/context/state.h>

#include <pxr/usd/sdf/declareHandles.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/usd/collectionAPI.h>
#include <pxr/usd/usd/common.h>

ED_NAMESPACE_OPEN_SCOPE

[[nodiscard]] auto GetEditTargetLayer(Context &ctx) -> PXR_NS::SdfLayerRefPtr;

class StageState final : public ContextStateBase {
public:
  explicit StageState(Context &ctx);
  ~StageState() override = default;

  [[nodiscard]] auto GetStage() -> PXR_NS::UsdStageWeakPtr;

  // The prim that holds the selection. It can be missing from the stage.
  [[nodiscard]] static auto GetSelectionPrimPath() -> const PXR_NS::SdfPath &;

  [[nodiscard]] auto GetSelectionCollection() -> PXR_NS::UsdCollectionAPI;

  [[nodiscard]] static auto
  GetSelectionCollection(const PXR_NS::UsdStageWeakPtr &stage)
      -> PXR_NS::UsdCollectionAPI;

private:
  ED_DISABLE_COPY_AND_ASSIGN(StageState);

  // Set once, by the first GetStage(), then never changed: a context keeps its
  // stage. A new stage needs a new context.
  PXR_NS::UsdStageRefPtr _stage;
};

[[nodiscard]] auto GetValidStage(Context &ctx) -> PXR_NS::UsdStageWeakPtr;

ED_NAMESPACE_CLOSE_SCOPE
