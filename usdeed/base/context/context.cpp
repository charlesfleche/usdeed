#include "usdeed/base/context/context.h"

#include "usdeed/ed.h"
#include <atomic>
#include <cstdint>

ED_NAMESPACE_OPEN_SCOPE

namespace {
[[nodiscard]] auto NextID() -> uint64_t {
  static std::atomic<uint64_t> counter{0};
  return ++counter;
}
} // namespace

Context::Context() : _id(NextID()) {}

auto Context::GetId() const -> uint64_t { return _id; }

ED_NAMESPACE_CLOSE_SCOPE
