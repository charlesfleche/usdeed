#include "usdeed/base/command/base.h"
#include <usdeed/base/command/registry.h>

#include <pxr/base/tf/diagnostic.h>

#include <format>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

class EchoCommand : public CommandBase {
public:
  EchoCommand();

protected:
  virtual void _Do(Context &) override;
  virtual void _Undo(Context &) override;
};

EchoCommand::EchoCommand() : CommandBase() {
  static int val = 0;
  SetText(std::format("Echo {}", val));
  ++val;
}

void EchoCommand::_Do(Context &) { TF_STATUS("Do:" + GetText()); }

void EchoCommand::_Undo(Context &) { TF_STATUS("Undo:" + GetText()); }

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_COMMAND(ED_NS::EchoCommand)
