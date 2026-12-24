#pragma once

#include "usdeed/base/api.h"
#include "usdeed/ed.h"

#include <string>

ED_NAMESPACE_OPEN_SCOPE

class ED_BASE_API CommandBase {
public:
  CommandBase() = default;
  virtual ~CommandBase() = default;

  virtual void Redo() = 0;
  virtual void Undo() = 0;

  [[nodiscard]] auto GetText() const -> const std::string &;
  void SetText(std::string &&text);

  [[nodiscard]] auto IsObsolete() const -> bool;
  void SetObsolete();

private:
  ED_DISABLE_COPY_AND_ASSIGN(CommandBase);

  std::string _text;
  bool _obsolete = false;
};

ED_NAMESPACE_CLOSE_SCOPE
