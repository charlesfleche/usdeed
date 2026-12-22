#include "usdeed/base/context/notice.h"

#include "usdeed/base/context/context.h"
#include "usdeed/base/notice/base.h"
#include "usdeed/ed.h"

ED_NAMESPACE_OPEN_SCOPE

ContextNotice::ContextNotice(Context &ctx) : _ctx(ctx) {}

Context &ContextNotice::GetContext() { return _ctx; }

ED_NAMESPACE_CLOSE_SCOPE
