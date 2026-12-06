// libs/TubeCAD.Workspace/include/TubeCAD/Workspace/TubeCenterlineGraphExporter.h
// Layer 2 deterministic 1D Beam centerline_graph JSON exporter for TubeFrameAssembly (Phase P0-1, ZERO VTK/QtGui).
#pragma once

#include <TubeCAD/TubeCore/TubeFrameModel.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>

#include <QJsonObject>

#include <vector>

namespace TubeCAD::Workspace {

class TubeCenterlineGraphExporter {
public:
    static QJsonObject exportGraph(const CadWorkspaceDocument& ws,
                                   double junctionSearchPadMm = 5.0);

    static QJsonObject exportAssemblyGraph(const TubeCore::TubeFrameAssembly& assembly,
                                           const std::vector<int>& hiddenMemberIds = {},
                                           double junctionSearchPadMm = 5.0);
};

} // namespace TubeCAD::Workspace
