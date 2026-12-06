// libs/TubeCAD.Workspace/src/WorkspaceTubeV2DomainOps.h
// Internal Layer 2 Stage B-4 Tube/Weldments domain ops for CadTransaction::WorkspaceDomainOp (ZERO VTK/QtGui).
#pragma once

#include <TubeCAD/Model/Parametric/ParamTypes.h>
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>

#include <QString>
#include <vector>

namespace TubeCAD::Workspace::detail {

TubeCore::TubeSectionProfile parseTubeSectionProfile(const QString& s);
TubeCore::ProfileAlignment parseProfileAlignment(const QString& s);

bool executeTubeV2DomainOp(CadWorkspaceDocument& ws,
                           const QString& domainTypeId,
                           const QString& name,
                           Model::ParamBag& bag,
                           std::vector<int>& outCreatedPartFeatureIds,
                           QString* errorOut,
                           bool& outHandled);

} // namespace TubeCAD::Workspace::detail
