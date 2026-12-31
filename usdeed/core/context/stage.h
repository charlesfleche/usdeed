#pragma once

#include "usdeed/ed.h"
#include <pxr/pxr.h>
#include <usdeed/base/context/state.h>

#include <pxr/usd/sdf/declareHandles.h>
// Declares SdfLayerHandle, as many headers of Sdf do.
#include <pxr/usd/sdf/layerUtils.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/usd/collectionAPI.h>
#include <pxr/usd/usd/common.h>

#include <string>
#include <vector>

ED_NAMESPACE_OPEN_SCOPE

[[nodiscard]] PXR_NS::SdfLayerRefPtr GetEditTargetLayer(Context &ctx);

class StageState final : public ContextStateBase {
public:
  explicit StageState(Context &ctx);
  ~StageState() override = default;

  [[nodiscard]] PXR_NS::UsdStageWeakPtr GetStage();

  // The prim that holds the selection. It can be missing from the stage.
  [[nodiscard]] static const PXR_NS::SdfPath &GetSelectionPrimPath();

  // The collection that holds the selection, or an invalid one when nothing was
  // selected yet. A read does not edit the stage.
  [[nodiscard]] static PXR_NS::UsdCollectionAPI
  GetSelectionCollection(const PXR_NS::UsdStageWeakPtr &stage);

  // The same collection, made in the layer of the edit target when the stage
  // does not have it.
  [[nodiscard]] static PXR_NS::UsdCollectionAPI
  MakeSelectionCollection(const PXR_NS::UsdStageWeakPtr &stage);

  // The layers of the stage with unsaved changes, without the session layers,
  // which are never saved.
  [[nodiscard]] static std::vector<PXR_NS::SdfLayerHandle>
  GetUnsavedLayers(const PXR_NS::UsdStageWeakPtr &stage);

  // The targets of this collection: also the inactive prims, which the
  // collection does not include.
  [[nodiscard]] static PXR_NS::SdfPathSet
  GetSelectedPaths(const PXR_NS::UsdStageWeakPtr &stage);

private:
  ED_DISABLE_COPY_AND_ASSIGN(StageState);

  // Set once, by the first GetStage(), then never changed: a context keeps its
  // stage. A new stage needs a new context.
  PXR_NS::UsdStageRefPtr _stage;
};

[[nodiscard]] PXR_NS::UsdStageWeakPtr GetValidStage(Context &ctx);

// The first root prim "/<name><i>", from `index`, that the stage does not have.
// It reads the stage, not a counter: an undo frees a name, and a file can have
// one. `index` is then the next one to try.
[[nodiscard]] PXR_NS::SdfPath FreeRootPath(const PXR_NS::UsdStageWeakPtr &stage,
                                           const std::string &name, int &index);

ED_NAMESPACE_CLOSE_SCOPE
