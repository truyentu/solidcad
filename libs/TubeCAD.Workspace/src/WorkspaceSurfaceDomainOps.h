// libs/TubeCAD.Workspace/src/WorkspaceSurfaceDomainOps.h
// Layer 2 reversible Surface/Sub-D Wave 1 domain executor (16 surface.* ops on PartDocument, ZERO VTK/QtGui).
#pragma once

#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/SubDCore/KeepOutClearanceEngine.h>
#include <TubeCAD/SubDCore/ScanRoiMeshCleaner.h>
#include <TubeCAD/SubDCore/WheelArchEnvelopeBuilder.h>

#include <QJsonObject>
#include <QString>

#include <memory>
#include <vector>

class QCryptographicHash;

namespace TubeCAD::Model {
class IFeature;
class PartDocument;
class SubDSurfaceFeature;
} // namespace TubeCAD::Model

namespace TubeCAD::Workspace {

class CadWorkspaceDocument;

namespace detail {

bool hasSurfaceDomainFeatures(const CadWorkspaceDocument& ws);
QJsonObject captureSurfaceDomainState(const CadWorkspaceDocument& ws);
bool restoreSurfaceDomainState(CadWorkspaceDocument& ws, const QJsonObject& snap, QString* errorOut = nullptr);
void appendSurfaceDomainDigest(QCryptographicHash& sha, const CadWorkspaceDocument& ws);

bool executeSurfaceDomainOp(CadWorkspaceDocument& ws,
                            const QString& domainTypeId,
                            const QString& name,
                            Model::ParamBag& inoutParams,
                            std::vector<int>& outCreatedPartFeatureIds,
                            QString* errorOut = nullptr);

// Companion ops (9..16) implemented in WorkspaceSurfaceBRepOps.cpp to respect <= 550-line ceiling.
bool executeSurfaceBRepDomainOp(CadWorkspaceDocument& ws,
                                const QString& domainTypeId,
                                const QString& name,
                                Model::ParamBag& inoutParams,
                                std::vector<int>& outCreatedPartFeatureIds,
                                QString* errorOut,
                                bool& outHandled);

// Shared helpers for WorkspaceSurfaceBRepOps & SandboxRpcSurfaceTools.
int parseSurfaceFeatureId(const Model::ParamBag& bag, const QString& key = QStringLiteral("featureId"));
Model::SubDSurfaceFeature* resolveSubDFeature(Model::PartDocument& doc,
                                              const Model::ParamBag& bag,
                                              const QString& key = QStringLiteral("featureId"));
Model::IFeature* resolveSurfaceTargetFeature(Model::PartDocument& doc,
                                             const Model::ParamBag& bag,
                                             const QString& key = QStringLiteral("targetFeatureId"));

SubDCore::CleanTriMesh buildSyntheticSurfaceMesh(const QString& preset,
                                                 double sizeXMm,
                                                 double sizeYMm,
                                                 double bulgeMm,
                                                 int gridU = 24,
                                                 int gridV = 20,
                                                 const Eigen::Vector3d& center = Eigen::Vector3d::Zero());

std::shared_ptr<const Scan::ScanBvh> buildOrFetchSurfaceTargetBvh(
    const CadWorkspaceDocument& ws,
    const Model::ParamBag& bag,
    SubDCore::CleanTriMesh* outCleanMesh = nullptr);

std::vector<SubDCore::KeepOutSourceMesh> collectSurfaceKeepOutSources(
    const CadWorkspaceDocument& ws,
    const Model::SubDSurfaceFeature& subd,
    double& outDefaultMinClearanceMm,
    std::vector<SubDCore::WheelArchEnvelope>& outWheelEnvelopes);

// Returns symmetry-expanded cage when MirrorDuplicate/InternalSymmetry is active, else subd.cage().
SubDCore::SubDCage effectiveSubDCageForQuery(const Model::SubDSurfaceFeature& subd);

} // namespace detail
} // namespace TubeCAD::Workspace
