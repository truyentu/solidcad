// libs/TubeCAD.App/tools/solid/HoleWizardTool.cpp
#include "HoleWizardTool.h"
#include "HoleWizardPositionOps.h"

#include <TubeCAD/Geometry/Math/Point3.h>
#include <TubeCAD/Model/Core/SolidEdgeSelector.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ExtrudeUpToStl.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>

#include <QStringList>

#include <algorithm>
#include <cmath>
#include <utility>
#include <variant>

namespace TubeCAD::App {

HoleWizardTool::HoleWizardTool(Model::PartDocument* document, std::shared_ptr<ScanSessionState> scanState)
    : m_document(document), m_scanState(std::move(scanState))
{
    seedDefaultCenter();
    refreshWrenchClearance();
}

void HoleWizardTool::seedDefaultCenter()
{
    seedDefaultHoleCenter(m_document.data(), m_scanState, m_selectedTargetFeatureId, m_center, m_normal);
}

int HoleWizardTool::boltSizeIndex() const
{
    const auto& cat = Model::metricBoltCatalog();
    for (size_t i = 0; i < cat.size(); ++i) {
        if (m_boltSize.compare(QLatin1String(cat[i].name), Qt::CaseInsensitive) == 0) return static_cast<int>(i);
    }
    return 3;
}

int HoleWizardTool::holePointCount() const
{
    if (m_positionMode == Model::HolePositionMode::FaceUV && !m_localUVs.empty()) {
        return static_cast<int>(m_localUVs.size());
    }
    return 1 + static_cast<int>(m_extraCenters.size());
}

CommandDescriptor HoleWizardTool::descriptor() const
{
    return {QStringLiteral("part.hole_wizard"), QStringLiteral("Hole Wizard"), WorkflowTab::Solid3D,
            QStringLiteral("Modify"), QStringLiteral("hole_wizard"), QString(),
            QStringLiteral("Parametric face-hosted Hole Wizard (ISO 273 & DIN 3124 virtual wrench clearance)"), false};
}

PropertySchema HoleWizardTool::propertySchema() const
{
    HoleWizardUiState s;
    s.boltSizeIdx = boltSizeIndex();
    s.holeType = m_holeType;
    s.clearanceFit = m_clearanceFit;
    s.uiPositionModeIdx = m_uiPositionModeIdx;
    s.depthMm = m_depthMm;
    s.throughAll = m_throughAll;
    s.multiPointMode = m_multiPointMode;
    s.edgeDist1Mm = m_edgeDist1Mm;
    s.edgeDist2Mm = m_edgeDist2Mm;
    s.flipEdge1 = m_flipEdge1;
    s.flipEdge2 = m_flipEdge2;
    s.socketLengthMm = m_socketLengthMm;
    s.hasHostFace = m_hostSupport.valid;
    s.hasEdge1 = !m_pickedEdge1.IsNull();
    s.hasEdge2 = !m_pickedEdge2.IsNull();
    s.hasPositionSketch = (m_positionSketchId > 0);
    s.liveSeverity = liveMetricSeverity();
    s.liveText = liveMetricText();
    return buildHoleWizardTwoTabSchema(s);
}

void HoleWizardTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    m_extraCenters.clear();
    m_localUVs.clear();
    m_hasFirstUserPick = false;
    m_positionError.clear();
    refreshWrenchClearance();
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(QStringLiteral("Hole Wizard: click planar face (TopoRef v2 host) or pick 2 edges for 2-Edge Offset"));
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

bool HoleWizardTool::bindPickedPlanarFace(
    int targetFeatureId, int bodyId, const TopoDS_Face& face,
    const Eigen::Vector3d& hitPointWorld, const QString& label)
{
    if (!m_document) return false;
    Model::IFeature* target = m_document->feature(targetFeatureId);
    if (!target || !target->hasShape()) return false;

    Model::HoleHostSupport hs;
    Geometry::Plane pl;
    if (!Model::HoleWizardHostOps::captureHostSupport(*target, bodyId, face, hs, pl)) {
        return false;
    }

    Eigen::Vector3d snappedPt = hitPointWorld;
    const auto snap = Model::SolidEdgeSelector::findConcentricCenterNearPoint(target->shape(), hitPointWorld, 6.0);
    if (snap.valid) snappedPt = snap.centerWorld;

    const bool sameHost = m_hostSupport.valid && (m_selectedTargetFeatureId == targetFeatureId) &&
                          (m_hostSupport.hostFaceRef.role == hs.hostFaceRef.role) &&
                          (m_hostSupport.hostFaceRef.sketchEntityId == hs.hostFaceRef.sketchEntityId);
    m_selectedTargetFeatureId = targetFeatureId;
    m_hostSupport = hs;
    m_hostPlane = pl;
    m_hostFaceLabel = label.isEmpty()
        ? QStringLiteral("%1 · Face").arg(target->name())
        : label;
    const auto n = pl.normal().normalized();
    m_normal = Eigen::Vector3d(n.x(), n.y(), n.z());
    m_normalValid[0] = m_normalValid[1] = m_normalValid[2] = true;

    const auto [u, v] = pl.toLocal2D(Geometry::Point3(snappedPt.x(), snappedPt.y(), snappedPt.z()));
    const Eigen::Vector2d uv(roundScanCoord2(u), roundScanCoord2(v));

    if (m_uiPositionModeIdx == 0) {
        m_positionMode = Model::HolePositionMode::FaceUV;
        if (!m_multiPointMode || !m_hasFirstUserPick || !sameHost) {
            m_localUVs = {uv};
            m_hasFirstUserPick = true;
        } else {
            auto nearIt = std::find_if(m_localUVs.begin(), m_localUVs.end(),
                [&](const Eigen::Vector2d& p) { return (p - uv).norm() < 1.5; });
            if (nearIt != m_localUVs.end() && m_localUVs.size() > 1) m_localUVs.erase(nearIt);
            else if (nearIt == m_localUVs.end()) m_localUVs.push_back(uv);
        }
    } else if (m_uiPositionModeIdx == 1) {
        m_positionMode = Model::HolePositionMode::FaceTwoEdgeOffset;
    }

    recomputeResolvedPreviewCenters();
    refreshWrenchClearance();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
    return true;
}

bool HoleWizardTool::bindPickedReferenceEdge(
    int edgeSlot01, int targetFeatureId, int bodyId, const TopoDS_Edge& edge, const QString& label)
{
    if (!m_document || edge.IsNull()) return false;
    Model::IFeature* target = m_document->feature(targetFeatureId);
    if (!target || !target->hasShape()) return false;
    m_selectedTargetFeatureId = targetFeatureId;
    m_uiPositionModeIdx = 1;
    m_positionMode = Model::HolePositionMode::FaceTwoEdgeOffset;

    if (edgeSlot01 == 0) { m_pickedEdge1 = edge; m_edge1Label = label; }
    else { m_pickedEdge2 = edge; m_edge2Label = label; }

    m_positionError.clear();
    if (m_hostSupport.valid && !m_pickedEdge1.IsNull() && !m_pickedEdge2.IsNull()) {
        Model::HoleEdgeOffsetConstraint c;
        QString err;
        if (Model::HoleWizardHostOps::captureEdgeOffsetConstraint(
                *target, bodyId, m_hostPlane, m_pickedEdge1, m_pickedEdge2,
                m_edgeDist1Mm, m_edgeDist2Mm, c, &err)) {
            c.sign1 = m_flipEdge1 ? -1 : 1;
            c.sign2 = m_flipEdge2 ? -1 : 1;
            m_edgeOffset = c;
        } else {
            m_edgeOffset.reset();
            m_positionError = err;
        }
    }
    recomputeResolvedPreviewCenters();
    refreshWrenchClearance();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
    return m_positionError.isEmpty();
}

void HoleWizardTool::setPositionSketchId(int sketchId)
{
    m_positionSketchId = sketchId;
    if (sketchId > 0) {
        m_uiPositionModeIdx = 2;
        m_positionMode = Model::HolePositionMode::PositionSketch2D;
    }
    recomputeResolvedPreviewCenters();
    refreshWrenchClearance();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

void HoleWizardTool::recomputeResolvedPreviewCenters()
{
    m_positionError.clear();
    if (!m_document || m_positionMode == Model::HolePositionMode::LegacyWorldPoints) return;
    Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_selectedTargetFeatureId);
    if (!target || !target->hasShape()) return;

    if (m_edgeOffset.has_value()) {
        m_edgeOffset->dist1Mm = m_edgeDist1Mm;
        m_edgeOffset->dist2Mm = m_edgeDist2Mm;
        m_edgeOffset->sign1 = m_flipEdge1 ? -1 : 1;
        m_edgeOffset->sign2 = m_flipEdge2 ? -1 : 1;
    }
    const Model::Sketch* psk = (m_positionSketchId > 0) ? m_document->sketch(m_positionSketchId) : nullptr;
    const auto res = Model::HoleWizardHostOps::resolveLiveEntries(
        m_positionMode, *target, m_hostSupport, m_localUVs, m_edgeOffset, psk);
    if (!res.ok || res.entryPointsWorld.empty()) {
        m_positionError = res.errorMessage;
        return;
    }
    m_hostPlane = res.hostPlane;
    m_center = res.entryPointsWorld.front();
    m_extraCenters.assign(res.entryPointsWorld.begin() + 1, res.entryPointsWorld.end());
    m_normal = -res.holeAxisIntoBody.normalized();
    m_centerValid[0] = m_centerValid[1] = m_centerValid[2] = true;
    m_normalValid[0] = m_normalValid[1] = m_normalValid[2] = true;
}

void HoleWizardTool::onEntityPicked(const PickHit& hit)
{
    Eigen::Vector3d pickedPt = m_center;
    bool hasValidPt = false;
    if (std::isfinite(hit.worldX) && std::isfinite(hit.worldY) && std::isfinite(hit.worldZ)) {
        pickedPt = {roundScanCoord2(hit.worldX), roundScanCoord2(hit.worldY), roundScanCoord2(hit.worldZ)};
        hasValidPt = true;
    }
    if (hit.categoryMask != kScanMeshSelectionMask && hit.entityId >= 0 &&
        m_document && m_document->feature(hit.entityId) != nullptr) {
        m_selectedTargetFeatureId = hit.entityId;
        if (hasValidPt) {
            if (auto* body = m_document->feature(hit.entityId); body && body->hasShape()) {
                const auto snap = Model::SolidEdgeSelector::findConcentricCenterNearPoint(body->shape(), pickedPt, 6.0);
                if (snap.valid) pickedPt = {roundScanCoord2(snap.centerWorld.x()), roundScanCoord2(snap.centerWorld.y()), roundScanCoord2(snap.centerWorld.z())};
            }
        }
    }
    if (hasValidPt) {
        m_positionMode = Model::HolePositionMode::LegacyWorldPoints;
        if (!m_multiPointMode || !m_hasFirstUserPick) {
            m_center = pickedPt;
            m_hasFirstUserPick = true;
            if (!m_multiPointMode) m_extraCenters.clear();
        } else {
            auto nearExisting = std::find_if(m_extraCenters.begin(), m_extraCenters.end(),
                [&](const Eigen::Vector3d& p) { return (p - pickedPt).norm() < 1.5; });
            if (nearExisting != m_extraCenters.end()) m_extraCenters.erase(nearExisting);
            else if ((pickedPt - m_center).norm() >= 1.5) m_extraCenters.push_back(pickedPt);
        }
        m_centerValid[0] = m_centerValid[1] = m_centerValid[2] = true;
    }

    if (hit.categoryMask == kScanMeshSelectionMask && hit.entityId >= 0 && m_scanState && m_scanState->hasRawMesh()) {
        const size_t triIdx = static_cast<size_t>(hit.entityId);
        const float* normals = m_scanState->rawMesh->faceNormalData();
        if (normals && triIdx * 3ULL + 2ULL < m_scanState->rawMesh->faceNormalFloatCount()) {
            Eigen::Vector3d rawN(normals[triIdx * 3ULL], normals[triIdx * 3ULL + 1ULL], normals[triIdx * 3ULL + 2ULL]);
            if (rawN.allFinite() && rawN.norm() > 1e-6) {
                rawN.normalize();
                if (m_scanState->lastCameraDirRaw.has_value() && rawN.dot(-(*m_scanState->lastCameraDirRaw)) < 0.0) rawN = -rawN;
                const Eigen::Vector3d worldN = m_scanState->transform.rawNormalToWorld(rawN);
                if (worldN.allFinite() && worldN.norm() > 1e-6) {
                    m_normal = worldN.normalized();
                    m_normalValid[0] = m_normalValid[1] = m_normalValid[2] = true;
                }
            }
        }
    } else {
        Eigen::Vector3d parsedN;
        if (parseHoleNormalLabel(hit.label, parsedN)) {
            m_normal = parsedN;
            m_normalValid[0] = m_normalValid[1] = m_normalValid[2] = true;
        }
    }
    refreshWrenchClearance();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

void HoleWizardTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    if (key == QLatin1String("boltSize")) {
        const auto& cat = Model::metricBoltCatalog();
        if (const auto* idx = std::get_if<int>(&value); idx && *idx >= 0 && *idx < static_cast<int>(cat.size())) {
            m_boltSize = QString::fromLatin1(cat[static_cast<size_t>(*idx)].name);
        } else if (const auto* s = std::get_if<QString>(&value)) {
            m_boltSize = s->trimmed().toUpper();
        }
    } else if (key == QLatin1String("holeType")) {
        if (const auto* idx = std::get_if<int>(&value); idx && *idx >= 0 && *idx <= 3) m_holeType = static_cast<Model::HoleType>(*idx);
        else if (const auto* s = std::get_if<QString>(&value)) {
            const QString t = s->trimmed();
            if (t.compare(QLatin1String("Simple"), Qt::CaseInsensitive) == 0) m_holeType = Model::HoleType::Simple;
            else if (t.compare(QLatin1String("Counterbore"), Qt::CaseInsensitive) == 0) m_holeType = Model::HoleType::Counterbore;
            else if (t.compare(QLatin1String("Countersink"), Qt::CaseInsensitive) == 0) m_holeType = Model::HoleType::Countersink;
            else if (t.compare(QLatin1String("Tapped"), Qt::CaseInsensitive) == 0) m_holeType = Model::HoleType::Tapped;
        }
    } else if (key == QLatin1String("clearanceFit")) {
        if (const auto* idx = std::get_if<int>(&value); idx && *idx >= 0 && *idx <= 2) {
            m_clearanceFit = static_cast<Model::HoleClearanceFit>(*idx);
        } else if (const auto* s = std::get_if<QString>(&value)) {
            Model::HoleWizardHostOps::parseClearanceFit(*s, m_clearanceFit);
        }
    } else if (key == QLatin1String("positionMode")) {
        if (const auto* idx = std::get_if<int>(&value)) {
            m_uiPositionModeIdx = std::clamp(*idx, 0, 2);
            if (m_uiPositionModeIdx == 0 && m_hostSupport.valid) m_positionMode = Model::HolePositionMode::FaceUV;
            else if (m_uiPositionModeIdx == 1) m_positionMode = Model::HolePositionMode::FaceTwoEdgeOffset;
            else if (m_uiPositionModeIdx == 2 && m_positionSketchId > 0) m_positionMode = Model::HolePositionMode::PositionSketch2D;
        }
    } else if (key == QLatin1String("edgeDist1Mm")) {
        m_edgeDist1Mm = parseNumericProperty(value, QStringLiteral("mm"), m_edgeDist1Valid);
    } else if (key == QLatin1String("edgeDist2Mm")) {
        m_edgeDist2Mm = parseNumericProperty(value, QStringLiteral("mm"), m_edgeDist2Valid);
    } else if (key == QLatin1String("flipEdge1")) {
        if (const auto* b = std::get_if<bool>(&value)) m_flipEdge1 = *b;
    } else if (key == QLatin1String("flipEdge2")) {
        if (const auto* b = std::get_if<bool>(&value)) m_flipEdge2 = *b;
    } else if (key == QLatin1String("positionSketchId")) {
        if (const auto* id = std::get_if<int>(&value)) setPositionSketchId(*id);
        return;
    } else if (key == QLatin1String("centerX")) {
        m_positionMode = Model::HolePositionMode::LegacyWorldPoints;
        m_center.x() = parseNumericProperty(value, QStringLiteral("mm"), m_centerValid[0]);
    } else if (key == QLatin1String("centerY")) {
        m_positionMode = Model::HolePositionMode::LegacyWorldPoints;
        m_center.y() = parseNumericProperty(value, QStringLiteral("mm"), m_centerValid[1]);
    } else if (key == QLatin1String("centerZ")) {
        m_positionMode = Model::HolePositionMode::LegacyWorldPoints;
        m_center.z() = parseNumericProperty(value, QStringLiteral("mm"), m_centerValid[2]);
    } else if (key == QLatin1String("normalX")) {
        m_normal.x() = parseNumericProperty(value, QString(), m_normalValid[0]);
    } else if (key == QLatin1String("normalY")) {
        m_normal.y() = parseNumericProperty(value, QString(), m_normalValid[1]);
    } else if (key == QLatin1String("normalZ")) {
        m_normal.z() = parseNumericProperty(value, QString(), m_normalValid[2]);
    } else if (key == QLatin1String("normalAxis")) {
        if (const auto* idx = std::get_if<int>(&value)) {
            m_normal = holeCardinalAxisForIndex(*idx);
            m_normalValid[0] = m_normalValid[1] = m_normalValid[2] = true;
        }
    } else if (key == QLatin1String("depthMm") || key == QLatin1String("depth")) {
        m_depthMm = parseNumericProperty(value, QStringLiteral("mm"), m_depthValid);
    } else if (key == QLatin1String("throughAll")) {
        if (const auto* b = std::get_if<bool>(&value)) m_throughAll = *b;
    } else if (key == QLatin1String("multiPointMode")) {
        if (const auto* b = std::get_if<bool>(&value)) {
            m_multiPointMode = *b;
            if (!m_multiPointMode) {
                m_extraCenters.clear();
                if (m_localUVs.size() > 1) m_localUVs.resize(1);
            }
        }
    } else if (key == QLatin1String("socketLengthMm")) {
        m_socketLengthMm = parseNumericProperty(value, QStringLiteral("mm"), m_socketLengthValid);
    } else if (key == QLatin1String("targetBodyFeatureId") || key == QLatin1String("targetFeatureId")) {
        if (const auto* id = std::get_if<int>(&value)) m_selectedTargetFeatureId = *id;
    }

    recomputeResolvedPreviewCenters();
    refreshWrenchClearance();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

void HoleWizardTool::refreshWrenchClearance()
{
    const bool centerOk = m_centerValid[0] && m_centerValid[1] && m_centerValid[2] && m_center.allFinite();
    const bool normalOk = m_normalValid[0] && m_normalValid[1] && m_normalValid[2] && m_normal.allFinite() && m_normal.norm() > 1e-6;
    const bool lenOk = m_socketLengthValid && std::isfinite(m_socketLengthMm) && m_socketLengthMm >= 15.0 && m_socketLengthMm <= 200.0;
    computeHoleWizardWrenchPreview(
        m_document.data(), m_scanState, m_selectedTargetFeatureId,
        m_boltSize, m_holeType, m_clearanceFit,
        m_center, m_normal, m_socketLengthMm,
        centerOk && normalOk && lenOk, m_preview);
}

ValidationSummary HoleWizardTool::validate() const
{
    if (!m_document) return ValidationSummary::error(QStringLiteral("NO_DOC"), QStringLiteral("No active PartDocument is attached."));
    if (!Model::lookupMetricBoltSpec(m_boltSize)) {
        return ValidationSummary::error(QStringLiteral("INVALID_BOLT_SIZE"), QStringLiteral("Unsupported metric bolt size '%1'.").arg(m_boltSize));
    }
    if (!m_positionError.isEmpty()) {
        return ValidationSummary::error(QStringLiteral("INVALID_POSITION"), m_positionError);
    }
    if (m_positionMode == Model::HolePositionMode::FaceTwoEdgeOffset) {
        if (!m_edgeDist1Valid || !m_edgeDist2Valid || m_edgeDist1Mm <= 1e-4 || m_edgeDist2Mm <= 1e-4) {
            return ValidationSummary::error(QStringLiteral("INVALID_EDGE_DIST"), QStringLiteral("2-Edge Offset distances must be > 0 mm."));
        }
        if (!m_hostSupport.valid || !m_edgeOffset.has_value()) {
            return ValidationSummary::error(QStringLiteral("PICK_2_EDGES"), QStringLiteral("Pick host planar face and 2 non-parallel edges."));
        }
    }
    if (!m_centerValid[0] || !m_centerValid[1] || !m_centerValid[2] || !m_center.allFinite()) {
        return ValidationSummary::error(QStringLiteral("INVALID_CENTER"), QStringLiteral("Hole center XYZ must be finite."));
    }
    if (!m_normalValid[0] || !m_normalValid[1] || !m_normalValid[2] || !m_normal.allFinite() || m_normal.norm() <= 1e-6) {
        return ValidationSummary::error(QStringLiteral("INVALID_NORMAL"), QStringLiteral("Hole outward normal vector must be non-zero."));
    }
    if (!m_throughAll && (!m_depthValid || !std::isfinite(m_depthMm) || m_depthMm <= 1e-4)) {
        return ValidationSummary::error(QStringLiteral("INVALID_DEPTH"), QStringLiteral("Hole depth must be > 0 mm, or enable Through All."));
    }
    if (!m_socketLengthValid || !std::isfinite(m_socketLengthMm) || m_socketLengthMm < 15.0 || m_socketLengthMm > 200.0) {
        return ValidationSummary::error(QStringLiteral("INVALID_SOCKET_LENGTH"), QStringLiteral("Socket length must be within [15, 200] mm."));
    }
    if (!findTargetActiveFeature(m_document.data(), m_selectedTargetFeatureId)) {
        return ValidationSummary::error(QStringLiteral("NO_BODY"), QStringLiteral("Hole Wizard requires an active 3D solid body to cut."));
    }

    ValidationSummary ok = ValidationSummary::ok();
    if (m_preview.collision) ok.addDiagnostic(DiagnosticSeverity::Warning, QStringLiteral("WRENCH_COLLISION"), m_preview.summaryText);
    return ok;
}

bool HoleWizardTool::isReadyToPreview() const
{
    const auto s = validate();
    return s.valid && !s.hasErrors();
}

TopoDS_Shape HoleWizardTool::buildPreviewShape(bool& outIsCut) const
{
    outIsCut = false;
    if (!isReadyToPreview() || !m_document) return TopoDS_Shape();
    Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_selectedTargetFeatureId);
    if (!target) return TopoDS_Shape();

    Model::HoleWizardFeature preview(-997);
    configureHoleWizardFeature(
        preview, target, m_document.data(), m_boltSize, m_holeType, m_clearanceFit,
        m_positionMode, m_hostSupport, m_localUVs, m_edgeOffset, m_positionSketchId,
        m_center, m_extraCenters, m_normal, m_depthMm, m_throughAll, m_socketLengthMm);
    return preview.recompute() ? preview.shape() : TopoDS_Shape();
}

std::unique_ptr<QUndoCommand> HoleWizardTool::commit()
{
    const auto s = validate();
    if (!s.valid || s.hasErrors() || !m_document) return nullptr;
    Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_selectedTargetFeatureId);
    if (!target) return nullptr;

