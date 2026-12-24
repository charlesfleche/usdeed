#include "usdeed/base/context/context.h"
#include "usdeed/base/context/notice.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/notice.h>
#include <pxr/base/tf/weakBase.h>
#include <pxr/base/tf/weakPtr.h>
#include <pxr/pxr.h>

PXR_NAMESPACE_USING_DIRECTIVE

namespace {

class Listener final : public TfWeakBase {
public:
  void OnNotice(const ED_NS::ContextNotice &notice) {
    _context = &notice.GetContext();
  }

  [[nodiscard]] auto GetContext() const -> const ED_NS::Context * {
    return _context;
  }

private:
  const ED_NS::Context *_context = nullptr;
};

} // namespace

auto main() -> int {
  ED_NS::Context ctx;
  Listener listener;
  TfNotice::Register(TfCreateWeakPtr(&listener), &Listener::OnNotice);

  // Send() needs the TfType of the notice.
  const ED_NS::ContextNotice notice(ctx);
  notice.Send();
  TF_AXIOM(listener.GetContext() == &ctx);
  return 0;
}
