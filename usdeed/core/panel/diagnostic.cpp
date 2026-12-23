#include "usdeed/base/panel/base.h"
#include "usdeed/base/panel/type.h"

#include <pxr/base/plug/plugin.h>
#include <pxr/base/plug/registry.h>
#include <pxr/base/tf/diagnosticMgr.h>

#include <imgui.h>

#include <iostream>
#include <iterator>
#include <memory>
#include <mutex>
#include <vector>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

class _DiagnosticDelegate : public PXR_NS::TfDiagnosticMgr::Delegate {
public:
  enum Severity {
    Status = 1 << 1,
    Warning = 1 << 2,
    Error = 1 << 3,
  };

  typedef std::vector<std::pair<Severity, PXR_NS::TfDiagnosticBase>>
      Diagnostics;

  void IssueError(PXR_NS::TfError const &err) override {
    _AppendDiagnostic(Error, err);
  }

  void IssueFatalError(PXR_NS::TfCallContext const & /*context*/,
                       std::string const &msg) override {
    std::cerr << "Fatal: " << msg << std::endl;
  }

  void IssueStatus(PXR_NS::TfStatus const &status) override {
    _AppendDiagnostic(Status, status);
  }

  void IssueWarning(PXR_NS::TfWarning const &warning) override {
    _AppendDiagnostic(Warning, warning);
  }

  // Main thread only. The caller reads the result without the lock, because
  // drawing can emit a diagnostic, which would lock again on the same thread.
  const Diagnostics &GetDiagnostics() {
    std::lock_guard lock(_mutex);
    _diagnostics.insert(_diagnostics.end(),
                        std::make_move_iterator(_pending.begin()),
                        std::make_move_iterator(_pending.end()));
    _pending.clear();
    return _diagnostics;
  }

private:
  void _AppendDiagnostic(Severity severity,
                         const PXR_NS::TfDiagnosticBase &diagnostic) {
    std::lock_guard lock(_mutex);
    _pending.push_back({severity, diagnostic});
  }

  std::mutex _mutex;
  Diagnostics _pending; // Guarded by _mutex, filled from any thread.
  Diagnostics _diagnostics;
};

class Diagnostic : public PanelBase {
public:
  Diagnostic();
  virtual ~Diagnostic();

  void Draw(Context &) override;

private:
  std::unique_ptr<_DiagnosticDelegate> _delegate;
};

Diagnostic::Diagnostic() : _delegate(std::make_unique<_DiagnosticDelegate>()) {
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
      ImGui::Text("%s", TfEnum::GetDisplayName(severity).c_str());

      ImGui::TableSetColumnIndex(++column);
      ImGui::Text("%s", diagnostic.GetDiagnosticCodeAsString().c_str());

      ImGui::TableSetColumnIndex(++column);
      ImGui::Text("%s", diagnostic.GetCommentary().c_str());
      // }
    }
    ImGui::EndTable();
  }

  ImGui::End();
}

ED_NAMESPACE_CLOSE_SCOPE

TF_REGISTRY_FUNCTION(TfEnum) {
  TF_ADD_ENUM_NAME(ED_NS::_DiagnosticDelegate::Severity::Status, "Status");
  TF_ADD_ENUM_NAME(ED_NS::_DiagnosticDelegate::Severity::Warning, "Warning");
  TF_ADD_ENUM_NAME(ED_NS::_DiagnosticDelegate::Severity::Error, "Error");
}

REGISTER_PANEL(ED_NS::Diagnostic)
