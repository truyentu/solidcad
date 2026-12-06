// libs/TubeCAD.Workspace/src/CadWorkspaceDocument.cpp
// Layer 2 Unified CadWorkspaceDocument (.tcproj v2 backward read + .tcproj v3 canonical read/write, 0% VTK/QtGui).
#include <TubeCAD/Workspace/CadWorkspaceDocument.h>
#include "WorkspaceSurfaceDomainOps.h"

#include <TubeCAD/Model/Features/ExtrudeUpToStl.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>
#include <TubeCAD/SheetMetalCore/SheetMetalCodec.h>
#include <TubeCAD/TubeCore/TubeFrameCodec.h>
#include <TubeCAD/Workspace/BRepTopologyExtractor.h>
#include "WorkspaceDomainOps.h"

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSaveFile>

namespace TubeCAD::Workspace {

namespace {
void setErr(QString* out, const QString& msg)
{
    if (out) *out = msg;
}

std::optional<Model::StlExtrudeTarget> buildStlTargetFromScan(
    const std::shared_ptr<const Scan::ImmutableRawMesh>& rawMesh,
    const std::shared_ptr<const Scan::ScanBvh>& bvh,
    const Model::ProjectScanStateV2& scanState)
{
    if (!rawMesh || !bvh) return std::nullopt;
    Model::StlExtrudeTarget tgt;
    tgt.rawMesh = rawMesh;
    tgt.bvh = bvh;
    tgt.transform = scanState.transform;
    if (scanState.cropActive) {
        tgt.cropBox = scanState.cropBox;
    }
    if (!scanState.hiddenTriangleFlags.empty()) {
        tgt.hiddenFlags = std::make_shared<const std::vector<std::uint8_t>>(scanState.hiddenTriangleFlags);
    }
    return tgt;
}
} // namespace

CadWorkspaceDocument::CadWorkspaceDocument()
    : m_ownedPartDoc(std::make_unique<Model::PartDocument>())
    , m_partDoc(m_ownedPartDoc.get())
    , m_domainExecutor(std::make_unique<WorkspaceDomainExecutor>(this))
{
}

CadWorkspaceDocument::CadWorkspaceDocument(Model::PartDocument* externalPartDoc)
    : m_ownedPartDoc(externalPartDoc ? nullptr : std::make_unique<Model::PartDocument>())
    , m_partDoc(externalPartDoc ? externalPartDoc : m_ownedPartDoc.get())
    , m_domainExecutor(std::make_unique<WorkspaceDomainExecutor>(this))
{
}

CadWorkspaceDocument::~CadWorkspaceDocument() = default;

void CadWorkspaceDocument::setRawScanResources(std::shared_ptr<const Scan::ImmutableRawMesh> rawMesh,
                                               std::shared_ptr<const Scan::ScanBvh> bvh)
{
    m_rawMesh = std::move(rawMesh);
    m_scanBvh = std::move(bvh);
    if (m_partDoc) {
        if (const auto tgt = buildStlTargetFromScan(m_rawMesh, m_scanBvh, m_scanState); tgt.has_value()) {
            m_partDoc->rebindUpToStlTargets(*tgt);
            m_partDoc->recompute();
        }
    }
}

Model::CadWorkspaceContext CadWorkspaceDocument::makeContext() noexcept
{
    return Model::CadWorkspaceContext{
        m_partDoc,
        m_rawMesh.get(),
        m_scanBvh.get(),
        buildStlTargetFromScan(m_rawMesh, m_scanBvh, m_scanState),
        m_domainExecutor.get()
    };
}

QString CadWorkspaceDocument::computeWorkspaceStateHash() const
{
    QCryptographicHash sha(QCryptographicHash::Sha256);
    sha.addData(Model::CadTransactionExecutor::computeDocumentStateHash(*m_partDoc).toLatin1());
    if (m_tubeAssembly.members().empty() && m_scanState.empty() && m_hiddenTubeMemberIds.empty() &&
        m_sheetMetalAssembly.empty() && !detail::hasSurfaceDomainFeatures(*this)) {
        sha.addData("|tube:0|scan:0:1.000000:NC");
    } else {
        WorkspaceDomainExecutor::appendDomainGeometricDigest(sha, *this);
    }
    return QString::fromLatin1(sha.result().toHex().left(24));
}

std::unique_ptr<CadWorkspaceDocument> CadWorkspaceDocument::forkForSinglePreview() const
{
    auto forkDoc = std::make_unique<CadWorkspaceDocument>();
    const QJsonObject snap = serializeToJson(kSchemaVersionV3);
    forkDoc->m_rawMesh = m_rawMesh;
    forkDoc->m_scanBvh = m_scanBvh;
    forkDoc->deserializeFromJson(snap);
    return forkDoc;
}

bool CadWorkspaceDocument::executeTransaction(const Model::CadTransaction& tx,
                                              Model::ExecutedCadTransaction* outExecuted,
                                              QString* errorOut,
                                              const QString& selectionSummary)
{
    Model::CadTransaction resolvedTx = tx;
    if (!BRepTopologyExtractor::resolveTransactionHandles(resolvedTx, *this, errorOut)) {
        return false;
    }
    Model::CadWorkspaceContext ctx = makeContext();
    Model::ExecutedCadTransaction localExec;
    Model::ExecutedCadTransaction& dst = outExecuted ? *outExecuted : localExec;
    if (!Model::CadTransactionExecutor::execute(resolvedTx, ctx, dst, errorOut)) {
        return false;
    }

    if (m_recorder && m_recorder->isEnabled()) {
        bool allValid = true;
        for (const auto* f : m_partDoc->features()) {
            if (f && !f->isSuppressed() && !f->isValid()) {
                allValid = false;
                break;
            }
        }
        FlightTraceRecordInfo info;
        info.txId = dst.transaction().txId;
        info.stateHashBefore = dst.stateHashBefore();
        info.stateHashAfter = dst.stateHashAfter();
        info.transaction = dst.transaction();
        info.rebuildValid = allValid;
        info.activeBodyCount = m_partDoc->bodyRegistry().activeCount();
        info.selectionSummary = selectionSummary;
        m_recorder->recordTransactionCommitted(info);
    }
    return true;
}

bool CadWorkspaceDocument::undoExecutedTransaction(Model::ExecutedCadTransaction& executed, QString* errorOut)
{
    const QString hashBeforeTx = executed.stateHashBefore();
    const Model::CadTransaction txCopy = executed.transaction();
    Model::CadWorkspaceContext ctx = makeContext();
    if (!executed.undo(ctx, errorOut)) return false;

    if (m_recorder && m_recorder->isEnabled()) {
        const QString hashRestored = Model::CadTransactionExecutor::computeDocumentStateHash(*m_partDoc)
                                   + (m_domainExecutor ? m_domainExecutor->computeExtraDomainHash() : QString());
        m_recorder->recordTransactionUndone(txCopy, hashBeforeTx, hashRestored);
    }
    return true;
}

bool CadWorkspaceDocument::redoExecutedTransaction(Model::ExecutedCadTransaction& executed, QString* errorOut)
{
    const Model::CadTransaction txCopy = executed.transaction();
    Model::CadWorkspaceContext ctx = makeContext();
    if (!executed.redo(ctx, errorOut)) return false;

    if (m_recorder && m_recorder->isEnabled()) {
        const QString hashAfter = Model::CadTransactionExecutor::computeDocumentStateHash(*m_partDoc)
                                + (m_domainExecutor ? m_domainExecutor->computeExtraDomainHash() : QString());
        m_recorder->recordTransactionRedone(txCopy, hashAfter);
    }
    return true;
}

QJsonObject CadWorkspaceDocument::serializeToJson(int schemaVersion, const QString& projectFilePath) const
{
    const int effectiveVer = (schemaVersion == kSchemaVersionV2) ? kSchemaVersionV2 : kSchemaVersionV3;

    Model::ProjectMetadataV2 meta;
    meta.scanRef = m_scanRef;
    meta.scanState = m_scanState;
    meta.topoRefs = m_topoRefs;
    meta.legacyTubeData = m_legacyTubeData;
    meta.rollCageData = m_rollCageData;
    meta.embedCachedBrepZ = m_embedCachedBrepZ;
    if (!m_tubeAssembly.members().empty()) {
        meta.tubeFrameData = TubeCore::TubeFrameCodec::serializeAssembly(m_tubeAssembly, m_hiddenTubeMemberIds);
    }

    QJsonObject root = Model::ProjectSerializerV2::serializeToJson(*m_partDoc, meta, projectFilePath);
    if (effectiveVer == kSchemaVersionV3) {
        root[QStringLiteral("schemaVersion")] = kSchemaVersionV3;
        root[QStringLiteral("format")] = QStringLiteral("TubeCAD.Project.v3");

        // Enrich every feature in .tcproj v3 with canonical FeatureRegistry typeId + ParamBag
        QJsonArray featsArr = root.value(QStringLiteral("features")).toArray();
        QJsonArray enrichedFeats;
        for (int i = 0; i < featsArr.size(); ++i) {
            QJsonObject fo = featsArr[i].toObject();
            const int fid = fo.value(QStringLiteral("id")).toInt(-1);
            if (const auto* feat = m_partDoc->feature(fid)) {
                if (const auto* def = Model::FeatureRegistry::instance().findByFeature(*feat)) {
                    fo[QStringLiteral("canonicalTypeId")] = def->typeId();
                    fo[QStringLiteral("canonicalParams")] = def->extractParams(*feat).toJson();
                }
            }
            enrichedFeats.append(fo);
        }
        root[QStringLiteral("features")] = enrichedFeats;

        if (!m_sheetMetalAssembly.empty()) {
            root[QStringLiteral("sheetMetal")] = SheetMetalCore::SheetMetalCodec::serializeAssembly(m_sheetMetalAssembly);
        }

        root[QStringLiteral("workspaceSummary")] = QJsonObject{
            {QStringLiteral("sketchCount"), static_cast<int>(m_partDoc->sketches().size())},
            {QStringLiteral("featureCount"), m_partDoc->featureCount()},
            {QStringLiteral("activeSolidBodyCount"), m_partDoc->bodyRegistry().activeCount()},
            {QStringLiteral("tubeMemberCount"), static_cast<int>(m_tubeAssembly.members().size())},
            {QStringLiteral("sheetMetalPartCount"), static_cast<int>(m_sheetMetalAssembly.parts().size())},
            {QStringLiteral("hasScanState"), m_scanState.hasState}
        };
    }
    return root;
}

bool CadWorkspaceDocument::deserializeFromJson(const QJsonObject& root,
                                               const QString& projectFilePath,
                                               QString* errorOut)
{
    if (errorOut) errorOut->clear();
    if (root.isEmpty()) {
        setErr(errorOut, QStringLiteral("Workspace project JSON root is empty."));
        return false;
    }
    if (!root.value(QStringLiteral("schemaVersion")).isDouble()) {
        setErr(errorOut, QStringLiteral("Missing numeric schemaVersion in .tcproj."));
        return false;
    }
    const int ver = root.value(QStringLiteral("schemaVersion")).toInt(-1);
    if (ver != kSchemaVersionV2 && ver != kSchemaVersionV3) {
        setErr(errorOut, QStringLiteral("Unsupported .tcproj schemaVersion %1 (expected 2 or 3).").arg(ver));
        return false;
    }
    if (root.contains(QStringLiteral("format"))) {
        const QString fmt = root.value(QStringLiteral("format")).toString();
        const QString expectedFmt = (ver == kSchemaVersionV3)
            ? QStringLiteral("TubeCAD.Project.v3")
            : QStringLiteral("TubeCAD.Project.v2");
        if (fmt != expectedFmt) {
            setErr(errorOut, QStringLiteral("Mismatched format '%1' for schemaVersion %2.").arg(fmt).arg(ver));
            return false;
        }
    }

    QJsonObject v2CompatibleRoot = root;
    if (ver == kSchemaVersionV3) {
        v2CompatibleRoot[QStringLiteral("schemaVersion")] = kSchemaVersionV2;
        v2CompatibleRoot[QStringLiteral("format")] = QStringLiteral("TubeCAD.Project.v2");
    }

    // Staged zero-mutation load across all 3 domains (PartDocument + ScanState + TubeFrameAssembly)
    Model::PartDocument stagedPart;
    Model::ProjectMetadataV2 stagedMeta;
    if (!Model::ProjectSerializerV2::deserializeFromJson(
            v2CompatibleRoot, stagedPart, stagedMeta, projectFilePath, errorOut)) {
        return false;
    }

    if (ver == kSchemaVersionV3 && root.value(QStringLiteral("features")).isArray()) {
        Model::CadWorkspaceContext stagedCtx{
            &stagedPart,
            m_rawMesh.get(),
            m_scanBvh.get(),
            buildStlTargetFromScan(m_rawMesh, m_scanBvh, stagedMeta.scanState)
        };
        bool appliedAnyCanonical = false;
        const QJsonArray featsArr = root.value(QStringLiteral("features")).toArray();
        for (const QJsonValue& fv : featsArr) {
            const QJsonObject fo = fv.toObject();
            if (!fo.contains(QStringLiteral("canonicalParams"))) continue;
            if (!fo.value(QStringLiteral("canonicalParams")).isObject()) {
                setErr(errorOut, QStringLiteral("Invalid non-object canonicalParams in .tcproj v3."));
                return false;
            }
            const int fid = fo.value(QStringLiteral("id")).toInt(-1);
            Model::IFeature* feat = stagedPart.feature(fid);
            const auto* def = feat ? Model::FeatureRegistry::instance().findByFeature(*feat) : nullptr;
            if (!feat || !def) continue;

            const QString cType = fo.value(QStringLiteral("canonicalTypeId")).toString();
            if (!cType.isEmpty() && cType != def->typeId()) {
                setErr(errorOut, QStringLiteral("Mismatched canonicalTypeId '%1' vs '%2' on feature %3.")
                    .arg(cType, def->typeId()).arg(fid));
                return false;
            }
            Model::ParamBag canonicalBag;
            if (!Model::ParamBag::fromJson(fo.value(QStringLiteral("canonicalParams")).toObject(), canonicalBag, errorOut)) {
                return false;
            }
            // Skip redundant applyParams + markDirty when deserialized feature already matches canonicalParams
            if (canonicalBag.toJson() == def->extractParams(*feat).toJson()) {
                continue;
            }
            if (!def->applyParams(*feat, canonicalBag, stagedCtx)) {
                setErr(errorOut, QStringLiteral("Failed to apply canonicalParams to feature %1.").arg(fid));
                return false;
            }
            stagedPart.markDirty(fid);
            appliedAnyCanonical = true;
        }
        if (appliedAnyCanonical) {
            stagedPart.recompute();
        }
    }

    TubeCore::TubeFrameAssembly stagedTube;
    std::vector<int> stagedHiddenTubeIds;
    if (!stagedMeta.tubeFrameData.isEmpty()) {
        if (!TubeCore::TubeFrameCodec::deserializeAssembly(
                stagedMeta.tubeFrameData, stagedTube, &stagedHiddenTubeIds, errorOut)) {
            return false;
        }
    }

    SheetMetalCore::SheetMetalAssembly stagedSheetMetal;
    if (root.contains(QStringLiteral("sheetMetal")) && root.value(QStringLiteral("sheetMetal")).isObject()) {
        if (!SheetMetalCore::SheetMetalCodec::deserializeAssembly(
                root.value(QStringLiteral("sheetMetal")).toObject(), stagedSheetMetal, true, errorOut)) {
            return false;
        }
    }

    // Commit atomically to live workspace
    m_partDoc->takeStateFrom(stagedPart);
    m_scanRef = std::move(stagedMeta.scanRef);
    m_scanState = std::move(stagedMeta.scanState);
    m_topoRefs = std::move(stagedMeta.topoRefs);
    m_legacyTubeData = std::move(stagedMeta.legacyTubeData);
    m_rollCageData = std::move(stagedMeta.rollCageData);
    m_lastLoadWarnings = std::move(stagedMeta.loadWarnings);
    m_tubeAssembly = std::move(stagedTube);
    m_sheetMetalAssembly = std::move(stagedSheetMetal);
    m_hiddenTubeMemberIds = std::move(stagedHiddenTubeIds);
    m_lastLoadedSchemaVersion = ver;

    if (m_rawMesh && m_scanBvh) {
        setRawScanResources(m_rawMesh, m_scanBvh);
    }
    return true;
}

bool CadWorkspaceDocument::saveToFile(const QString& path, int schemaVersion, QString* errorOut) const
{
    if (path.trimmed().isEmpty()) {
        setErr(errorOut, QStringLiteral("Workspace output path is empty."));
        return false;
    }
    const QJsonObject root = serializeToJson(schemaVersion, path);
    const QByteArray payload = QJsonDocument(root).toJson(QJsonDocument::Indented);

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        setErr(errorOut, QStringLiteral("Cannot open '%1' for writing: %2").arg(path, file.errorString()));
        return false;
    }
    if (file.write(payload) != payload.size()) {
        file.cancelWriting();
        setErr(errorOut, QStringLiteral("Failed to write full workspace payload to '%1'.").arg(path));
        return false;
    }
    if (!file.commit()) {
        setErr(errorOut, QStringLiteral("Atomic commit failed for '%1': %2").arg(path, file.errorString()));
        return false;
    }
    return true;
}

bool CadWorkspaceDocument::loadFromFile(const QString& path, QString* errorOut)
{
    if (path.trimmed().isEmpty() || !QFileInfo::exists(path)) {
        setErr(errorOut, QStringLiteral("Workspace file does not exist: '%1'.").arg(path));
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        setErr(errorOut, QStringLiteral("Cannot open '%1' for reading: %2").arg(path, file.errorString()));
        return false;
    }
    const QByteArray raw = file.readAll();
    file.close();

    QJsonParseError parseError;
    const QJsonDocument jdoc = QJsonDocument::fromJson(raw, &parseError);
    if (parseError.error != QJsonParseError::NoError || !jdoc.isObject()) {
        setErr(errorOut, QStringLiteral("Corrupt workspace JSON at offset %1: %2")
            .arg(parseError.offset).arg(parseError.errorString()));
        return false;
    }
    if (!deserializeFromJson(jdoc.object(), path, errorOut)) {
        return false;
    }
    m_partDoc->setFilePath(path);
    m_partDoc->setModified(false);
    return true;
}

} // namespace TubeCAD::Workspace
