#pragma once

#include "usdeed/ed.h"

#include <pxr/base/tf/notice.h>

ED_NAMESPACE_OPEN_SCOPE

class BaseNotice : public PXR_NS::TfNotice {
public:
  BaseNotice() = default;
  ~BaseNotice() override = default;
};

ED_NAMESPACE_CLOSE_SCOPE
