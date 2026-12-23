#include "usdeed/core/context/selection.h"
#include "usdeed/core/context/stage.h"
#include "usdeed/ed.h"
#include <usdeed/base/context/state.h>

#include <usdeed/base/context/context.h>
#include <usdeed/base/context/stateregistry.h>

#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/notice.h>
#include <pxr/base/tf/token.h>
#include <pxr/base/tf/weakPtr.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/usd/collectionAPI.h>
#include <pxr/usd/usd/collectionMembershipQuery.h>
#include <pxr/usd/usd/common.h>
#include <pxr/usd/usd/tokens.h>

#include <pxr/usd/usd/notice.h>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

namespace {

[[nodiscard]] UsdCollectionAPI
_GetSelectionCollection(const UsdStageWeakPtr &stage) {
  TF_AXIOM(stage);

  static const SdfPath prim_path("/Selection");
  static const SdfPath collection_path =
      prim_path.AppendProperty(TfToken("collection:selection"));

  if (auto col = UsdCollectionAPI::Get(stage, collection_path)) {
    return col;
  }

  auto col = UsdCollectionAPI::Apply(stage->DefinePrim(prim_path),
                                     TfToken("selection"));
  TF_AXIOM(col);

  col.CreateExpansionRuleAttr(VtValue(UsdTokens->explicitOnly));
  col.CreateIncludesRel();

  return col;
}

} // namespace

SelectionState::SelectionState(Context &ctx) : ContextStateBase(ctx) {
  noticeKey = TfNotice::Register(TfCreateWeakPtr(this),
                                 &SelectionState::_OnObjectsChangedNotice,
                                 _GetContext().Get<StageState>().GetStage());
}

SelectionState::~SelectionState() { TfNotice::Revoke(noticeKey); }

const UsdCollectionMembershipQuery &SelectionState::GetMembershipQuery() {
  _ComputeAndUpdateIfNeeded();
  return query;
}

const SdfPathSet &SelectionState::GetIncludedPathSet() {
  _ComputeAndUpdateIfNeeded();
  return paths;
}

void SelectionState::_SetDirty() { dirty = true; }

// TODO: optimize this
void SelectionState::_OnObjectsChangedNotice(
    const UsdNotice::ObjectsChanged &notice) {
  auto collection =
      _GetSelectionCollection(_GetContext().Get<StageState>().GetStage());
  if (notice.HasChangedFields(collection.GetPrim()) ||
      !notice.GetResyncedPaths().empty()) {
    _SetDirty();
  }
}

void SelectionState::_ComputeAndUpdateIfNeeded() {
  if (!dirty) {
    return;
  }
  auto stage = _GetContext().Get<StageState>().GetStage();
  query = _GetSelectionCollection(stage).ComputeMembershipQuery();
  paths = UsdCollectionAPI ::ComputeIncludedPaths(query, stage);

  dirty = false;
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_CONTEXT_STATE(ED_NS::SelectionState)