    auto hole = std::make_unique<Model::HoleWizardFeature>(m_document->nextObjectId());
    configureHoleWizardFeature(
        *hole, target, m_document.data(), m_boltSize, m_holeType, m_clearanceFit,
        m_positionMode, m_hostSupport, m_localUVs, m_edgeOffset, m_positionSketchId,
        m_center, m_extraCenters, m_normal, m_depthMm, m_throughAll, m_socketLengthMm);

    if (!hole->recompute()) {
        if (m_ctx.setValidationSummary) {
            m_ctx.setValidationSummary(ValidationSummary::error(QStringLiteral("HOLE_FAILED"), hole->errorMessage()));
        }
        return nullptr;
    }
    return std::make_unique<AddSolidFeatureCommand>(
        m_document.data(), std::move(hole), QStringLiteral("Hole Wizard (%1 x%2)").arg(m_boltSize).arg(holePointCount()));
}

void HoleWizardTool::onCancel()
{
    m_selectedTargetFeatureId = -1;
    m_extraCenters.clear();
    m_localUVs.clear();
    m_edgeOffset.reset();
    m_pickedEdge1.Nullify();
    m_pickedEdge2.Nullify();
    m_hostSupport = Model::HoleHostSupport{};
    m_positionSketchId = -1;
    m_hasFirstUserPick = false;
    m_positionError.clear();
}

QString HoleWizardTool::liveMetricText() const
{
    const int n = holePointCount();
    const QString hostTag = m_hostSupport.valid ? QStringLiteral(" [Face-Hosted]") : QString();
    return (n <= 1) ? (m_preview.summaryText + hostTag)
                    : QStringLiteral("[%1 holes%2] %3").arg(n).arg(hostTag, m_preview.summaryText);
}

DiagnosticSeverity HoleWizardTool::liveMetricSeverity() const
{
    if (!m_preview.valid) return DiagnosticSeverity::Warning;
    return m_preview.collision ? DiagnosticSeverity::Error : DiagnosticSeverity::Info;
}

std::vector<std::pair<QString, PropertyValue>> HoleWizardTool::syncedCardProperties() const
{
    return {
        {QStringLiteral("edgeDist1Mm"), m_edgeDist1Mm},
        {QStringLiteral("edgeDist2Mm"), m_edgeDist2Mm}
    };
}

} // namespace TubeCAD::App
