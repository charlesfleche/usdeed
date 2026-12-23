#pragma once

#include "usdeed/base/api.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/notice.h>
#include <pxr/pxr.h>

ED_NAMESPACE_OPEN_SCOPE

class ED_BASE_API BaseNotice : public PXR_NS::TfNotice {
public:
  BaseNotice() = default;
  ~BaseNotice() override = default;

private:
  ED_DISABLE_COPY_AND_ASSIGN(BaseNotice);
};

ED_NAMESPACE_CLOSE_SCOPE
