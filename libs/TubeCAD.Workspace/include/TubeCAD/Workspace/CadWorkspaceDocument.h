// libs/TubeCAD.Workspace/include/TubeCAD/Workspace/CadWorkspaceDocument.h
// Layer 2 Unified Parametric Workspace Document (PartDocument + ScanState + TubeFrameAssembly, ZERO VTK/QtGui/QtWidgets).
#pragma once

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Persistence/ProjectSerializerV2.h>
#include <TubeCAD/Model/Transactions/CadTransaction.h>
#include <TubeCAD/Scan/ImmutableRawMesh.h>
#include <TubeCAD/Scan/ScanBvh.h>
#include <TubeCAD/SheetMetalCore/SheetMetalModel.h>
#include <TubeCAD/TubeCore/TubeFrameModel.h>
#include <TubeCAD/Workspace/FlightRecorder.h>

#include <QJsonObject>
#include <QString>

#include <memory>
#include <vector>

namespace TubeCAD::Workspace {

class CadWorkspaceDocument {
public:
    static constexpr int kSchemaVersionV2 = 2;
    static constexpr int kSchemaVersionV3 = 3;

    CadWorkspaceDocument();
    explicit CadWorkspaceDocument(Model::PartDocument* externalPartDoc);
    ~CadWorkspaceDocument();

    CadWorkspaceDocument(const CadWorkspaceDocument&) = delete;
    CadWorkspaceDocument& operator=(const CadWorkspaceDocument&) = delete;

    // === Unified Sub-Domains ===
    Model::PartDocument& partDocument() noexcept { return *m_partDoc; }
    const Model::PartDocument& partDocument() const noexcept { return *m_partDoc; }

    Model::ProjectScanRef& scanRef() noexcept { return m_scanRef; }
    const Model::ProjectScanRef& scanRef() const noexcept { return m_scanRef; }

    Model::ProjectScanStateV2& scanState() noexcept { return m_scanState; }
    const Model::ProjectScanStateV2& scanState() const noexcept { return m_scanState; }

    void setRawScanResources(std::shared_ptr<const Scan::ImmutableRawMesh> rawMesh,
                             std::shared_ptr<const Scan::ScanBvh> bvh);
    std::shared_ptr<const Scan::ImmutableRawMesh> rawScanMesh() const noexcept { return m_rawMesh; }
    std::shared_ptr<const Scan::ScanBvh> scanBvh() const noexcept { return m_scanBvh; }

    TubeCore::TubeFrameAssembly& tubeAssembly() noexcept { return m_tubeAssembly; }
    const TubeCore::TubeFrameAssembly& tubeAssembly() const noexcept { return m_tubeAssembly; }

    SheetMetalCore::SheetMetalAssembly& sheetMetalAssembly() noexcept { return m_sheetMetalAssembly; }
    const SheetMetalCore::SheetMetalAssembly& sheetMetalAssembly() const noexcept { return m_sheetMetalAssembly; }

    std::vector<int>& hiddenTubeMemberIds() noexcept { return m_hiddenTubeMemberIds; }
    const std::vector<int>& hiddenTubeMemberIds() const noexcept { return m_hiddenTubeMemberIds; }

    std::vector<Model::TopoRef>& rootTopoRefs() noexcept { return m_topoRefs; }
    const std::vector<Model::TopoRef>& rootTopoRefs() const noexcept { return m_topoRefs; }

    QJsonObject& legacyTubeData() noexcept { return m_legacyTubeData; }
    const QJsonObject& legacyTubeData() const noexcept { return m_legacyTubeData; }
    QJsonObject& rollCageData() noexcept { return m_rollCageData; }
    const QJsonObject& rollCageData() const noexcept { return m_rollCageData; }

    // === FlightRecorder Attachment ===
    void setFlightRecorder(FlightRecorder* recorder) noexcept { m_recorder = recorder; }
    FlightRecorder* flightRecorder() const noexcept { return m_recorder; }

    // === Unified Transaction Gateway & Fast Preview Fork ===
    Model::CadWorkspaceContext makeContext() noexcept;
    QString computeWorkspaceStateHash() const;
    std::unique_ptr<CadWorkspaceDocument> forkForSinglePreview() const;

    bool executeTransaction(const Model::CadTransaction& tx,
                            Model::ExecutedCadTransaction* outExecuted = nullptr,
                            QString* errorOut = nullptr,
                            const QString& selectionSummary = QString());
    bool undoExecutedTransaction(Model::ExecutedCadTransaction& executed, QString* errorOut = nullptr);
    bool redoExecutedTransaction(Model::ExecutedCadTransaction& executed, QString* errorOut = nullptr);

    // === Unified .tcproj Serialization (Reads v2 & v3, Writes v3 by default or v2 on demand) ===
    int lastLoadedSchemaVersion() const noexcept { return m_lastLoadedSchemaVersion; }
    void setEmbedCachedBrepZ(bool embed) noexcept { m_embedCachedBrepZ = embed; }
    bool embedCachedBrepZ() const noexcept { return m_embedCachedBrepZ; }
    const std::vector<QString>& lastLoadWarnings() const noexcept { return m_lastLoadWarnings; }

    QJsonObject serializeToJson(int schemaVersion = kSchemaVersionV3,
                                const QString& projectFilePath = QString()) const;
    bool deserializeFromJson(const QJsonObject& root,
                             const QString& projectFilePath = QString(),
                             QString* errorOut = nullptr);

    bool saveToFile(const QString& path,
                    int schemaVersion = kSchemaVersionV3,
                    QString* errorOut = nullptr) const;
    bool loadFromFile(const QString& path, QString* errorOut = nullptr);

private:
    std::unique_ptr<Model::PartDocument> m_ownedPartDoc;
    Model::PartDocument* m_partDoc = nullptr;
    Model::ProjectScanRef m_scanRef;
    Model::ProjectScanStateV2 m_scanState;
    std::shared_ptr<const Scan::ImmutableRawMesh> m_rawMesh;
    std::shared_ptr<const Scan::ScanBvh> m_scanBvh;
    TubeCore::TubeFrameAssembly m_tubeAssembly;
    SheetMetalCore::SheetMetalAssembly m_sheetMetalAssembly;
    std::vector<int> m_hiddenTubeMemberIds;
    std::vector<Model::TopoRef> m_topoRefs;
    QJsonObject m_legacyTubeData;
    QJsonObject m_rollCageData;
    FlightRecorder* m_recorder = nullptr;
    std::unique_ptr<Model::IWorkspaceDomainExecutor> m_domainExecutor;
    int m_lastLoadedSchemaVersion = kSchemaVersionV3;
    bool m_embedCachedBrepZ = true;
    std::vector<QString> m_lastLoadWarnings;
};

} // namespace TubeCAD::Workspace
