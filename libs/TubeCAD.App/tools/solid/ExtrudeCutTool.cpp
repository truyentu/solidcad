// libs/TubeCAD.App/tools/solid/ExtrudeCutTool.cpp
#include "ExtrudeCutTool.h"
#include "ExtrudeCutSchemaBuilder.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/CutExtrudeFeature.h>
#include <TubeCAD/Model/Features/ExtrudeDraftAndThinOps.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/ExtrudeUpToStl.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <BRepBndLib.hxx>
#include <Bnd_Box.hxx>

#include <algorithm>
#include <cmath>
#include <utility>
#include <variant>
#include <vector>

namespace TubeCAD::App {

namespace {

Model::StlExtrudeTarget buildStlTargetSnapshot(const ScanSessionState& scanState)
{
    Model::StlExtrudeTarget target;
    target.rawMesh = scanState.rawMesh;
    target.bvh = scanState.bvh;
    target.transform = scanState.transform;
    if (scanState.cropActive && scanState.cropBox.valid) target.cropBox = scanState.cropBox;
    if (!scanState.hiddenTriangleFlags.empty()) {
        target.hiddenFlags = std::make_shared<const std::vector<uint8_t>>(scanState.hiddenTriangleFlags);
    }
    return target;
}

} // namespace

ExtrudeCutTool::ExtrudeCutTool(
    Model::PartDocument* document, bool defaultCut, std::shared_ptr<ScanSessionState> scanState)
    : m_document(document), m_scanState(std::move(scanState)), m_defaultCut(defaultCut), m_isCut(defaultCut)
{
}

bool ExtrudeCutTool::hasValidScanBvh() const
{
    return m_scanState && m_scanState->hasRawMesh() && m_scanState->bvh &&
           !m_scanState->bvh->empty() && m_scanState->bvh->mesh().get() == m_scanState->rawMesh.get() &&
           m_scanState->transform.isValid();
}

CommandDescriptor ExtrudeCutTool::descriptor() const
{
    CommandDescriptor desc;
    if (m_defaultCut) {
        desc.id = QStringLiteral("part.cut_extrude");
        desc.label = QStringLiteral("Cut Extrude");
        desc.iconPath = QStringLiteral("cut_extrude");
        desc.tooltip = QStringLiteral("Cut material from an active solid body (Multi-Contour, From Offset, Through All, Flip Side)");
    } else {
        desc.id = QStringLiteral("part.extrude");
        desc.label = QStringLiteral("Extrude");
        desc.iconPath = QStringLiteral("extrude");
        desc.tooltip = QStringLiteral("Extrude selected 2D contours (Blind, Symmetric, Draft, Thin Feature, Up to STL/Body)");
    }
    desc.tab = WorkflowTab::Solid3D;
    desc.ribbonGroup = QStringLiteral("Create");
    return desc;
}

PropertySchema ExtrudeCutTool::propertySchema() const
{
    ExtrudeCutUiSnapshot s;
    s.isCut = m_isCut;
    s.directionIndex = m_directionIndex;
    s.cutEndCondition = m_cutEndCondition;
    s.contourChoice = m_contourChoice;
    s.fromOffsetMm = m_fromOffsetMm;
    s.depthMm = m_depth;
    s.depth2Mm = m_depth2;
    s.weldGapMm = m_weldGapMm;
    s.draftAngleDeg = m_draftAngleDeg;
    s.draftOutward = m_draftOutward;
    s.thinEnabled = m_thinEnabled;
    s.thinMode = m_thinMode;
    s.thinThicknessMm = m_thinThicknessMm;
    s.thinThickness2Mm = m_thinThickness2Mm;
    s.mergeResult = m_mergeResult;
    s.flip = m_flip;
    s.flipSideToCut = m_flipSideToCut;
    s.selectedSketchId = m_selectedSketchId;
    s.liveSeverity = liveMetricSeverity();
    s.liveText = liveMetricText();
    return buildExtrudeCutPropertySchema(m_document.data(), s);
}

void ExtrudeCutTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    m_mergeResult = (m_document && findTargetActiveFeature(m_document.data(), m_selectedTargetFeatureId) != nullptr);
    if (!m_isCut && m_document) {
        // Decision D4: auto-enable Thin Feature (Mid-Plane, 2.0 mm) when sketch is open-only.
        Model::Sketch* sk = findTargetSketchAllowOpen(m_document.data(), m_selectedSketchId);
        if (sk && !sk->isClosed() && Model::ExtrudeDraftAndThinOps::sketchHasOpenGeometry(*sk)) {
            m_thinEnabled = true;
            m_thinMode = 1;
            m_thinThicknessMm = 2.0;
        } else {
            m_thinEnabled = false;
        }
    }
    if (m_isCut && m_document) {
        Model::Sketch* sk = findTargetSketch(m_document.data(), m_selectedSketchId);
        Model::IFeature* body = findTargetActiveFeature(m_document.data(), m_selectedTargetFeatureId);
        if (sk && body && body->hasShape()) {
            Bnd_Box bbox; BRepBndLib::Add(body->shape(), bbox);
            if (!bbox.IsVoid()) {
                double x0, y0, z0, x1, y1, z1; bbox.Get(x0, y0, z0, x1, y1, z1);
                const auto o = sk->plane().origin(); const auto n = sk->plane().normal();
                const double dot = (0.5 * (x0 + x1) - o.x()) * n.x() +
                                   (0.5 * (y0 + y1) - o.y()) * n.y() +
                                   (0.5 * (z0 + z1) - o.z()) * n.z();
                if (dot < -1e-4) m_flip = true;
            }
        }
    }
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(m_isCut
            ? QStringLiteral("Cut Extrude: pick contours, End Condition / Flip Side, and click OK (D at cursor)")
            : QStringLiteral("Extrude: pick Contours / Direction / Draft / Thin / Merge and click OK (D at cursor)"));
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void ExtrudeCutTool::setExternalUpToBodyShape(const TopoDS_Shape& shape, const QString& label)
{
    m_externalUpToBodyShape = shape;
    m_externalUpToBodyLabel = label;
    if (!shape.IsNull()) m_selectedTargetFeatureId = -1;
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

void ExtrudeCutTool::toggleSelectedContourIndex(int profileIdx)
{
    if (profileIdx < 0) { m_selectedContours.clear(); m_contourChoice = 0; }
    else {
        auto it = std::find(m_selectedContours.begin(), m_selectedContours.end(), profileIdx);
        if (it != m_selectedContours.end()) m_selectedContours.erase(it);
        else m_selectedContours.push_back(profileIdx);
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

void ExtrudeCutTool::onEntityPicked(const PickHit& hit)
{
    if (hit.label.startsWith(QLatin1String("contour:"))) {
        bool ok = false;
        const int idx = hit.label.mid(8).toInt(&ok);
        if (ok) toggleSelectedContourIndex(idx);
        return;
    }
    if (hit.entityId >= 0 && m_document) {
        if (m_document->feature(hit.entityId) != nullptr) {
            m_selectedTargetFeatureId = hit.entityId;
        } else {
            for (auto* sketch : m_document->sketches()) {
                if (sketch && sketch->id() == hit.entityId) { m_selectedSketchId = hit.entityId; break; }
            }
        }
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void ExtrudeCutTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    if (key == QLatin1String("operation")) {
        if (const auto* idx = std::get_if<int>(&value)) m_isCut = (*idx == 1);
        else if (const auto* s = std::get_if<QString>(&value)) m_isCut = (s->compare(QLatin1String("Cut"), Qt::CaseInsensitive) == 0);
    } else if (key == QLatin1String("cutEndCondition") || key == QLatin1String("endCondition")) {
        if (const auto* idx = std::get_if<int>(&value)) m_cutEndCondition = std::clamp(*idx, 0, 2);
        else if (const auto* s = std::get_if<QString>(&value)) {
            const QString norm = s->trimmed();
            if (norm.contains(QLatin1String("Both"), Qt::CaseInsensitive)) m_cutEndCondition = 2;
            else if (norm.contains(QLatin1String("Through"), Qt::CaseInsensitive)) m_cutEndCondition = 1;
            else m_cutEndCondition = 0;
        }
    } else if (key == QLatin1String("throughAll")) {
        // Legacy boolean property maps true -> ThroughAllBoth for v2 test compatibility (D1).
        if (const auto* b = std::get_if<bool>(&value)) m_cutEndCondition = *b ? 2 : 0;
    } else if (key == QLatin1String("direction")) {
        if (const auto* idx = std::get_if<int>(&value)) m_directionIndex = (*idx >= 0 && *idx <= 4) ? *idx : 0;
        else if (const auto* s = std::get_if<QString>(&value)) {
            const QString norm = s->trimmed();
            if (norm.compare(QLatin1String("Symmetric"), Qt::CaseInsensitive) == 0) m_directionIndex = 1;
            else if (norm.compare(QLatin1String("TwoSides"), Qt::CaseInsensitive) == 0) m_directionIndex = 2;
            else if (norm.contains(QLatin1String("STL"), Qt::CaseInsensitive)) m_directionIndex = 3;
            else if (norm.contains(QLatin1String("Body"), Qt::CaseInsensitive)) m_directionIndex = 4;
            else m_directionIndex = 0;
        }
    } else if (key == QLatin1String("contourChoice")) {
        if (const auto* idx = std::get_if<int>(&value)) {
            m_contourChoice = std::max(0, *idx);
            m_selectedContours.clear();
            if (m_contourChoice > 0) m_selectedContours.push_back(m_contourChoice - 1);
        }
    } else if (key == QLatin1String("fromOffsetMm")) {
        m_fromOffsetMm = parseNumericProperty(value, QStringLiteral("mm"), m_fromOffsetValid);
    } else if (key == QLatin1String("depth")) {
        m_depth = parseNumericProperty(value, QStringLiteral("mm"), m_depthValid);
    } else if (key == QLatin1String("depth2")) {
        m_depth2 = parseNumericProperty(value, QStringLiteral("mm"), m_depth2Valid);
    } else if (key == QLatin1String("weldGapMm")) {
        m_weldGapMm = parseNumericProperty(value, QStringLiteral("mm"), m_weldGapValid);
    } else if (key == QLatin1String("draftAngle")) {
        m_draftAngleDeg = parseNumericProperty(value, QStringLiteral("deg"), m_draftValid);
    } else if (key == QLatin1String("draftOutward")) {
        if (const auto* b = std::get_if<bool>(&value)) m_draftOutward = *b;
    } else if (key == QLatin1String("thinEnabled")) {
        if (const auto* b = std::get_if<bool>(&value)) m_thinEnabled = *b;
    } else if (key == QLatin1String("thinMode")) {
        if (const auto* idx = std::get_if<int>(&value)) m_thinMode = std::clamp(*idx, 0, 2);
    } else if (key == QLatin1String("thinThicknessMm")) {
        m_thinThicknessMm = parseNumericProperty(value, QStringLiteral("mm"), m_thin1Valid);
    } else if (key == QLatin1String("thinThickness2Mm")) {
        m_thinThickness2Mm = parseNumericProperty(value, QStringLiteral("mm"), m_thin2Valid);
    } else if (key == QLatin1String("mergeResult")) {
        if (const auto* b = std::get_if<bool>(&value)) m_mergeResult = *b;
    } else if (key == QLatin1String("flip")) {
        if (const auto* b = std::get_if<bool>(&value)) m_flip = *b;
    } else if (key == QLatin1String("flipSideToCut")) {
        if (const auto* b = std::get_if<bool>(&value)) m_flipSideToCut = *b;
    } else if (key == QLatin1String("sketchId")) {
        if (const auto* id = std::get_if<int>(&value)) m_selectedSketchId = *id;
    } else if (key == QLatin1String("targetFeatureId")) {
        if (const auto* id = std::get_if<int>(&value)) {
            m_selectedTargetFeatureId = *id;
            if (*id >= 0) { m_externalUpToBodyShape.Nullify(); m_externalUpToBodyLabel.clear(); }
        }
    }

    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

ValidationSummary ExtrudeCutTool::validate() const
{
    if (!m_document) return ValidationSummary::error(QStringLiteral("NO_DOC"), QStringLiteral("No active PartDocument is attached."));
    Model::Sketch* sketch = (!m_isCut && m_thinEnabled)
        ? findTargetSketchAllowOpen(m_document.data(), m_selectedSketchId)
        : findTargetSketch(m_document.data(), m_selectedSketchId);
    if (!sketch) {
        return ValidationSummary::error(QStringLiteral("NO_SKETCH"),
            m_thinEnabled
                ? QStringLiteral("No 2D sketch with lines/arcs found for Thin Feature.")
                : QStringLiteral("No closed 2D sketch found. Create a closed sketch or enable Thin Feature."));
    }
    if (!m_fromOffsetValid || !std::isfinite(m_fromOffsetMm)) return ValidationSummary::error(QStringLiteral("INVALID_FROM"), QStringLiteral("From Offset must be finite."));

    if (m_isCut) {
        if (m_directionIndex == 3 || m_directionIndex == 4) {
            return ValidationSummary::error(QStringLiteral("BOSS_ONLY"), QStringLiteral("Up to STL / Up to Body is supported in Boss Extrude mode."));
        }
        if (!findTargetActiveFeature(m_document.data(), m_selectedTargetFeatureId)) {
            return ValidationSummary::error(QStringLiteral("NO_BODY"), QStringLiteral("Cut Extrude requires an existing active 3D solid body."));
        }
        if (m_cutEndCondition == 0) {
            if (!m_depthValid || !std::isfinite(m_depth) || m_depth <= 1e-6) {
                return ValidationSummary::error(QStringLiteral("INVALID_DEPTH"), QStringLiteral("Cut depth must be > 0 mm, or select Through All."));
            }
            if (m_directionIndex == 2 && (!m_depth2Valid || !std::isfinite(m_depth2) || m_depth2 < 0.0)) {
                return ValidationSummary::error(QStringLiteral("INVALID_DEPTH2"), QStringLiteral("Second cut depth must be >= 0 mm."));
            }
        }
        return ValidationSummary::ok();
    }

    if (m_directionIndex == 3) {
        if (!m_weldGapValid || !std::isfinite(m_weldGapMm) || m_weldGapMm < 0.0 || m_weldGapMm > 50.0) {
            return ValidationSummary::error(QStringLiteral("INVALID_WELD_GAP"), QStringLiteral("Weld Gap must be within [0.0, 50.0] mm."));
        }
        if (!hasValidScanBvh()) return ValidationSummary::error(QStringLiteral("NO_SCAN_BVH"), QStringLiteral("Load an STL scan (and wait for BVH) to use Up to STL."));
        return ValidationSummary::ok();
    }
    if (m_directionIndex == 4) {
        if (!m_weldGapValid || !std::isfinite(m_weldGapMm) || m_weldGapMm < 0.0 || m_weldGapMm > 50.0) {
            return ValidationSummary::error(QStringLiteral("INVALID_WELD_GAP"), QStringLiteral("Weld Gap must be within [0.0, 50.0] mm."));
        }
        if (m_externalUpToBodyShape.IsNull() && !findTargetActiveFeature(m_document.data(), m_selectedTargetFeatureId)) {
            return ValidationSummary::error(QStringLiteral("NO_TARGET_BODY"), QStringLiteral("Up to Body requires an active target 3D solid body or Roll Cage tube."));
        }
        return ValidationSummary::ok();
    }
    if (!m_depthValid || !std::isfinite(m_depth) || m_depth <= 1e-6) {
        return ValidationSummary::error(QStringLiteral("INVALID_DEPTH"), QStringLiteral("Extrusion depth must be > 0 mm."));
    }
    if (!m_depth2Valid || !std::isfinite(m_depth2) || m_depth2 < 0.0) {
        return ValidationSummary::error(QStringLiteral("INVALID_DEPTH2"), QStringLiteral("Second depth must be >= 0 mm."));
    }
    if (m_directionIndex == 2 && (m_depth + m_depth2) <= 1e-6) {
        return ValidationSummary::error(QStringLiteral("INVALID_DEPTH"), QStringLiteral("Total two-side depth must be > 0 mm."));
    }
    if (!m_draftValid || !std::isfinite(m_draftAngleDeg) || m_draftAngleDeg < 0.0 || m_draftAngleDeg >= 85.0) {
        return ValidationSummary::error(QStringLiteral("INVALID_DRAFT"), QStringLiteral("Draft Angle must be within [0, 85) degrees."));
    }
    if (m_thinEnabled) {
        if (!m_thin1Valid || !std::isfinite(m_thinThicknessMm) || m_thinThicknessMm <= 1e-4) {
            return ValidationSummary::error(QStringLiteral("INVALID_THIN_T1"), QStringLiteral("Thin Wall T1 must be > 0 mm."));
        }
        if (m_thinMode == 2 && (!m_thin2Valid || !std::isfinite(m_thinThickness2Mm) || m_thinThickness2Mm <= 1e-4)) {
            return ValidationSummary::error(QStringLiteral("INVALID_THIN_T2"), QStringLiteral("Thin Wall T2 must be > 0 mm."));
        }
    }
    return ValidationSummary::ok();
}

bool ExtrudeCutTool::isReadyToPreview() const
{
    const ValidationSummary s = validate();
    return s.valid && !s.hasErrors();
}

void ExtrudeCutTool::configureCutExtrudeFeature(
    Model::CutExtrudeFeature& cut, Model::Sketch* sketch, Model::IFeature* target) const
{
    cut.setSketch(sketch);
    cut.setTargetBody(target);
    cut.setSelectedProfileIndices(m_selectedContours);
    cut.setFromOffset(m_fromOffsetMm);
    cut.setDepth(m_depth);
    cut.setDepth2(m_depth2);
    cut.setDirectionMode(
        m_directionIndex == 1 ? Model::ExtrudeDirection::Symmetric
                              : (m_directionIndex == 2 ? Model::ExtrudeDirection::TwoSides
                                                       : Model::ExtrudeDirection::Normal));
    cut.setEndCondition(
        m_cutEndCondition == 1 ? Model::CutEndCondition::ThroughAll
                               : (m_cutEndCondition == 2 ? Model::CutEndCondition::ThroughAllBoth
                                                         : Model::CutEndCondition::Blind));
    cut.setFlipDirection(m_flip);
    cut.setFlipSideToCut(m_flipSideToCut);
}

void ExtrudeCutTool::configureExtrudeFeature(Model::ExtrudeFeature& extrude, Model::Sketch* sketch) const
{
    extrude.setSketch(sketch);
    extrude.setSelectedProfileIndices(m_selectedContours);
    extrude.setFromOffset(m_fromOffsetMm);
    extrude.setDepth(m_depth);
    extrude.setDepth2(m_depth2);
    extrude.setDraftAngle(m_draftAngleDeg);
    extrude.setDraftOutward(m_draftOutward);
    Model::ThinFeatureSpec thin;
    thin.enabled = m_thinEnabled;
    thin.mode = static_cast<Model::ThinDirectionMode>(std::clamp(m_thinMode, 0, 2));
    thin.thickness1Mm = m_thinThicknessMm;
    thin.thickness2Mm = m_thinThickness2Mm;
    extrude.setThinFeatureSpec(thin);

    Model::IFeature* targetBody = findTargetActiveFeature(m_document.data(), m_selectedTargetFeatureId);
    if (m_mergeResult && targetBody) {
        extrude.setMergeResult(true);
        extrude.setMergeTargetFeature(targetBody);
    } else {
        extrude.setMergeResult(false);
        extrude.setMergeTargetFeature(nullptr);
    }

    if (m_directionIndex == 3 && hasValidScanBvh()) {
        extrude.setDirectionMode(Model::ExtrudeDirection::UpToStl);
        extrude.setWeldOffsetGap(m_weldGapMm);
        extrude.setFlipDirection(m_flip);
        extrude.setStlTarget(buildStlTargetSnapshot(*m_scanState));
    } else if (m_directionIndex == 4 && (!m_externalUpToBodyShape.IsNull() || targetBody)) {
        extrude.setDirectionMode(Model::ExtrudeDirection::UpToBody);
        extrude.setWeldOffsetGap(m_weldGapMm);
        extrude.setFlipDirection(m_flip);
        extrude.setUpToBodyShape(!m_externalUpToBodyShape.IsNull() ? m_externalUpToBodyShape : targetBody->shape());
        if (!m_externalUpToBodyShape.IsNull()) {
            extrude.setMergeResult(false);
            extrude.setMergeTargetFeature(nullptr);
        }
    } else if (m_directionIndex == 1) {
        extrude.setDirectionMode(Model::ExtrudeDirection::Symmetric);
    } else if (m_directionIndex == 2) {
        extrude.setDirectionMode(Model::ExtrudeDirection::TwoSides);
        extrude.setFlipDirection(m_flip);
    } else if (m_flip) {
        const auto n = sketch->plane().normal();
        extrude.setCustomDirection(-n.x(), -n.y(), -n.z());
        extrude.setDirectionMode(Model::ExtrudeDirection::Custom);
    } else {
        extrude.setDirectionMode(Model::ExtrudeDirection::Normal);
    }
}

TopoDS_Shape ExtrudeCutTool::buildPreviewShape(bool& outIsCut) const
{
    outIsCut = m_isCut;
    if (!isReadyToPreview() || !m_document) return TopoDS_Shape();
    Model::Sketch* sketch = (!m_isCut && m_thinEnabled)
        ? findTargetSketchAllowOpen(m_document.data(), m_selectedSketchId)
        : findTargetSketch(m_document.data(), m_selectedSketchId);
    if (!sketch) return TopoDS_Shape();

    if (m_isCut) {
        Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_selectedTargetFeatureId);
        if (!target) return TopoDS_Shape();
        Model::CutExtrudeFeature previewCut(-999);
        configureCutExtrudeFeature(previewCut, sketch, target);
        return previewCut.buildCutterShape();
    }

    Model::ExtrudeFeature preview(-999);
    configureExtrudeFeature(preview, sketch);
    return preview.recompute() ? preview.shape() : TopoDS_Shape();
}

std::unique_ptr<QUndoCommand> ExtrudeCutTool::commit()
{
    if (!isReadyToPreview() || !m_document) return nullptr;
    Model::Sketch* sketch = (!m_isCut && m_thinEnabled)
        ? findTargetSketchAllowOpen(m_document.data(), m_selectedSketchId)
        : findTargetSketch(m_document.data(), m_selectedSketchId);
    if (!sketch) return nullptr;

    if (m_isCut) {
        Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_selectedTargetFeatureId);
        if (!target) return nullptr;
        auto cut = std::make_unique<Model::CutExtrudeFeature>(m_document->nextObjectId());
        configureCutExtrudeFeature(*cut, sketch, target);
        if (!cut->recompute()) {
            if (m_ctx.setValidationSummary) {
                m_ctx.setValidationSummary(ValidationSummary::error(QStringLiteral("CUT_FAILED"), cut->errorMessage()));
            }
            return nullptr;
        }
        return std::make_unique<AddSolidFeatureCommand>(m_document.data(), std::move(cut), QStringLiteral("Cut Extrude"));
    }

    auto extrude = std::make_unique<Model::ExtrudeFeature>(m_document->nextObjectId());
    configureExtrudeFeature(*extrude, sketch);
    if (!extrude->recompute()) {
        if (m_ctx.setValidationSummary) {
            m_ctx.setValidationSummary(ValidationSummary::error(QStringLiteral("EXTRUDE_FAILED"), extrude->errorMessage()));
        }
        return nullptr;
    }
    const QString cmdLabel = (m_directionIndex == 3)
        ? QStringLiteral("Extrude Up to STL")
        : ((m_directionIndex == 4) ? QStringLiteral("Extrude Up to Body") : QStringLiteral("Extrude"));
    return std::make_unique<AddSolidFeatureCommand>(m_document.data(), std::move(extrude), cmdLabel);
}

void ExtrudeCutTool::onCancel()
{
    m_selectedSketchId = -1;
    m_selectedTargetFeatureId = -1;
    m_externalUpToBodyShape.Nullify();
    m_externalUpToBodyLabel.clear();
    m_selectedContours.clear();
}

QString ExtrudeCutTool::liveMetricText() const
{
    if (!m_document) return QStringLiteral("No active document");
    if (m_directionIndex == 3) {
        if (m_isCut) return QStringLiteral("Up to STL requires Boss Extrude mode");
        return hasValidScanBvh()
            ? QStringLiteral("Up to STL | Weld Gap: %1 mm | Scan BVH Ready").arg(m_weldGapMm, 0, 'f', 1)
            : QStringLiteral("Up to STL | Load an STL scan first");
    }
    Model::Sketch* sketch = (!m_isCut && m_thinEnabled)
        ? findTargetSketchAllowOpen(m_document.data(), m_selectedSketchId)
        : findTargetSketch(m_document.data(), m_selectedSketchId);
    if (!sketch) return QStringLiteral("Waiting for a closed 2D sketch");

    const QString contourInfo = m_selectedContours.empty()
        ? QStringLiteral("All contours")
        : QStringLiteral("%1 selected contour(s)").arg(m_selectedContours.size());

    if (m_isCut) {
        Model::IFeature* target = findTargetActiveFeature(m_document.data(), m_selectedTargetFeatureId);
        if (!target) return QStringLiteral("Cut mode needs an active solid body");
        const QString flipSideTag = m_flipSideToCut ? QStringLiteral(" · Flip Side") : QString();
        if (m_cutEndCondition == 1) {
            return QStringLiteral("Cut Through All (1-Dir) on %1 (%2%3)").arg(target->name(), contourInfo, flipSideTag);
        }
        if (m_cutEndCondition == 2) {
            return QStringLiteral("Cut Through All - Both on %1 (%2%3)").arg(target->name(), contourInfo, flipSideTag);
        }
        return QStringLiteral("Cut %1 mm on %2 (%3%4)").arg(m_depth, 0, 'f', 1).arg(target->name(), contourInfo, flipSideTag);
    }
    const QString mergeTag = (m_mergeResult && findTargetActiveFeature(m_document.data(), m_selectedTargetFeatureId))
        ? QStringLiteral("Merged")
        : QStringLiteral("New Body");
    if (m_directionIndex == 4) {
        const auto* tb = findTargetActiveFeature(m_document.data(), m_selectedTargetFeatureId);
        const QString bName = !m_externalUpToBodyLabel.isEmpty() ? m_externalUpToBodyLabel : (tb ? tb->name() : QStringLiteral("Body"));
        return QStringLiteral("Up to %1 | Gap %2 mm (%3, %4)").arg(bName).arg(m_weldGapMm, 0, 'f', 1).arg(contourInfo, mergeTag);
    }
    return QStringLiteral("Boss %1 mm on %2 (%3, %4)")
        .arg(m_depth, 0, 'f', 1).arg(sketch->name(), contourInfo, mergeTag);
}

DiagnosticSeverity ExtrudeCutTool::liveMetricSeverity() const
{
    if (m_directionIndex == 3) {
        if (m_isCut || (!hasValidScanBvh() && !(m_scanState && m_scanState->hasRawMesh()))) {
            return DiagnosticSeverity::Error;
        }
        if (!hasValidScanBvh()) return DiagnosticSeverity::Warning;
    }
    const ValidationSummary s = validate();
    return (!s.valid || s.hasErrors()) ? DiagnosticSeverity::Warning : DiagnosticSeverity::Info;
}

} // namespace TubeCAD::App
