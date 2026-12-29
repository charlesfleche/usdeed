// A parameter of an action: its setter, and the setter of an action by name.

#include "usdeed/base/action/base.h"
#include "usdeed/base/action/parameter.h"
#include "usdeed/ed.h"

#include <pxr/base/gf/vec3d.h>
#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/errorMark.h>
#include <pxr/base/tf/token.h>
#include <pxr/base/tf/type.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>

#include <functional>
#include <limits>
#include <string>
#include <utility>

PXR_NAMESPACE_USING_DIRECTIVE

namespace {

// The numbers are the values of the test.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

class ParameterAction final : public ED_NS::ActionBase {
public:
  ParameterAction() {
    AddParameter({.name = TfToken("size"),
                  .text = "Size",
                  .value = VtValue(1.0),
                  .soft = {.min = 1.0, .max = 2.0},
                  .hard = {.min = 0.0, .max = 10.0}});
  }
  ED_NS::ActionResult Execute(ED_NS::Context & /*ctx*/) override {
    return ED_NS::ActionResult::Success();
  }
};

// `set` returns false, with an error that has `reason`.
void CheckRefused(const std::function<bool()> &set, const std::string &reason) {
  const TfErrorMark mark;
  TF_AXIOM(!set());
  TF_AXIOM(!mark.IsClean());
  TF_AXIOM(mark.GetBegin()->GetCommentary().find(reason) != std::string::npos);
  mark.Clear();
}

void TestSetter() {
  ED_NS::Parameter size({.name = TfToken("size"),
                         .text = "Size",
                         .value = VtValue(1.0),
                         .soft = {.min = 1.0, .max = 2.0},
                         .hard = {.min = 0.0, .max = 10.0}});
  TF_AXIOM(size.GetType() == TfType::Find<double>());
  TF_AXIOM(size.GetText() == "Size" && size.GetSoftLimits().max == 2.0);
  // A soft limit does not stop a value, and a hard limit is inside.
  for (const double right : {0.0, 3.0, 10.0}) {
    TF_AXIOM(size.Set(VtValue(right)) && size.GetValue() == VtValue(right));
  }
  for (const auto &[wrong, reason] :
       {std::pair{VtValue(2), "size is a double, not a int"},
        std::pair{VtValue(-1.0), "size is out of range"},
        std::pair{VtValue(11.0), "size is out of range"},
        std::pair{VtValue(std::numeric_limits<double>::quiet_NaN()),
                  "size is not a number"}}) {
    CheckRefused([&] { return size.Set(wrong); }, reason);
    TF_AXIOM(size.GetValue() == VtValue(10.0));
  }
  // Not set: the type stays.
  TF_AXIOM(size.Set(VtValue()) && size.GetValue().IsEmpty());
  TF_AXIOM(size.GetType() == TfType::Find<double>());

  // Without a default, and with a vector.
  ED_NS::Parameter position(
      {.name = TfToken("position"), .type = TfType::Find<GfVec3d>()});
  TF_AXIOM(position.GetValue().IsEmpty());
  CheckRefused(
      [&] {
        return position.Set(VtValue(
            GfVec3d(0.0, std::numeric_limits<double>::quiet_NaN(), 0.0)));
      },
      "position is not a number");
  TF_AXIOM(position.Set(VtValue(GfVec3d(1.0))));

  // A limit on a type without a number.
  ED_NS::Parameter name({.name = TfToken("name"),
                         .type = TfType::Find<std::string>(),
                         .hard = {.max = 1.0}});
  CheckRefused([&] { return name.Set(VtValue(std::string("a"))); },
               "name is out of range");

  // A wrong default is refused.
  const TfErrorMark mark;
  const ED_NS::Parameter wrong(
      {.name = TfToken("wrong"), .value = VtValue(2.0), .hard = {.max = 1.0}});
  TF_AXIOM(!mark.IsClean() && wrong.GetValue().IsEmpty());
  mark.Clear();
}

void TestByName() {
  ParameterAction action;
  const TfToken size("size");
  const TfToken unknown("unknown");
  TF_AXIOM(action.Get<double>(size) == 1.0);
  TF_AXIOM(action.SetParameter(size, VtValue(2.0)));
  TF_AXIOM(action.Get<double>(size) == 2.0);
  TF_AXIOM(action.WhyNotSet(size, VtValue(3.0)).empty());
  TF_AXIOM(action.WhyNotSet(size, VtValue(-1.0)) == "size is out of range");
  TF_AXIOM(action.WhyNotSet(unknown, VtValue(1.0)) ==
           "there is no parameter unknown");
  CheckRefused([&] { return action.SetParameter(unknown, VtValue(1.0)); },
               "there is no parameter unknown");
  CheckRefused([&] { return action.SetParameter(size, VtValue(-1.0)); },
               "size is out of range");
  TF_AXIOM(action.Get<double>(size) == 2.0);
}

// NOLINTEND(cppcoreguidelines-avoid-magic-numbers,readability-magic-numbers)

} // namespace

int main() {
  const TfErrorMark mark;
  TestSetter();
  TestByName();
  TF_AXIOM(mark.IsClean());
}
