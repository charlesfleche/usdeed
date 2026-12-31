// The active tool of a context, and the Set Active Tool action.

#include "usdeed/core/action/tool.h"
#include "usdeed/core/action/types.h"
#include "usdeed/core/context/action.h"
#include "usdeed/core/context/tool.h"
#include "usdeed/core/context/viewport.h"
#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/registry.h>
#include <usdeed/base/command/stack.h>
#include <usdeed/base/context/context.h>
#include <usdeed/base/tool/base.h>
#include <usdeed/base/tool/registry.h>

#include <pxr/base/plug/plugin.h>
#include <pxr/base/plug/registry.h>
#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/errorMark.h>
#include <pxr/base/tf/token.h>
#include <pxr/base/tf/type.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>
#include <pxr/usd/sdf/path.h>

#include <set>
#include <utility>

PXR_NAMESPACE_USING_DIRECTIVE

// The numbers are the values of the tests.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
namespace {

// What the test tools did.
struct Counts final {
  int alive = 0;
  int made = 0;
  int updates = 0;
};

Counts &Count() {
  static Counts counts;
  return counts;
}

} // namespace

template <int Number> class TestTool final : public ED_NS::ToolBase {
public:
  TestTool() {
    ++Count().alive;
    ++Count().made;
  }
  ~TestTool() override { --Count().alive; }
  void Update(ED_NS::Context & /*ctx*/) override { Count().updates += Number; }

private:
  ED_DISABLE_COPY_AND_ASSIGN(TestTool);
};

using FirstTool = TestTool<1>;
using SecondTool = TestTool<100>;
REGISTER_TOOL(FirstTool)
REGISTER_TOOL(SecondTool)

namespace {

// Runs Set Active Tool as the Tools panel does.
ED_NS::ActionResult SetTool(ED_NS::Context &ctx, const TfToken &name) {
  auto action = ED_NS::ActionRegistry::CreateAction(
      ED_NS::ActionTypeTokens->setActiveTool);
  TF_AXIOM(action);
  TF_AXIOM(
      action->SetParameter(ED_NS::SetActiveToolTokens->tool, VtValue(name)));
  return ctx.Get<ED_NS::ActionState>().Run(std::move(action));
}

[[nodiscard]] TfType Active(ED_NS::Context &ctx) {
  return ctx.Get<ED_NS::ToolState>().GetActiveType();
}

void TestSetActive() {
  const TfToken first(TfType::Find<FirstTool>().GetTypeName());
  const TfToken second(TfType::Find<SecondTool>().GetTypeName());
  {
    ED_NS::Context ctx;
    auto &tools = ctx.Get<ED_NS::ToolState>();
    TF_AXIOM(Active(ctx).IsUnknown());
    tools.Update();

    // Activate. Its object is made then, and updated.
    TF_AXIOM(SetTool(ctx, first) == ED_NS::ActionStatus::Done);
    TF_AXIOM(Active(ctx) == TfType::Find<FirstTool>());
    tools.Update();
    TF_AXIOM(Count().alive == 1 && Count().updates == 1);

    // Again: the same object, and its meshes stay.
    auto &viewport = ctx.Get<ED_NS::ViewportState>();
    viewport.SetMesh(SdfPath("/Tool/Mesh"), {});
    TF_AXIOM(SetTool(ctx, first) == ED_NS::ActionStatus::Done);
    TF_AXIOM(Count().alive == 1 && Count().made == 1);
    TF_AXIOM(viewport.HasMeshes());

    // Replace.
    TF_AXIOM(SetTool(ctx, second) == ED_NS::ActionStatus::Done);
    TF_AXIOM(Active(ctx) == TfType::Find<SecondTool>());
    TF_AXIOM(!viewport.HasMeshes());
    tools.Update();
    TF_AXIOM(Count().alive == 1 && Count().updates == 101);

    // A wrong name: an unknown one, and one of another kind of type. The
    // active tool stays.
    for (const char *wrong :
         {"NoSuchTool", ED_NS::ActionTypeTokens->setActiveTool.GetText()}) {
      const TfErrorMark mark;
      TF_AXIOM(SetTool(ctx, TfToken(wrong)) == ED_NS::ActionStatus::Failed);
      TF_AXIOM(!mark.IsClean());
      mark.Clear();
      TF_AXIOM(Active(ctx) == TfType::Find<SecondTool>());
      TF_AXIOM(Count().alive == 1);
    }

    // Without a name, as from the Actions panel: the active tool stays.
    {
      const TfErrorMark mark;
      TF_AXIOM(
          ctx.Get<ED_NS::ActionState>().Run(ED_NS::ActionRegistry::CreateAction(
              ED_NS::ActionTypeTokens->setActiveTool)) ==
          ED_NS::ActionStatus::Failed);
      mark.Clear();
      TF_AXIOM(Active(ctx) == TfType::Find<SecondTool>());
    }

    // Turn off: an empty name.
    TF_AXIOM(SetTool(ctx, TfToken()) == ED_NS::ActionStatus::Done);
    TF_AXIOM(Active(ctx).IsUnknown());
    TF_AXIOM(Count().alive == 0);
    tools.Update();
    TF_AXIOM(Count().updates == 101);

    // None of this is in the undo stack.
    TF_AXIOM(ctx.Get<ED_NS::ActionState>().GetCommandStack().GetSize() == 0);

    TF_AXIOM(SetTool(ctx, first) == ED_NS::ActionStatus::Done);
    // A new context, as New Stage makes, has no tool.
    ED_NS::Context next;
    TF_AXIOM(Active(next).IsUnknown());
  }
  // The context destroys its tool.
  TF_AXIOM(Count().alive == 0);
}

// The list of the tools does not load a plugin: the first activation does.
void TestLazyLoad() {
  const auto plugins =
      PlugRegistry::GetInstance().RegisterPlugins(ED_LAZY_PLUGINFO);
  TF_AXIOM(plugins.size() == 1);

  std::set<TfType> types;
  ED_NS::ToolRegistry::GetAllToolTypes(types);
  const TfType type = TfType::FindByName("LazyTool");
  TF_AXIOM(types.contains(type));
  TF_AXIOM(ED_NS::ToolRegistry::GetToolLabel(type) == "Lazy Tool");
  // Without a displayName: the name of the type.
  TF_AXIOM(ED_NS::ToolRegistry::GetToolLabel(TfType::Find<FirstTool>()) ==
           TfType::Find<FirstTool>().GetTypeName());
  TF_AXIOM(!plugins.front()->IsLoaded());

  ED_NS::Context ctx;
  TF_AXIOM(SetTool(ctx, TfToken("LazyTool")) == ED_NS::ActionStatus::Done);
  TF_AXIOM(plugins.front()->IsLoaded());
}

} // namespace

int main() {
  const TfErrorMark mark;
  TestSetActive();
  TestLazyLoad();
  TF_AXIOM(mark.IsClean());
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)
