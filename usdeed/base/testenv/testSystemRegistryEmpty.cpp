// No system is registered in this program. testSystemRegistry registers some,
// and a registry is a singleton: this case needs its own program.

#include "usdeed/base/system/registry.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/errorMark.h>
#include <pxr/pxr.h>

PXR_NAMESPACE_USING_DIRECTIVE

auto main() -> int {
  const TfErrorMark mark;
  // Only a system can stop the loop: without one, RunSystems must not enter it.
  TF_AXIOM(ED_NS::SystemRegistry::GetInstance().RunSystems() != 0);
  TF_AXIOM(!mark.IsClean());
  mark.Clear();
  return 0;
}
