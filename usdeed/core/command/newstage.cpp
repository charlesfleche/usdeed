#include <usdeed/base/command/registry.h>
#include <usdeed/base/context/context.h>
#include <usdeed/base/context/manager.h>

#include <pxr/usd/usd/stage.h>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

class NewStageCommand : public CommandBase {
public:
  NewStageCommand();
  virtual ~NewStageCommand() = default;

protected:
  virtual void _Do(Context &) override;
  virtual void _Undo(Context &) override;
};

NewStageCommand::NewStageCommand() : CommandBase() {
  SetText("New Stage");
  SetObsolete(true);
}

void NewStageCommand::_Do(Context &) {
  auto newContext = std::make_unique<Context>();
  ContextManager::GetInstance().SetNextContext(std::move(newContext));

  TF_AXIOM(IsObsolete());
}

void NewStageCommand::_Undo(Context &) {
  TF_AXIOM(IsObsolete());
  TF_CODING_ERROR("NewStageCommand::Undo should never be called");
}

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_COMMAND(ED_NS::NewStageCommand)
