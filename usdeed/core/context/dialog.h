#pragma once

#include "usdeed/core/context/action.h"
#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/parameter.h>
#include <usdeed/base/context/state.h>

#include <pxr/base/tf/token.h>
#include <pxr/base/tf/type.h>
#include <pxr/pxr.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

ED_NAMESPACE_OPEN_SCOPE

// If the dialog shows the parameters of an action after its run.
enum class DialogMode : std::uint8_t { Open, Skip };

// What the dialog of the parameters shows. It is closed, or it asks for the
// required values of an action before its run, or it changes the last run.
class DialogState final : public ContextStateBase {
public:
  // An action that waits for its required values.
  struct Request final {
    PXR_NS::TfType type;
    std::string label;
    // What the action asks, or nothing.
    std::string question;
    // The names of the parameters to ask for.
    std::vector<PXR_NS::TfToken> missing;
    // With the values of the caller, and the ones that the user edits.
    std::unique_ptr<ActionBase> action;
    DialogMode mode;
  };

  explicit DialogState(Context &ctx);
  ~DialogState() override = default;

  // What a button of the UI does. Nothing if the action cannot run. Else the
  // last run ends, and the action runs, or first waits for the answer to its
  // question and for its required values. The question is about what is there
  // now.
  // With DialogMode::Open, GetRun() then gives the run. The panel draws it if
  // it has a widget for one of its parameters.
  void Run(const PXR_NS::TfType &type, const ParameterValues &values = {},
           DialogMode mode = DialogMode::Open);

  // The "Run" button of the request: runs it with its values. Nothing without a
  // request.
  void Accept();

  // Null when there is none. The dialog can edit its values.
  [[nodiscard]] Request *GetRequest();

  // The run that the dialog shows, or null. It is null also when the run ended:
  // an other action, Undo(), or Redo().
  [[nodiscard]] const ActionState::RunInfo *GetRun();

  // Closes the dialog, and ends its run.
  void Close();

private:
  ED_DISABLE_COPY_AND_ASSIGN(DialogState);

  // Runs the action, and shows what stays of the request or of the run.
  void Start(std::unique_ptr<ActionBase> action, DialogMode mode);

  std::optional<Request> _request;
  // The number of the run that the dialog was opened for. 0 is none.
  std::uint64_t _run = 0;
};

ED_NAMESPACE_CLOSE_SCOPE
