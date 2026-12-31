#include "usdeed/core/action/stage.h"
#include "usdeed/core/context/stage.h"

#include "usdeed/ed.h"
#include <usdeed/base/action/base.h>
#include <usdeed/base/action/parameter.h>
#include <usdeed/base/action/registry.h>
#include <usdeed/base/context/context.h>
#include <usdeed/base/context/manager.h>

#include <pxr/base/tf/pathUtils.h>
#include <pxr/base/tf/staticTokens.h>
#include <pxr/base/tf/type.h>
#include <pxr/base/vt/value.h>
#include <pxr/pxr.h>
#include <pxr/usd/sdf/declareHandles.h>
#include <pxr/usd/sdf/fileFormat.h>
#include <pxr/usd/sdf/layer.h>
#include <pxr/usd/usd/stage.h>

#include <filesystem>
#include <memory>
#include <string>
#include <system_error>
#include <vector>

PXR_NAMESPACE_USING_DIRECTIVE

ED_NAMESPACE_OPEN_SCOPE

// The macro of OpenUSD declares it so.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
TF_DEFINE_PUBLIC_TOKENS(StageTokens, (path)(discard));

namespace {

// The absolute path of `path`, without "..", or nothing when its folder does
// not exist. Export() lets the system follow a link before "..", but
// SetIdentifier() removes "link/.." as text: they would name two files.
[[nodiscard]] std::string AbsolutePath(const std::string &path) {
  const std::filesystem::path named(path);
  std::error_code error;
  const auto folder = std::filesystem::canonical(
      named.has_parent_path() ? named.parent_path()
                              : std::filesystem::path("."),
      error);
  if (error || !std::filesystem::is_directory(folder, error)) {
    return {};
  }
  return (folder / named.filename()).string();
}

// Why `path` is not the name of a file for a layer in memory, or nothing.
[[nodiscard]] std::string WhyNotName(const SdfLayerHandle &layer,
                                     const std::string &path) {
  // First the name: with format arguments, the text does not end as the file.
  std::string file;
  SdfLayer::FileFormatArguments arguments;
  if (SdfLayer::IsAnonymousLayerIdentifier(path) ||
      !SdfLayer::SplitIdentifier(path, &file, &arguments) ||
      !arguments.empty()) {
    return "this is not the name of a file";
  }
  // Save() writes the format of the layer, whatever the name says.
  const std::string extension =
      layer->GetFileFormat()->GetPrimaryFileExtension();
  if (TfGetExtension(path) != extension) {
    return "the name must end with ." + extension;
  }
  return {};
}

// Why a layer in memory cannot get the file AbsolutePath() gave, or nothing. A
// folder that cannot be written is not here: the write says it.
[[nodiscard]] std::string WhyNotFile(const std::string &absolute) {
  // Save() would make the folder.
  if (absolute.empty()) {
    return "there is no such folder";
  }
  if (static_cast<bool>(SdfLayer::Find(absolute))) {
    return "a layer of this file is open";
  }
  return {};
}

[[nodiscard]] ActionResult Save(const SdfLayerHandle &layer) {
  return layer->Save() ? ActionResult{.status = ActionStatus::Done}
                       : ActionResult{.status = ActionStatus::Failed,
                                      .message = "cannot save \"" +
                                                 layer->GetIdentifier() + "\""};
}

// Gives a file to a layer in memory, and saves it there. After a failed check
// or Export(), the layer is as it was. When Save() fails after SetIdentifier(),
// the layer keeps its new file.
ActionResult SaveAs(const SdfLayerHandle &layer, const std::string &path) {
  const std::string absolute = AbsolutePath(path);
  std::string why = WhyNotName(layer, path);
  if (why.empty()) {
    why = WhyNotFile(absolute);
  }
  if (!why.empty()) {
    return {.status = ActionStatus::Failed,
            .message = "cannot save to \"" + path + "\": " + why};
  }
  // The file first, without a change of the layer: a layer cannot get back the
  // identifier of a layer in memory.
  if (!layer->Export(absolute)) {
    return {.status = ActionStatus::Failed,
            .message = "cannot write \"" + absolute + "\""};
  }
  layer->SetIdentifier(absolute);
  return Save(layer);
}

} // namespace

