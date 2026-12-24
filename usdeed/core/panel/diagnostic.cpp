#include "usdeed/base/panel/base.h"
#include "usdeed/base/panel/type.h"
#include "usdeed/ed.h"

#include <pxr/base/tf/callContext.h>
#include <pxr/base/tf/diagnostic.h>
#include <pxr/base/tf/diagnosticBase.h>
#include <pxr/base/tf/diagnosticLite.h>
#include <pxr/base/tf/diagnosticMgr.h>
#include <pxr/base/tf/enum.h>
#include <pxr/base/tf/error.h>
#include <pxr/base/tf/registryManager.h>
#include <pxr/base/tf/status.h>
#include <pxr/base/tf/warning.h>
#include <pxr/pxr.h>

#include <imgui.h>

#include <cstdint>
#include <iostream>
#include <iterator>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

namespace {

class DiagnosticDelegate final : public PXR_NS::TfDiagnosticMgr::Delegate {
public:
  enum Severity : std::uint8_t {
    Status = 1 << 1,
    Warning = 1 << 2,
    Error = 1 << 3,
  };

  using Diagnostics =
      std::vector<std::pair<Severity, PXR_NS::TfDiagnosticBase>>;

  void IssueError(PXR_NS::TfError const &err) override {
    AppendDiagnostic(Error, err);
  }

  void IssueFatalError(PXR_NS::TfCallContext const & /*context*/,
                       std::string const &msg) override {
    std::cerr << "Fatal: " << msg << '\n';
  }

  void IssueStatus(PXR_NS::TfStatus const &status) override {
    AppendDiagnostic(Status, status);
  }

  void IssueWarning(PXR_NS::TfWarning const &warning) override {
    AppendDiagnostic(Warning, warning);
  }

  // Main thread only. The caller reads the result without the lock, because
  // drawing can emit a diagnostic, which would lock again on the same thread.
  [[nodiscard]] const Diagnostics &GetDiagnostics() {
    const std::lock_guard lock(_mutex);
    _diagnostics.insert(_diagnostics.end(),
                        std::make_move_iterator(_pending.begin()),
                        std::make_move_iterator(_pending.end()));
    _pending.clear();
    return _diagnostics;
  }

private:
  void AppendDiagnostic(Severity severity,
                        const PXR_NS::TfDiagnosticBase &diagnostic) {
    const std::lock_guard lock(_mutex);
    _pending.emplace_back(severity, diagnostic);
  }

  std::mutex _mutex;
  Diagnostics _pending; // Guarded by _mutex, filled from any thread.
  Diagnostics _diagnostics;
};

} // namespace

class Diagnostic final : public PanelBase {
public:
  Diagnostic();
  ~Diagnostic() override;

  void Draw(Context &ctx) override;

private:
  ED_DISABLE_COPY_AND_ASSIGN(Diagnostic);

  std::unique_ptr<DiagnosticDelegate> _delegate;
};

Diagnostic::Diagnostic() : _delegate(std::make_unique<DiagnosticDelegate>()) {
  TfDiagnosticMgr::GetInstance().AddDelegate(_delegate.get());
  TF_STATUS("Registered diagnostic delegate");
}

Diagnostic::~Diagnostic() {
  TfDiagnosticMgr::GetInstance().RemoveDelegate(_delegate.get());
}

void Diagnostic::Draw(Context & /*ctx*/) {
  // int severities = _severities;

  // auto cb = [&](DiagnosticDelegate::Severity s) {
  //   if (ImGui::CheckboxFlags(TfEnum::GetName(s).c_str(), &severities, s))
  //   {
  //     std::unique_ptr<Command> cmd =
  //     std::make_unique<SetSeverityCommand>(this, severities);
  //     stack.Push(std::move(cmd));
  //   }
  // };

  // ImGui::Begin("Logs");

  // cb(DiagnosticDelegate::Severity::Status);
  // ImGui::SameLine();
  // cb(DiagnosticDelegate::Severity::Warning);
  // ImGui::SameLine();
  // cb(DiagnosticDelegate::Severity::Error);

  ImGui::Begin("Diagnostic");

  if (ImGui::BeginTable("Diagnostics", 3)) {
    TF_AXIOM(_delegate);

    for (const auto &[severity, diagnostic] : _delegate->GetDiagnostics()) {
      // if (_severities & severity) {
      ImGui::TableNextRow();

      int column = -1;

      ImGui::TableSetColumnIndex(++column);
      ImGui::TextUnformatted(TfEnum::GetDisplayName(severity).c_str());

      ImGui::TableSetColumnIndex(++column);
      ImGui::TextUnformatted(diagnostic.GetDiagnosticCodeAsString().c_str());

      ImGui::TableSetColumnIndex(++column);
      ImGui::TextUnformatted(diagnostic.GetCommentary().c_str());
      // }
    }
    ImGui::EndTable();
  }

  ImGui::End();
}

ED_NAMESPACE_CLOSE_SCOPE

TF_REGISTRY_FUNCTION(TfEnum) {
  TF_ADD_ENUM_NAME(ED_NS::DiagnosticDelegate::Severity::Status, "Status");
  TF_ADD_ENUM_NAME(ED_NS::DiagnosticDelegate::Severity::Warning, "Warning");
  TF_ADD_ENUM_NAME(ED_NS::DiagnosticDelegate::Severity::Error, "Error");
}

REGISTER_PANEL(ED_NS::Diagnostic)
