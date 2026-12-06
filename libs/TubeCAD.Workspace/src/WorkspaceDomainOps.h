// libs/TubeCAD.Workspace/src/WorkspaceDomainOps.h
// Layer 2 reversible TubeCore + ScanState domain executor for CadTransaction::WorkspaceDomainOp (ZERO VTK/QtGui).
#pragma once

#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>

class QCryptographicHash;

namespace TubeCAD::Workspace {

class CadWorkspaceDocument;

namespace detail {
QJsonObject captureScanDomainState(const CadWorkspaceDocument& ws);
bool restoreScanDomainState(CadWorkspaceDocument& ws, const QJsonObject& snap, QString* errorOut = nullptr);
void appendScanDomainDigest(QCryptographicHash& sha, const CadWorkspaceDocument& ws);
bool executeScanDomainOp(CadWorkspaceDocument& ws,
                         const QString& domainTypeId,
                         const QString& name,
                         Model::ParamBag& inoutParams,
                         QString* errorOut = nullptr);
} // namespace detail

class WorkspaceDomainExecutor final : public Model::IWorkspaceDomainExecutor {
public:
    explicit WorkspaceDomainExecutor(CadWorkspaceDocument* ws) noexcept : m_ws(ws) {}

    static void appendDomainGeometricDigest(QCryptographicHash& sha, const CadWorkspaceDocument& ws);

    QJsonObject captureDomainState() const override;
    bool restoreDomainState(const QJsonObject& snap, QString* errorOut = nullptr) override;
    bool executeDomainOp(const QString& domainTypeId,
                         const QString& name,
                         Model::ParamBag& inoutParams,
                         std::vector<int>& outCreatedPartFeatureIds,
                         QString* errorOut = nullptr) override;
    QString computeExtraDomainHash() const override;

private:
    CadWorkspaceDocument* m_ws = nullptr;
};

} // namespace TubeCAD::Workspace
