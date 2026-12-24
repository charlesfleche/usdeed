#include "usdeed/base/context/notice.h"

ED_NAMESPACE_OPEN_SCOPE

ContextNotice::ContextNotice(Context &ctx) : BaseNotice(), _ctx(ctx) {}

Context &ContextNotice::GetContext() const { return _ctx; }

ED_NAMESPACE_CLOSE_SCOPE
