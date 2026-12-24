#include "usdeed/core/context/selection.h"
#include "usdeed/core/context/stage.h"

#include <usdeed/base/context/context.h>
#include <usdeed/base/context/stateregistry.h>

#include <pxr/base/tf/notice.h>
#include <pxr/base/tf/weakPtr.h>
#include <pxr/usd/usd/collectionAPI.h>
#include <pxr/usd/usd/common.h>

#include <pxr/usd/usd/notice.h>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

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
  // Do not call GetSelectionCollection() here: it can edit the stage.
  if (notice.HasChangedFields(StageState::GetSelectionPrimPath()) ||
      !notice.GetResyncedPaths().empty()) {
    _SetDirty();
  }
}

void SelectionState::_ComputeAndUpdateIfNeeded() {
  if (!dirty) {
    return;
  }
  auto stage = _GetContext().Get<StageState>().GetStage();
  query = StageState::GetSelectionCollection(stage).ComputeMembershipQuery();
  paths = UsdCollectionAPI ::ComputeIncludedPaths(query, stage);

  dirty = false;
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_CONTEXT_STATE(ED_NS::SelectionState)
