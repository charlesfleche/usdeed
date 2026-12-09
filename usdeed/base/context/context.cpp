#include "usdeed/base/context/context.h"

#include <atomic>
#include <cstdint>

ED_NAMESPACE_OPEN_SCOPE

static uint64_t _NextID() {
  static std::atomic<uint64_t> counter{0};
  return ++counter;
}

Context::Context() : _id(_NextID()) {}

uint64_t Context::GetId() const { return _id; }

ED_NAMESPACE_CLOSE_SCOPE
