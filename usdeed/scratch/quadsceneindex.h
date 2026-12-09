#pragma once

#include <pxr/imaging/hd/dataSource.h>
#include <pxr/imaging/hd/sceneIndex.h>

#include <string>

namespace usdeed {

PXR_NS::HdSceneIndexBaseRefPtr AppendQuadSceneIndexCallback(
    void *appState, const std::string &renderInstanceId,
    const PXR_NS::HdSceneIndexBaseRefPtr &inputScene,
    const PXR_NS::HdContainerDataSourceHandle &inputArgs);

}
