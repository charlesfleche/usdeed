#pragma once

#include "usdeed/base/context/context.h"
#include "usdeed/base/notice/base.h"

ED_NAMESPACE_OPEN_SCOPE

class ContextNotice : public BaseNotice {
public:
  ContextNotice(Context &);
  virtual ~ContextNotice() = default;

  // TODO: is it possible to prevent copy / assign ?

  Context &GetContext() const;

private:
  Context &_ctx;
};

ED_NAMESPACE_CLOSE_SCOPE
