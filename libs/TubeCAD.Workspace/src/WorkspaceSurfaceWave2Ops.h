// libs/TubeCAD.Workspace/src/WorkspaceSurfaceWave2Ops.h
// Layer 2 reversible Surface/Sub-D Wave 2 domain ops (11 ops) & undoable wave2Ext state helpers (ZERO VTK/QtGui).
#pragma once

#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>
#include <TubeCAD/SubDCore/SubDDimensionSolver.h>
#include <TubeCAD/SubDCore/SubDTopologyOps.h>
#include <TubeCAD/SurfaceBRep/ISubDToBRepBridge.h>

#include <QJsonObject>
#include <QString>

#include <unordered_map>
#include <vector>

class QCryptographicHash;

namespace TubeCAD::Model {
class SubDSurfaceFeature;
} // namespace TubeCAD::Model

namespace TubeCAD::Workspace {

class CadWorkspaceDocument;

namespace detail {

// Executes the 11 Surface/Sub-D Wave 2 WorkspaceDomainOps (SF-02/10/22/24/28/31).
bool executeSurfaceWave2DomainOp(CadWorkspaceDocument& ws,
                                 const QString& domainTypeId,
                                 const QString& name,
                                 Model::ParamBag& inoutParams,
                                 std::vector<int>& outCreatedPartFeatureIds,
                                 QString* errorOut,
                                 bool& outHandled);

// Executes advanced Wave 2 ops 8..11 (g2_match, 3d_curve, power_shell, dimension_solve).
bool executeSurfaceWave2AdvDomainOp(CadWorkspaceDocument& ws,
                                    const QString& domainTypeId,
                                    const QString& name,
                                    Model::ParamBag& inoutParams,
                                    std::vector<int>& outCreatedPartFeatureIds,
                                    QString* errorOut,
                                    bool& outHandled);

// Shared Wave 2 op parsers & preset helper.
void applyWave2ConvertPreset(const QString& preset, SurfaceBRep::BRepConversionOptions& co);
std::vector<SubDCore::EdgePair> parseWave2EdgePairsJson(const QString& jsonStr);
bool parseWave2IntDoubleMapJson(const QString& jsonStr, std::unordered_map<int, double>& out);

// Reversible Undo/Redo state capture & restore for SubDSurfaceFeature::wave2Ext().
void captureSubDWave2State(const Model::SubDSurfaceFeature& f, QJsonObject& ioObj);
void restoreSubDWave2State(Model::SubDSurfaceFeature& f, const QJsonObject& obj);

// Appends SubD3DCurveFeature geometric digest into workspace state hash.
void appendSubD3DCurveDomainDigest(QCryptographicHash& sha, const CadWorkspaceDocument& ws);

// Shared JSON parser for Dimension-Driven Sub-D constraints (used by DomainOp & RPC check tool).
bool parseWave2DimConstraintsJson(const QString& jsonStr,
                                  std::vector<SubDCore::SubDDimensionConstraint>& outConstraints,
                                  QString* errorOut = nullptr);

} // namespace detail
} // namespace TubeCAD::Workspace