// Saves the layers of the stage to their files, and asks nothing before. The
// session layers are not saved. The stage keeps the same layers, so the undo
// stack stays valid. A save is not an edit: it adds no entry.
class SaveStageAction final : public ActionBase {
public:
  SaveStageAction() {
    AddParameter({.name = StageTokens->path,
                  .text = "Path (.usda)",
                  .type = TfType::Find<std::string>()});
  }
  [[nodiscard]] static bool CanExecute(Context & /*ctx*/) { return true; }
  ActionResult Execute(Context &ctx) override;
};

ActionResult SaveStageAction::Execute(Context &ctx) {
  const auto stage = GetValidStage(ctx);
  const SdfLayerHandle root = stage->GetRootLayer();
  const VtValue &given = FindParameter(StageTokens->path)->GetValue();
  if (root->IsAnonymous() &&
      (given.IsEmpty() || given.UncheckedGet<std::string>().empty())) {
    return {.status = ActionStatus::NeedsInput,
            .message = "The stage has no file: give its path."};
  }
  // A layer with a file needs no path. There is no "Save as": do not save to
  // an other file without a word. The path that gave the file, for example a
  // relative one, stays right after a failure.
  if (!root->IsAnonymous() && !given.IsEmpty()) {
    const auto &path = given.UncheckedGet<std::string>();
    if (!path.empty() && path != root->GetIdentifier() &&
        AbsolutePath(path) != root->GetIdentifier()) {
      return {.status = ActionStatus::Failed,
              .message = "the stage is saved to \"" + root->GetIdentifier() +
                         "\", not to \"" + path + "\""};
    }
  }
  ActionResult saved = root->IsAnonymous()
                           ? SaveAs(root, given.UncheckedGet<std::string>())
                           : Save(root);
  if (saved != ActionStatus::Done) {
    return saved;
  }
  // The other layers. Save() returns nothing, and only warns about a layer in
  // memory, which has no file: the layers that still have changes tell.
  stage->Save();
  std::string unsaved;
  for (const SdfLayerHandle &layer : StageState::GetUnsavedLayers(stage)) {
    unsaved += " " + layer->GetIdentifier();
  }
  return unsaved.empty()
             ? ActionResult{.status = ActionStatus::Done}
             : ActionResult{.status = ActionStatus::Failed,
                            .message = "these layers are not saved:" + unsaved};
}

// Starts again with an empty stage in memory. A context keeps its stage, so the
// new stage needs a new context: the undo history and the selection are lost
// with the old one.
class NewStageAction final : public ActionBase {
public:
  NewStageAction() {
    AddParameter({.name = StageTokens->discard,
                  .text = "Discard unsaved changes",
                  .type = TfType::Find<bool>()});
  }
  [[nodiscard]] static bool CanExecute(Context & /*ctx*/) { return true; }

  // The same context as the one of the start of the app. The main loop takes it
  // between two iterations, and then destroys the old one.
  ActionResult Execute(Context &ctx) override {
    const VtValue &discard = FindParameter(StageTokens->discard)->GetValue();
    // A script cannot lose changes without saying so.
    if (!(discard.IsHolding<bool>() && discard.UncheckedGet<bool>()) &&
        !StageState::GetUnsavedLayers(GetValidStage(ctx)).empty()) {
      return {.status = ActionStatus::NeedsInput,
              .message =
                  "The stage has unsaved changes. A new stage loses them."};
    }
    ContextManager::GetInstance().SetNextContext(std::make_unique<Context>());
    return {.status = ActionStatus::Done};
  }
};

ED_NAMESPACE_CLOSE_SCOPE

REGISTER_ACTION(ED_NS::NewStageAction)
REGISTER_ACTION(ED_NS::SaveStageAction)
