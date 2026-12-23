#pragma once

#include "usdeed/ed.h"
#include <pxr/base/tf/weakBase.h>
#include <pxr/pxr.h>
#include <usdeed/base/context/state.h>

#include <pxr/base/tf/notice.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/usd/collectionAPI.h>
#include <pxr/usd/usd/notice.h>

ED_NAMESPACE_OPEN_SCOPE
class SelectionState final : public ContextStateBase,
                             public PXR_NS::TfWeakBase {
public:
  explicit SelectionState(Context &ctx);
  ~SelectionState() override;

  [[nodiscard]] const PXR_NS::UsdCollectionMembershipQuery &
  GetMembershipQuery();
  [[nodiscard]] const PXR_NS::SdfPathSet &GetIncludedPathSet();

private:
  ED_DISABLE_COPY_AND_ASSIGN(SelectionState);

  void _SetDirty();

  void _OnObjectsChangedNotice(const PXR_NS::UsdNotice::ObjectsChanged &notice);
  void _ComputeAndUpdateIfNeeded();

  bool dirty = true;
  PXR_NS::TfNotice::Key noticeKey;
  PXR_NS::UsdCollectionMembershipQuery query;
  PXR_NS::SdfPathSet paths;
};

ED_NAMESPACE_CLOSE_SCOPE
