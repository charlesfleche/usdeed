#include "usdeed/base/context/context.h"
#include "usdeed/base/panel/base.h"
#include "usdeed/base/panel/registry.h"
#include "usdeed/base/panel/type.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/registryManager.h>
#include <pxr/base/tf/type.h>
#include <pxr/pxr.h>

#include <cstdint>
#include <utility>
#include <vector>

PXR_NAMESPACE_USING_DIRECTIVE

namespace {
// One entry for each Draw: the panel and the context.
[[nodiscard]] auto Draws() -> std::vector<std::pair<int, uint64_t>> & {
  static std::vector<std::pair<int, uint64_t>> draws;
  return draws;
}
} // namespace

template <int Number> class TestPanel final : public ED_NS::PanelBase {
public:
  void Draw(ED_NS::Context &ctx) override {
    Draws().emplace_back(Number, ctx.GetId());
  }
};

using FirstPanel = TestPanel<1>;
using SecondPanel = TestPanel<2>;
REGISTER_PANEL(FirstPanel)
REGISTER_PANEL(SecondPanel)

// A panel type without a factory: the registry skips it.
class NoFactoryPanel final : public ED_NS::PanelBase {
public:
  void Draw(ED_NS::Context & /*ctx*/) override { TF_AXIOM(false); }
};

PXR_NAMESPACE_OPEN_SCOPE
TF_REGISTRY_FUNCTION(TfType) {
  TfType::Define<NoFactoryPanel, TfType::Bases<ED_NS::PanelBase>>();
}
PXR_NAMESPACE_CLOSE_SCOPE

auto main() -> int {
  auto &registry = ED_NS::PanelRegistry::GetInstance();
  ED_NS::Context ctx;
  registry.Draw(ctx);

  // The order of the panels is not specified.
  const auto contextId = ctx.GetId();
  TF_AXIOM(Draws().size() == 2);
  TF_AXIOM(Draws()[0].second == contextId && Draws()[1].second == contextId);
  TF_AXIOM(Draws()[0].first + Draws()[1].first == 3);

  // The same panels draw again.
  registry.Draw(ctx);
  TF_AXIOM(Draws().size() == 4);
  return 0;
}
