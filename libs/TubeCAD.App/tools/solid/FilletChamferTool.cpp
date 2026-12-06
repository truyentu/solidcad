// libs/TubeCAD.App/tools/solid/FilletChamferTool.cpp
#include "FilletChamferTool.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ChamferFeature.h>
#include <TubeCAD/Model/Features/FilletFeature.h>

#include <BRep_Tool.hxx>
#include <TopExp.hxx>
#include <TopExp_Explorer.hxx>
#include <TopTools_IndexedMapOfShape.hxx>
#include <TopoDS.hxx>

#include <algorithm>
#include <cmath>
#include <variant>

namespace TubeCAD::App {

FilletChamferTool::FilletChamferTool(Model::PartDocument* document, bool defaultChamfer)
    : m_document(document), m_defaultChamfer(defaultChamfer), m_isChamfer(defaultChamfer)
{
}

CommandDescriptor FilletChamferTool::descriptor() const
{
    CommandDescriptor desc;
    if (m_defaultChamfer) {
        desc.id = QStringLiteral("part.chamfer");
        desc.label = QStringLiteral("Chamfer");
        desc.iconPath = QStringLiteral("chamfer");
        desc.tooltip = QStringLiteral("Bevel 3D edges (D×45°, D1×D2, or Dist×Angle) with Face Loop & in-place preview");
    } else {
        desc.id = QStringLiteral("part.fillet");
        desc.label = QStringLiteral("Fillet");
        desc.iconPath = QStringLiteral("fillet");
        desc.tooltip = QStringLiteral("Round 3D edges (Constant Radius, Face Loop, or 3-Face Full Round)");
    }
    desc.tab = WorkflowTab::Solid3D;
    desc.ribbonGroup = QStringLiteral("Modify");
    return desc;
}

PropertySchema FilletChamferTool::propertySchema() const
{
    PropertySchema schema;
    schema.addField(SegmentedToggleField{
        QStringLiteral("mode"), QStringLiteral("Mode"),
        {QStringLiteral("Fillet"), QStringLiteral("Chamfer")}, m_isChamfer ? 1 : 0});

    if (!m_isChamfer) {
        schema.addField(SegmentedToggleField{
            QStringLiteral("filletMode"), QStringLiteral("Fillet Type"),
            {QStringLiteral("Constant R"), QStringLiteral("Full Round (3 Faces)")}, m_filletMode});
        schema.addField(PickSlotField{
            QStringLiteral("edges"),
            m_filletMode == 1 ? QStringLiteral("Pick 3 Adjacent Faces (Side 1, Center, Side 2)")
                              : QStringLiteral("Click 3D Solid Edges (or Face in Loop mode)"),
            0U, m_filletMode == 1 ? static_cast<int>(m_fullRoundFaceRefs.size()) : static_cast<int>(m_edgeRefs.size()),
            m_filletMode == 1 ? 3 : 64, false});
        if (m_filletMode == 0) {
            schema.addField(NumericExprField{
                QStringLiteral("size"), QStringLiteral("Radius (R)"),
                QStringLiteral("mm"), 0.001, 10000.0, 0.5, m_size});
        }
    } else {
        schema.addField(PickSlotField{
            QStringLiteral("edges"), QStringLiteral("Click 3D Solid Edges (or Face in Loop mode)"),
            0U, static_cast<int>(m_edgeRefs.size()), 64, false});
        schema.addField(SegmentedToggleField{
            QStringLiteral("chamferType"), QStringLiteral("Chamfer Type"),
            {QStringLiteral("Equal (D×45°)"), QStringLiteral("D1 × D2"), QStringLiteral("Dist × Angle")},
            m_chamferType});
        schema.addField(NumericExprField{
            QStringLiteral("size"),
            m_chamferType == 1 ? QStringLiteral("Distance 1 (D1)") : QStringLiteral("Distance (D)"),
            QStringLiteral("mm"), 0.001, 10000.0, 0.5, m_size});
        if (m_chamferType == 1) {
            schema.addField(NumericExprField{
                QStringLiteral("size2"), QStringLiteral("Distance 2 (D2)"),
                QStringLiteral("mm"), 0.001, 10000.0, 0.5, m_size2});
        } else if (m_chamferType == 2) {
            schema.addField(NumericExprField{
                QStringLiteral("angleDeg"), QStringLiteral("Angle (α)"),
                QStringLiteral("deg"), 1.0, 89.0, 5.0, m_chamferAngleDeg});
        }
        if (m_chamferType == 1 || m_chamferType == 2) {
            schema.addField(CheckboxField{
                QStringLiteral("flipSides"), QStringLiteral("Flip Reference Face"), m_flipSides});
        }
    }

    if (!isFullRoundMode()) {
        schema.addField(CheckboxField{
            QStringLiteral("tangentPropagation"), QStringLiteral("Tangent Propagation"), m_tangentPropagation});
        schema.addField(CheckboxField{
            QStringLiteral("allEdges"), QStringLiteral("All Solid Edges"), m_allEdges});
    }
    schema.addField(LiveMetricBanner{
        QStringLiteral("status"), QStringLiteral("Preview"), liveMetricSeverity(), liveMetricText()});
    return schema;
}

void FilletChamferTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(m_isChamfer
            ? QStringLiteral("Chamfer: click 3D edges (or switch intent to Loop to pick a face), set D / D1×D2 / D×α°, then click OK")
            : QStringLiteral("Fillet: click 3D edges (or 3 adjacent faces in Full Round mode), then click OK"));
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

void FilletChamferTool::setSelectionIntentMode(int mode)
{
    m_selectionIntentMode = std::clamp(mode, 0, 2);
    if (m_selectionIntentMode == 0) m_tangentPropagation = false;
    else if (m_selectionIntentMode == 1) m_tangentPropagation = true;
}

void FilletChamferTool::setInitialEdgeRefs(const std::vector<Model::TopoRef>& refs, int targetFeatureId)
{
    m_edgeRefs = refs;
    m_selectedTargetFeatureId = targetFeatureId;
    m_allEdges = false;
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

void FilletChamferTool::pickEdgeByRay(
    const Eigen::Vector3d& rayOrigin, const Eigen::Vector3d& rayDir, double pickRadiusMm)
{
    if (!m_document || rayDir.norm() <= 1e-9 || isFullRoundMode()) return;
    const Eigen::Vector3d unitD = rayDir.normalized();

    Model::PickedEdgeHit bestHit;
    int bestFeatureId = -1;
    int bestBodyId = 0;
    for (const auto& body : m_document->bodyRegistry().activeBodies()) {
        if (body.shape.IsNull()) continue;
        const auto res = Model::SolidEdgeSelector::pickClosestEdgeAlongRay(body.shape, rayOrigin, unitD, pickRadiusMm);
        if (res.valid && (!bestHit.valid || res.rayDistanceMm < bestHit.rayDistanceMm)) {
            bestHit = res; bestFeatureId = body.sourceFeatureId; bestBodyId = body.bodyId;
        }
    }
    if (!bestHit.valid) return;
    if (m_selectedTargetFeatureId != bestFeatureId) { m_selectedTargetFeatureId = bestFeatureId; m_edgeRefs.clear(); }

    const Model::IFeature* hitFeat = m_document->feature(bestFeatureId);
    const Model::TopoRef captured = Model::SolidEdgeSelector::captureEdgeRef(
        bestBodyId, bestFeatureId, bestHit.edge,
        hitFeat ? hitFeat->shape() : TopoDS_Shape(), hitFeat ? hitFeat->shapeHistory() : nullptr);
    auto existing = std::find_if(m_edgeRefs.begin(), m_edgeRefs.end(), [&](const Model::TopoRef& r) {
        const Eigen::Vector3d d(r.centroid[0] - captured.centroid[0], r.centroid[1] - captured.centroid[1], r.centroid[2] - captured.centroid[2]);
        return d.norm() < 0.25 && std::abs(r.areaOrLength - captured.areaOrLength) < 0.5;
    });
    if (existing != m_edgeRefs.end()) m_edgeRefs.erase(existing);
    else m_edgeRefs.push_back(captured);
    m_allEdges = false;
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

int FilletChamferTool::pickFaceLoop(int featureId, int bodyId, const TopoDS_Face& face)
{
    if (!m_document || featureId <= 0 || face.IsNull()) return 0;
    const auto* hitFeat = m_document->feature(featureId);
    if (!hitFeat || !hitFeat->hasShape()) return 0;
    if (m_selectedTargetFeatureId != featureId) { m_selectedTargetFeatureId = featureId; m_edgeRefs.clear(); }

    int added = 0;
    TopTools_IndexedMapOfShape faceEdges;
    TopExp::MapShapes(face, TopAbs_EDGE, faceEdges);
    for (int i = 1; i <= faceEdges.Extent(); ++i) {
        const TopoDS_Edge e = TopoDS::Edge(faceEdges(i));
        if (e.IsNull() || BRep_Tool::Degenerated(e)) continue;
        const Model::TopoRef ref = Model::SolidEdgeSelector::captureEdgeRef(
            bodyId, featureId, e, hitFeat->shape(), hitFeat->shapeHistory());
        const bool dup = std::any_of(m_edgeRefs.begin(), m_edgeRefs.end(), [&](const Model::TopoRef& r) {
            return Eigen::Vector3d(r.centroid[0] - ref.centroid[0], r.centroid[1] - ref.centroid[1], r.centroid[2] - ref.centroid[2]).norm() < 0.25;
        });
        if (!dup) { m_edgeRefs.push_back(ref); ++added; }
    }
    if (added > 0) m_allEdges = false;
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
    return added;
}

bool FilletChamferTool::pickFullRoundFace(int featureId, int bodyId, const TopoDS_Face& face, const QString& label)
{
    if (!m_document || featureId <= 0 || face.IsNull()) return false;
    const auto* hitFeat = m_document->feature(featureId);
    if (!hitFeat || !hitFeat->hasShape()) return false;
    if (m_selectedTargetFeatureId != featureId) {
        m_selectedTargetFeatureId = featureId;
        m_fullRoundFaceRefs.clear();
        m_fullRoundFaceLabels.clear();
    }
    const Model::TopoRef fRef = Model::TopoRefResolver::captureFaceRef(
        bodyId, featureId, Model::TopoRole::GenericFace, -1, face, hitFeat->shape(), hitFeat->shapeHistory());
    for (size_t i = 0; i < m_fullRoundFaceRefs.size(); ++i) {
        const auto& r = m_fullRoundFaceRefs[i];
        if (Eigen::Vector3d(r.centroid[0] - fRef.centroid[0], r.centroid[1] - fRef.centroid[1], r.centroid[2] - fRef.centroid[2]).norm() < 0.25) {
            m_fullRoundFaceRefs.erase(m_fullRoundFaceRefs.begin() + static_cast<std::ptrdiff_t>(i));
            if (static_cast<int>(i) < m_fullRoundFaceLabels.size()) m_fullRoundFaceLabels.removeAt(static_cast<int>(i));
            if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
            if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
            return true;
        }
    }
    if (m_fullRoundFaceRefs.size() >= 3) {
        m_fullRoundFaceRefs.erase(m_fullRoundFaceRefs.begin());
        if (!m_fullRoundFaceLabels.isEmpty()) m_fullRoundFaceLabels.removeFirst();
    }
    m_fullRoundFaceRefs.push_back(fRef);
    m_fullRoundFaceLabels.append(label.isEmpty() ? QStringLiteral("Face #%1").arg(m_fullRoundFaceRefs.size()) : label);
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
    return true;
}

bool FilletChamferTool::removeChipAt(int slotIndex, int chipIndex)
{
    if (slotIndex != 0 || chipIndex < 0) return false;
    if (isFullRoundMode()) {
        if (static_cast<size_t>(chipIndex) >= m_fullRoundFaceRefs.size()) return false;
        m_fullRoundFaceRefs.erase(m_fullRoundFaceRefs.begin() + chipIndex);
        if (chipIndex < m_fullRoundFaceLabels.size()) m_fullRoundFaceLabels.removeAt(chipIndex);
        if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
        if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
        return true;
    }
    if (static_cast<size_t>(chipIndex) >= m_edgeRefs.size()) return false;
    m_edgeRefs.erase(m_edgeRefs.begin() + chipIndex);
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
    return true;
}

QStringList FilletChamferTool::chipLabels() const
{
    if (isFullRoundMode()) return m_fullRoundFaceLabels;
    QStringList out;
    for (size_t i = 0; i < m_edgeRefs.size(); ++i) {
        out.append(QStringLiteral("Edge #%1 (%2 mm)").arg(i + 1).arg(m_edgeRefs[i].areaOrLength, 0, 'f', 1));
    }
    return out;
}

void FilletChamferTool::onEntityPicked(const PickHit& hit)
{
    if (hit.entityId >= 0 && m_document && m_document->feature(hit.entityId) != nullptr) {
        m_selectedTargetFeatureId = hit.entityId;
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void FilletChamferTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    if (key == QLatin1String("mode")) {
        if (const auto* idx = std::get_if<int>(&value)) m_isChamfer = (*idx == 1);
        else if (const auto* text = std::get_if<QString>(&value)) {
            m_isChamfer = (text->compare(QLatin1String("Chamfer"), Qt::CaseInsensitive) == 0);
        }
    } else if (key == QLatin1String("filletMode")) {
        if (const auto* idx = std::get_if<int>(&value)) m_filletMode = std::clamp(*idx, 0, 1);
    } else if (key == QLatin1String("chamferType")) {
        if (const auto* idx = std::get_if<int>(&value)) m_chamferType = std::clamp(*idx, 0, 2);
        else if (const auto* s = std::get_if<QString>(&value)) {
            if (s->contains(QLatin1String("Angle"), Qt::CaseInsensitive)) m_chamferType = 2;
            else if (s->contains(QLatin1String("Two"), Qt::CaseInsensitive) || s->contains(QLatin1String("D1"), Qt::CaseInsensitive)) m_chamferType = 1;
            else m_chamferType = 0;
        }
        if (m_chamferType == 0) { m_size2 = m_size; m_size2Valid = m_sizeValid; }
    } else if (key == QLatin1String("angleDeg")) {
        m_chamferAngleDeg = parseNumericProperty(value, QStringLiteral("deg"), m_angleValid);
    } else if (key == QLatin1String("flipSides")) {
        if (const auto* b = std::get_if<bool>(&value)) m_flipSides = *b;
    } else if (key == QLatin1String("size")) {
        m_size = parseNumericProperty(value, QStringLiteral("mm"), m_sizeValid);
        if (m_chamferType == 0) { m_size2 = m_size; m_size2Valid = m_sizeValid; }
    } else if (key == QLatin1String("size2")) {
        m_size2 = parseNumericProperty(value, QStringLiteral("mm"), m_size2Valid);
        if (m_size2Valid && std::abs(m_size2 - m_size) > 1e-6) m_chamferType = 1;
    } else if (key == QLatin1String("tangentPropagation")) {
        if (const auto* b = std::get_if<bool>(&value)) m_tangentPropagation = *b;
    } else if (key == QLatin1String("allEdges")) {
        if (const auto* b = std::get_if<bool>(&value)) { m_allEdges = *b; if (m_allEdges) m_edgeRefs.clear(); }
    } else if (key == QLatin1String("targetFeatureId")) {
        if (const auto* id = std::get_if<int>(&value)) m_selectedTargetFeatureId = *id;
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

ValidationSummary FilletChamferTool::validate() const
{
    if (!m_document) return ValidationSummary::error(QStringLiteral("NO_DOC"), QStringLiteral("No active PartDocument is attached."));
    if (!findTargetActiveFeature(m_document.data(), m_selectedTargetFeatureId)) {
        return ValidationSummary::error(QStringLiteral("NO_BODY"), QStringLiteral("No active 3D solid body found."));
    }
    if (isFullRoundMode()) {
        if (m_fullRoundFaceRefs.size() != 3) {
            return ValidationSummary::error(QStringLiteral("NEED_3_FACES"),
                QStringLiteral("Full Round Fillet: pick 3 adjacent faces (%1/3 picked).").arg(m_fullRoundFaceRefs.size()));
        }
        return ValidationSummary::ok();
    }
    if (!m_sizeValid || !std::isfinite(m_size) || m_size <= 1e-6) {
        return ValidationSummary::error(QStringLiteral("INVALID_SIZE"),
            m_isChamfer ? QStringLiteral("Chamfer distance must be > 0 mm.") : QStringLiteral("Fillet radius must be > 0 mm."));
    }
    if (m_isChamfer && m_chamferType == 1 && (!m_size2Valid || !std::isfinite(m_size2) || m_size2 <= 1e-6)) {
        return ValidationSummary::error(QStringLiteral("INVALID_SIZE2"), QStringLiteral("Chamfer distance 2 must be > 0 mm."));
    }
    if (m_isChamfer && m_chamferType == 2 && (!m_angleValid || m_chamferAngleDeg < 1.0 || m_chamferAngleDeg > 89.0)) {
        return ValidationSummary::error(QStringLiteral("INVALID_ANGLE"), QStringLiteral("Chamfer angle must be in [1°, 89°]."));
    }
    if (!m_allEdges && m_edgeRefs.empty()) {
        return ValidationSummary::error(QStringLiteral("NO_EDGES"),
            QStringLiteral("Click one or more 3D solid edges (or Face in Loop mode, or check 'All Solid Edges')."));
    }
    return ValidationSummary::ok();
}

bool FilletChamferTool::isReadyToPreview() const
{
    const ValidationSummary s = validate();
    return s.valid && !s.hasErrors();
}

bool FilletChamferTool::replacesTargetBodyInPreview(int* outTargetFeatureId) const
{
    Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_selectedTargetFeatureId);
    if (outTargetFeatureId) *outTargetFeatureId = target ? target->id() : -1;
    return target != nullptr;
}

TopoDS_Shape FilletChamferTool::buildPreviewShape(bool& outIsCut) const
{
    outIsCut = false;
    m_lastPreviewFailed = false;
    m_lastGeneratedFaces = TopoDS_Shape();
    if (!isReadyToPreview() || !m_document) return TopoDS_Shape();
    Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_selectedTargetFeatureId);
    if (!target) return TopoDS_Shape();

    if (m_isChamfer) {
        Model::ChamferFeature prev(-998);
        prev.setBaseFeature(target);
        prev.setDistance(m_size);
        if (m_chamferType == 2) {
            prev.setAngleDeg(m_chamferAngleDeg);
            prev.setChamferMode(Model::ChamferMode::DistanceAngle);
        } else if (m_chamferType == 1) {
            prev.setDistance2(m_size2);
        } else {
            prev.setSymmetricDistance(m_size);
        }
        prev.setFlipFaces((m_chamferType == 1 || m_chamferType == 2) && m_flipSides);
        prev.setTangentPropagation(m_tangentPropagation);
        if (!m_allEdges && !m_edgeRefs.empty()) prev.setEdgeRefs(m_edgeRefs);
        else prev.setChamferAllEdges(true);
        const bool ok = prev.recompute();
        m_lastPreviewFailed = !ok;
        if (ok) m_lastGeneratedFaces = prev.generatedFacesCompound();
        return ok ? prev.shape() : TopoDS_Shape();
    }
    Model::FilletFeature prev(-998);
    prev.setBaseFeature(target);
    if (m_filletMode == 1) {
        prev.setFilletMode(Model::FilletMode::FullRound);
        prev.setFullRoundFaceRefs(m_fullRoundFaceRefs);
    } else {
        prev.setRadius(m_size);
        prev.setTangentPropagation(m_tangentPropagation);
        if (!m_allEdges && !m_edgeRefs.empty()) prev.setEdgeRefs(m_edgeRefs);
        else prev.setFilletAllEdges(true);
    }
    const bool ok = prev.recompute();
    m_lastPreviewFailed = !ok;
    if (ok) m_lastGeneratedFaces = prev.generatedFacesCompound();
    return ok ? prev.shape() : TopoDS_Shape();
}

TopoDS_Shape FilletChamferTool::buildHighlightedFacesShape() const
{
    bool dummyCut = false;
    (void)buildPreviewShape(dummyCut);
    return m_lastGeneratedFaces;
}

std::unique_ptr<QUndoCommand> FilletChamferTool::commit()
{
    if (!isReadyToPreview() || !m_document) return nullptr;
    Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_selectedTargetFeatureId);
    if (!target) return nullptr;

    if (m_isChamfer) {
        auto chamfer = std::make_unique<Model::ChamferFeature>(m_document->nextObjectId());
        chamfer->setBaseFeature(target);
        chamfer->setDistance(m_size);
        if (m_chamferType == 2) {
            chamfer->setAngleDeg(m_chamferAngleDeg);
            chamfer->setChamferMode(Model::ChamferMode::DistanceAngle);
        } else if (m_chamferType == 1) {
            chamfer->setDistance2(m_size2);
        } else {
            chamfer->setSymmetricDistance(m_size);
        }
        chamfer->setFlipFaces((m_chamferType == 1 || m_chamferType == 2) && m_flipSides);
        chamfer->setTangentPropagation(m_tangentPropagation);
        if (!m_allEdges && !m_edgeRefs.empty()) chamfer->setEdgeRefs(m_edgeRefs);
        else chamfer->setChamferAllEdges(true);
        if (!chamfer->recompute()) {
            if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(ValidationSummary::error(QStringLiteral("CHAMFER_FAILED"), chamfer->errorMessage()));
            return nullptr;
        }
        return std::make_unique<AddSolidFeatureCommand>(m_document.data(), std::move(chamfer), QStringLiteral("Chamfer"));
    }

    auto fillet = std::make_unique<Model::FilletFeature>(m_document->nextObjectId());
    fillet->setBaseFeature(target);
    if (m_filletMode == 1) {
        fillet->setFilletMode(Model::FilletMode::FullRound);
        fillet->setFullRoundFaceRefs(m_fullRoundFaceRefs);
    } else {
        fillet->setRadius(m_size);
        fillet->setTangentPropagation(m_tangentPropagation);
        if (!m_allEdges && !m_edgeRefs.empty()) fillet->setEdgeRefs(m_edgeRefs);
        else fillet->setFilletAllEdges(true);
    }
    if (!fillet->recompute()) {
        if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(ValidationSummary::error(QStringLiteral("FILLET_FAILED"), fillet->errorMessage()));
        return nullptr;
    }
    return std::make_unique<AddSolidFeatureCommand>(m_document.data(), std::move(fillet), QStringLiteral("Fillet"));
}

void FilletChamferTool::onCancel()
{
    m_selectedTargetFeatureId = -1;
    m_edgeRefs.clear();
    m_fullRoundFaceRefs.clear();
    m_fullRoundFaceLabels.clear();
    m_lastGeneratedFaces = TopoDS_Shape();
}

QString FilletChamferTool::liveMetricText() const
{
    if (!m_document) return QStringLiteral("No active document");
    Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_selectedTargetFeatureId);
    if (!target) return QStringLiteral("Waiting for an active 3D solid body");
    if (isFullRoundMode()) {
        return QStringLiteral("Full Round Fillet (%1/3 adjacent faces picked) on %2")
            .arg(m_fullRoundFaceRefs.size()).arg(target->name());
    }
    if (!m_allEdges && m_edgeRefs.empty()) {
        return m_isChamfer ? QStringLiteral("Click 3D solid edge(s) to Chamfer")
                           : QStringLiteral("Click 3D solid edge(s) to Fillet");
    }
    const QString selText = (!m_allEdges && !m_edgeRefs.empty())
        ? QStringLiteral("%1 edge(s)%2").arg(m_edgeRefs.size()).arg(m_tangentPropagation ? QStringLiteral(" + Tangent") : QString())
        : QStringLiteral("All edges");
    if (m_lastPreviewFailed) {
        return m_isChamfer ? QStringLiteral("Preview blocked: chamfer exceeds local edge limits")
                           : QStringLiteral("Preview blocked: R%1 mm exceeds local edge limits").arg(m_size, 0, 'f', 1);
    }
    if (m_isChamfer) {
        if (m_chamferType == 2) {
            return QStringLiteral("Chamfer %1 mm × %2°%3 on %4 (%5)")
                .arg(m_size, 0, 'f', 2).arg(m_chamferAngleDeg, 0, 'f', 1)
                .arg(m_flipSides ? QStringLiteral(" [Flipped]") : QString(), target->name(), selText);
        }
        if (m_chamferType == 1) {
            return QStringLiteral("Chamfer %1×%2 mm%3 on %4 (%5)")
                .arg(m_size, 0, 'f', 2).arg(m_size2, 0, 'f', 2)
                .arg(m_flipSides ? QStringLiteral(" [Flipped]") : QString(), target->name(), selText);
        }
        return QStringLiteral("Chamfer %1 mm × 45° on %2 (%3)").arg(m_size, 0, 'f', 2).arg(target->name(), selText);
    }
    return QStringLiteral("Fillet R%1 mm on %2 (%3)").arg(m_size, 0, 'f', 2).arg(target->name(), selText);
}

DiagnosticSeverity FilletChamferTool::liveMetricSeverity() const
{
    if (m_lastPreviewFailed) return DiagnosticSeverity::Warning;
    const ValidationSummary s = validate();
    return (!s.valid || s.hasErrors()) ? DiagnosticSeverity::Warning : DiagnosticSeverity::Info;
}

std::vector<std::pair<QString, PropertyValue>> FilletChamferTool::syncedCardProperties() const
{
    std::vector<PickHit> picks;
    picks.reserve(m_edgeRefs.size());
    for (size_t i = 0; i < m_edgeRefs.size(); ++i) {
        const auto& r = m_edgeRefs[i];
        picks.push_back({0U, static_cast<int>(i + 1), static_cast<int>(i),
                         r.centroid[0], r.centroid[1], r.centroid[2],
                         QStringLiteral("Edge #%1 (%2 mm)").arg(i + 1).arg(r.areaOrLength, 0, 'f', 1)});
    }
    return {{QStringLiteral("allEdges"), m_allEdges}, {QStringLiteral("edges"), picks}};
}

} // namespace TubeCAD::App
