#include "usdeed/base/context/context.h"
#include "usdeed/base/context/notice.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/pxr.h>

PXR_NAMESPACE_USING_DIRECTIVE

// No Send(): TfNotice needs a TfType for the notice, and none is defined.
int main() {
  ED_NS::Context ctx;
  ED_NS::ContextNotice notice(ctx);
  TF_AXIOM(&notice.GetContext() == &ctx);
  return 0;
}
