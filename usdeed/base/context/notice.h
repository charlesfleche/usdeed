#pragma once

#include "usdeed/base/api.h"
#include "usdeed/base/context/context.h"
#include "usdeed/base/notice/base.h"
#include "usdeed/ed.h"

ED_NAMESPACE_OPEN_SCOPE

class ED_BASE_API ContextNotice : public BaseNotice {
public:
  explicit ContextNotice(Context &ctx);
  ~ContextNotice() override = default;

  [[nodiscard]] auto GetContext() const -> Context &;

private:
  ED_DISABLE_COPY_AND_ASSIGN(ContextNotice);

  Context &_ctx;
};

ED_NAMESPACE_CLOSE_SCOPE
