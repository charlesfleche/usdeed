#pragma once

#include "usdeed/ed.h"
#include <pxr/base/tf/weakBase.h>
#include <pxr/pxr.h>
#include <usdeed/base/context/state.h>

#include <pxr/base/tf/notice.h>
#include <pxr/usd/sdf/path.h>
#include <pxr/usd/usd/collectionMembershipQuery.h>
#include <pxr/usd/usd/notice.h>

ED_NAMESPACE_OPEN_SCOPE
// TfNotice only calls a class that derives from TfWeakBase, which has data.
// NOLINTNEXTLINE(misc-multiple-inheritance)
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

  void SetDirty();

  void OnObjectsChangedNotice(const PXR_NS::UsdNotice::ObjectsChanged &notice);
  void ComputeAndUpdateIfNeeded();

  bool dirty = true;
  PXR_NS::TfNotice::Key noticeKey;
  PXR_NS::UsdCollectionMembershipQuery query;
  PXR_NS::SdfPathSet paths;
};

ED_NAMESPACE_CLOSE_SCOPE
