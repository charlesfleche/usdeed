#pragma once

#include "usdeed/base/api.h"
#include "usdeed/ed.h"

#include <cstdint>

ED_NAMESPACE_OPEN_SCOPE

class Context;

// What Execute() did.
enum class [[nodiscard]] ActionResult : std::uint8_t {
  Success,
  Failed,
  // The user stopped it: not an error.
  Cancelled,
};

// What the user starts. Each run has its own action object.
class ED_BASE_API ActionBase {
public:
  ActionBase() = default;
  virtual ~ActionBase() = default;

  virtual ActionResult Execute(Context &) = 0;

private:
  ED_DISABLE_COPY_AND_ASSIGN(ActionBase);
};

ED_NAMESPACE_CLOSE_SCOPE
