#include "usdeed/base/command/base.h"
#include "usdeed/base/command/registry.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/errorMark.h>
#include <pxr/base/tf/type.h>
#include <pxr/pxr.h>

#include <set>

PXR_NAMESPACE_USING_DIRECTIVE

// Not in a namespace: its TfType name is then the class name.
class TestCommand final : public ED_NS::CommandBase {
public:
  void Redo() override {}
  void Undo() override {}
};

REGISTER_COMMAND(TestCommand)

int main() {
  const auto &registry = ED_NS::CommandRegistry::GetInstance();
  TF_AXIOM(&registry == &ED_NS::CommandRegistry::GetInstance());

  const TfType type = TfType::Find<TestCommand>();

  std::set<TfType> types;
  ED_NS::CommandRegistry::GetAllCommandTypes(types);
  TF_AXIOM(types == std::set<TfType>{type});

  // No plugin declares the type, so the label is the type name.
  const TfErrorMark mark;
  TF_AXIOM(ED_NS::CommandRegistry::GetCommandLabel(type) == "TestCommand");
  TF_AXIOM(mark.IsClean());

  // Each call makes a new command.
  const auto byType = ED_NS::CreateNewCommand(type);
  const auto byClass = ED_NS::CreateNewCommand<TestCommand>();
  TF_AXIOM(dynamic_cast<TestCommand *>(byType.get()));
  TF_AXIOM(byClass && byType.get() != byClass.get());

  byClass->SetText("text");
  TF_AXIOM(byClass->GetText() == "text");
  return 0;
}
