#pragma once

#include "usdeed/base/context/context.h"
#include "usdeed/base/notice/base.h"

ED_NAMESPACE_OPEN_SCOPE

class ContextNotice : public BaseNotice {
public:
  explicit ContextNotice(Context &ctx);
  ~ContextNotice() override = default;

  // TODO: is it possible to prevent copy / assign ?

  Context &GetContext();

private:
  // A notice lives only while TfNotice sends it: the context outlives it.
  // NOLINTNEXTLINE(cppcoreguidelines-avoid-const-or-ref-data-members)
  Context &_ctx;
};

ED_NAMESPACE_CLOSE_SCOPE
