// libs/TubeCAD.App/tools/scan/ScanConstructPlaneTool.cpp
// SolidWorks-inspired Reference Geometry -> Plane (3 Reference Chips, Tangent to Cylinder, Parametric ReferencePlaneFeature).

#include "ScanConstructPlaneTool.h"

#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Features/ReferenceDatumFeatures.h>

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <utility>

namespace TubeCAD::App {

namespace {

constexpr double kPi = 3.14159265358979323846;

Eigen::Vector3d toEigen(const Geometry::Point3& p) noexcept { return {p.x(), p.y(), p.z()}; }
Eigen::Vector3d toEigen(const Geometry::Vector3& v) noexcept { return {v.x(), v.y(), v.z()}; }

Eigen::Vector3d makeOrthoX(const Eigen::Vector3d& hint, const Eigen::Vector3d& unitN) noexcept
{
    Eigen::Vector3d u = hint - hint.dot(unitN) * unitN;
    if (u.squaredNorm() <= 1e-12) {
        u = ((std::abs(unitN.z()) < 0.9) ? Eigen::Vector3d::UnitZ() : Eigen::Vector3d::UnitX()).cross(unitN);
    }
    return (u.squaredNorm() > 1e-12) ? u.normalized() : Eigen::Vector3d::UnitX();
}

Geometry::Plane buildPlane(const Eigen::Vector3d& o, const Eigen::Vector3d& unitN,
                           const Eigen::Vector3d& xHint, bool flipNormal)
{
    const Eigen::Vector3d n = flipNormal ? -unitN : unitN;
    const Eigen::Vector3d x = makeOrthoX(xHint, n);
    return Geometry::Plane(Geometry::Point3(o.x(), o.y(), o.z()),
                           Geometry::Vector3(n.x(), n.y(), n.z()),
                           Geometry::Vector3(x.x(), x.y(), x.z()));
}

class AddParametricRefPlaneCommand : public QUndoCommand {
public:
    AddParametricRefPlaneCommand(
        std::weak_ptr<ScanSessionState> state,
        QString name,
        Model::RefPlaneMode mode,
        std::vector<Model::DatumRefInput> refs,
        double offsetMm,
        double angleDeg,
        bool flipNormal,
        bool tangentPerp,
        const Geometry::Plane& initialPlane)
        : QUndoCommand(QStringLiteral("Add %1").arg(name))
        , m_state(std::move(state)), m_name(std::move(name)), m_mode(mode), m_refs(std::move(refs))
        , m_offsetMm(offsetMm), m_angleDeg(angleDeg), m_flip(flipNormal), m_tangentPerp(tangentPerp)
        , m_initialPlane(initialPlane) {}

    void redo() override
    {
        auto s = m_state.lock();
        if (!s || !s->partDocument) return;
        auto* doc = s->partDocument.data();
        if (m_planeId <= 0) m_planeId = doc->addReferencePlane(m_name, m_initialPlane);
        else doc->addReferencePlaneWithId(m_planeId, m_name, m_initialPlane, true);

        if (m_detached.feature) {
            doc->restoreDetachedFeature(std::move(m_detached));
        } else {
            auto feat = std::make_unique<Model::ReferencePlaneFeature>(doc->nextObjectId());
            feat->setName(m_name);
            feat->setOwnerDocument(doc);
            feat->setLinkedPlaneId(m_planeId);
            feat->setMode(m_mode);
            feat->setReferences(m_refs);
            feat->setOffsetMm(m_offsetMm);
            feat->setAngleDeg(m_angleDeg);
            feat->setFlipNormal(m_flip);
            feat->setTangentPerpendicular(m_tangentPerp);
            m_featureId = feat->id();
            doc->addFeature(std::move(feat));
        }
        doc->recompute();
        if (s->onReferencePlaneCreated) s->onReferencePlaneCreated(m_name, m_initialPlane);
        if (s->onReferencePlanesChanged) s->onReferencePlanesChanged();
    }

    void undo() override
    {
        auto s = m_state.lock();
        if (!s || !s->partDocument) return;
        auto* doc = s->partDocument.data();
        if (m_featureId > 0) m_detached = doc->detachFeatureForUndo(m_featureId);
        if (m_planeId > 0) {
            doc->removeReferencePlane(m_planeId);
            if (s->onReferencePlanesChanged) s->onReferencePlanesChanged();
        }
        doc->recompute();
    }

private:
    std::weak_ptr<ScanSessionState> m_state;
    QString m_name;
    Model::RefPlaneMode m_mode;
    std::vector<Model::DatumRefInput> m_refs;
    double m_offsetMm = 0.0;
    double m_angleDeg = 0.0;
    bool m_flip = false;
    bool m_tangentPerp = false;
    Geometry::Plane m_initialPlane;
    int m_planeId = -1;
    int m_featureId = -1;
    Model::DetachedFeatureRecord m_detached;
};

Model::RefPlaneMode toSolverMode(int toolMode)
{
    switch (toolMode) {
    case ConstructPlaneTool::AtAngle:           return Model::RefPlaneMode::AtAngle;
    case ConstructPlaneTool::Midplane:          return Model::RefPlaneMode::Midplane;
    case ConstructPlaneTool::Through3Points:    return Model::RefPlaneMode::Through3Points;
    case ConstructPlaneTool::NormalToLineAtPt:  return Model::RefPlaneMode::NormalToCurveAtPoint;
    case ConstructPlaneTool::ThroughLineAndPt:  return Model::RefPlaneMode::ThroughLineAndPoint;
    case ConstructPlaneTool::ParallelAtPoint:   return Model::RefPlaneMode::ParallelAtPoint;
    case ConstructPlaneTool::TangentToCylinder: return Model::RefPlaneMode::TangentToCylinder;
    default:                                    return Model::RefPlaneMode::Auto;
    }
}

} // namespace

std::unique_ptr<QUndoCommand> makeAddParametricRefPlaneCommand(
    std::weak_ptr<ScanSessionState> state, QString name, Model::RefPlaneMode mode,
    std::vector<Model::DatumRefInput> refs, double offsetMm, double angleDeg,
    bool flipNormal, bool tangentPerpendicular, const Geometry::Plane& initialPlane)
{
    return std::make_unique<AddParametricRefPlaneCommand>(
        std::move(state), std::move(name), mode, std::move(refs),
        offsetMm, angleDeg, flipNormal, tangentPerpendicular, initialPlane);
}

ConstructPlaneTool::ConstructPlaneTool(std::shared_ptr<ScanSessionState> state)
    : ScanDatumToolBase(std::move(state)) {}

CommandDescriptor ConstructPlaneTool::descriptor() const
{
    return {QStringLiteral("datum.construct_plane"), QStringLiteral("Reference Plane"), WorkflowTab::DatumSTL,
            QStringLiteral("Construct"), QStringLiteral("fit_plane"), QString(),
            QStringLiteral("Parametric Reference Plane: 3 References, Offset, Angle, Midplane, 3-Point, Tangent to Cylinder"), false};
}

PropertySchema ConstructPlaneTool::propertySchema() const
{
    PropertySchema schema;
    schema.addField(PickSlotField{QStringLiteral("ref1"), QStringLiteral("First Reference"), kScanMeshSelectionMask, 0, 1, true});
    schema.addField(PickSlotField{QStringLiteral("ref2"), QStringLiteral("Second Reference"), kScanMeshSelectionMask, 0, 1, true});
    schema.addField(PickSlotField{QStringLiteral("ref3"), QStringLiteral("Third Reference"), kScanMeshSelectionMask, 0, 1, false});
    schema.addField(SegmentedToggleField{QStringLiteral("mode"), QStringLiteral("Method"),
        {QStringLiteral("Auto / Offset"), QStringLiteral("At Angle"), QStringLiteral("Midplane"),
         QStringLiteral("Through 3 Points"), QStringLiteral("Normal: Line + Pt"),
         QStringLiteral("Through: Line + Pt"), QStringLiteral("Parallel @ Point"),
         QStringLiteral("Tangent to Cylinder")}, m_modeIndex});
    schema.addField(SegmentedToggleField{QStringLiteral("base"), QStringLiteral("Fallback Base"),
        {QStringLiteral("XY"), QStringLiteral("XZ"), QStringLiteral("YZ"), QStringLiteral("Last Fit")}, m_baseIndex});
    schema.addField(SegmentedToggleField{QStringLiteral("line_rel"), QStringLiteral("Auto Line+Pt"),
        {QStringLiteral("Normal"), QStringLiteral("Through")}, m_lineRelIndex});
    schema.addField(NumericExprField{QStringLiteral("offset"), QStringLiteral("Offset"), QStringLiteral("mm"), -5000.0, 5000.0, 5.0, m_offsetMm});
    schema.addField(NumericExprField{QStringLiteral("angle"), QStringLiteral("Angle"), QStringLiteral("deg"), -180.0, 180.0, 5.0, m_angleDeg});
    schema.addField(CheckboxField{QStringLiteral("tangentPerp"), QStringLiteral("Tangent Perpendicular"), m_tangentPerp});
    schema.addField(CheckboxField{QStringLiteral("flip"), QStringLiteral("Flip Normal / Offset"), m_flip});
    schema.addField(LiveMetricBanner{QStringLiteral("construct_status"), QStringLiteral("Plane Status"), liveMetricSeverity(), liveMetricText()});
    return schema;
}

int ConstructPlaneTool::livePickCount() const
{
    int count = 0;
    for (const auto& r : m_refSlots) if (r.isValid()) ++count;
    return count;
}

void ConstructPlaneTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    clearReferences();
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(QStringLiteral("Reference Plane: click B-Rep Face / Cylinder / Edge / Vertex or Plane (up to 3 refs)"));
    }
    refreshState();
}

void ConstructPlaneTool::rebuildLegacyVectorsFromSlots()
{
    m_points.clear();
    m_lines.clear();
    m_planes.clear();
    for (const auto& r : m_refSlots) {
        if (!r.isValid()) continue;
        if (r.kind == Model::DatumRefKind::Point) {
            m_points.push_back({r.point1, r.label});
        } else if (r.kind == Model::DatumRefKind::LinearEdge || r.kind == Model::DatumRefKind::DatumAxis) {
            m_lines.push_back({r.point1, r.point2, r.label});
        } else if (r.kind == Model::DatumRefKind::PlanarFace || r.kind == Model::DatumRefKind::ReferencePlane) {
            m_planes.push_back({r.plane, r.label});
        }
    }
}

void ConstructPlaneTool::addTypedReference(const Model::DatumRefInput& ref, int targetSlot)
{
    if (!ref.isValid()) return;
    int slot = targetSlot;
    if (slot < 0 || slot > 2) {
        slot = -1;
        for (int i = 0; i < 3; ++i) {
            if (!m_refSlots[static_cast<size_t>(i)].isValid()) { slot = i; break; }
        }
        if (slot < 0) slot = 2;
    }
    m_refSlots[static_cast<size_t>(slot)] = ref;
    if (ref.kind == Model::DatumRefKind::CylindricalFace && m_modeIndex == AutoOrOffset) {
        m_modeIndex = TangentToCylinder;
    }
    rebuildLegacyVectorsFromSlots();
    refreshState();
}

void ConstructPlaneTool::removeReferenceSlot(int slotIdx)
{
    if (slotIdx < 0 || slotIdx > 2) return;
    m_refSlots[static_cast<size_t>(slotIdx)] = Model::DatumRefInput{};
    rebuildLegacyVectorsFromSlots();
    refreshState();
}

QStringList ConstructPlaneTool::chipLabelsForSlot(int slotIdx) const
{
    if (slotIdx < 0 || slotIdx > 2) return {};
    const auto& r = m_refSlots[static_cast<size_t>(slotIdx)];
    if (!r.isValid()) return {};
    return {r.label.isEmpty() ? QStringLiteral("Ref %1").arg(slotIdx + 1) : r.label};
}

void ConstructPlaneTool::addPointReference(const Eigen::Vector3d& pt, const QString& label)
{
    if (!pt.allFinite()) return;
    Model::DatumRefInput ref;
    ref.kind = Model::DatumRefKind::Point;
    ref.point1 = pt;
    ref.label = label.isEmpty() ? QStringLiteral("Pt (%1,%2,%3)").arg(pt.x(), 0, 'f', 1).arg(pt.y(), 0, 'f', 1).arg(pt.z(), 0, 'f', 1) : label;
    addTypedReference(ref);
}

void ConstructPlaneTool::addLineReference(const Eigen::Vector3d& p1, const Eigen::Vector3d& p2, const QString& label)
{
    if (!p1.allFinite() || !p2.allFinite() || (p2 - p1).norm() < 0.5) return;
    Model::DatumRefInput ref;
    ref.kind = Model::DatumRefKind::DatumAxis;
    ref.point1 = p1;
    ref.point2 = p2;
    ref.axisDir = (p2 - p1).normalized();
    ref.label = label.isEmpty() ? QStringLiteral("Line") : label;
    addTypedReference(ref);
}

void ConstructPlaneTool::addPlaneReference(const Geometry::Plane& plane, const QString& label)
{
    Model::DatumRefInput ref;
    ref.kind = Model::DatumRefKind::ReferencePlane;
    ref.plane = plane;
    ref.label = label.isEmpty() ? QStringLiteral("Plane") : label;
    addTypedReference(ref);
}

void ConstructPlaneTool::clearReferences()
{
    m_refSlots = {};
    m_points.clear();
    m_lines.clear();
    m_planes.clear();
    if (m_state) m_state->clearDatumDraftPreview();
}

void ConstructPlaneTool::onEntityPicked(const PickHit& hit)
{
    if (hit.categoryMask == kConstructRefPlaneMask && m_state && m_state->partDocument) {
        if (const auto* rp = m_state->partDocument->referencePlane(hit.entityId)) {
            Model::DatumRefInput ref;
            ref.kind = Model::DatumRefKind::ReferencePlane;
            ref.referencePlaneId = rp->id;
            ref.plane = rp->plane;
            ref.label = rp->name;
            addTypedReference(ref);
        }
        return;
    }
    const Eigen::Vector3d pt(hit.worldX, hit.worldY, hit.worldZ);
    if (pt.allFinite()) addPointReference(pt, hit.label);
}

void ConstructPlaneTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    if (key == QLatin1String("mode")) {
        if (const auto* idx = std::get_if<int>(&value)) m_modeIndex = std::clamp(*idx, 0, static_cast<int>(TangentToCylinder));
    } else if (key == QLatin1String("base")) {
        if (const auto* idx = std::get_if<int>(&value)) m_baseIndex = std::clamp(*idx, 0, 3);
    } else if (key == QLatin1String("line_rel")) {
        if (const auto* idx = std::get_if<int>(&value)) m_lineRelIndex = std::clamp(*idx, 0, 1);
    } else if (key == QLatin1String("offset") || key == QLatin1String("offset_mm")) {
        m_offsetMm = parseScanNumericProperty(value, QStringLiteral("mm"), m_offsetValid);
    } else if (key == QLatin1String("angle") || key == QLatin1String("angle_deg")) {
        m_angleDeg = parseScanNumericProperty(value, QStringLiteral("deg"), m_angleValid);
    } else if (key == QLatin1String("flip")) {
        if (const auto* b = std::get_if<bool>(&value)) m_flip = *b;
    } else if (key == QLatin1String("tangentPerp")) {
        if (const auto* b = std::get_if<bool>(&value)) m_tangentPerp = *b;
    }
    refreshState();
}

bool ConstructPlaneTool::fallbackBasePlane(Geometry::Plane& outBase, QString& errCode, QString& errMsg) const
{
    if (!m_planes.empty()) { outBase = m_planes[0].plane; return true; }
    if (m_baseIndex == 0) { outBase = Geometry::Plane::XY(); return true; }
    if (m_baseIndex == 1) { outBase = Geometry::Plane::XZ(); return true; }
    if (m_baseIndex == 2) { outBase = Geometry::Plane::YZ(); return true; }
    if (m_state && m_state->lastFittedPlane) { outBase = *m_state->lastFittedPlane; return true; }
    errCode = QStringLiteral("NO_BASE_PLANE");
    errMsg = QStringLiteral("Pick a reference plane/face or switch Fallback Base to XY/XZ/YZ.");
    return false;
}

bool ConstructPlaneTool::computePlane(
    Geometry::Plane& outPlane, QString& outKindPrefix,
    QString& outRuleSummary, QString& errCode, QString& errMsg) const
{
    if (!m_offsetValid || !std::isfinite(m_offsetMm) || !m_angleValid || !std::isfinite(m_angleDeg)) {
        errCode = QStringLiteral("INVALID_NUMBER");
        errMsg = QStringLiteral("Offset and Angle must be valid finite numbers.");
        return false;
    }

    std::vector<Model::DatumRefInput> activeRefs;
    bool hasCyl = false;
    for (const auto& r : m_refSlots) {
        if (r.isValid()) {
            activeRefs.push_back(r);
            if (r.kind == Model::DatumRefKind::CylindricalFace) hasCyl = true;
        }
    }

    // Use unified Layer 2 solver whenever TangentToCylinder or typed B-Rep/3-ref combinations apply
    if (m_modeIndex == TangentToCylinder || hasCyl) {
        const auto solved = Model::ReferenceDatumSolver::solvePlane(
            Model::RefPlaneMode::TangentToCylinder, activeRefs,
            m_offsetMm, m_angleDeg, m_flip, m_tangentPerp,
            m_state ? m_state->partDocument.data() : nullptr);
        if (!solved.ok) {
            errCode = QStringLiteral("TANGENT_SOLVE_FAILED");
            errMsg = solved.errorMessage;
            return false;
        }
        outPlane = solved.plane;
        outKindPrefix = QStringLiteral("Tangent Plane");
        outRuleSummary = QStringLiteral("Fully Defined: %1").arg(solved.ruleSummary);
        return true;
    }

    // Determine effective mode for AutoOrOffset
    int effMode = m_modeIndex;
    if (effMode == AutoOrOffset) {
        if (m_points.size() >= 3ULL) effMode = Through3Points;
        else if (m_planes.size() >= 2ULL) effMode = Midplane;
        else if (!m_planes.empty() && !m_points.empty()) effMode = ParallelAtPoint;
        else if (!m_planes.empty() && !m_lines.empty()) effMode = AtAngle;
        else if (!m_lines.empty() && !m_points.empty()) effMode = (m_lineRelIndex == 0) ? NormalToLineAtPt : ThroughLineAndPt;
        else if (!m_lines.empty()) {
            const Eigen::Vector3d mid = 0.5 * (m_lines[0].p1 + m_lines[0].p2);
            const Eigen::Vector3d d = (m_lines[0].p2 - m_lines[0].p1).normalized();
            outPlane = buildPlane(mid, d, Eigen::Vector3d::UnitX(), m_flip);
            outKindPrefix = QStringLiteral("Normal Plane");
            outRuleSummary = QStringLiteral("Normal to %1 @ Midpoint").arg(m_lines[0].label);
            return true;
        } else if (!m_points.empty()) {
            errCode = QStringLiteral("UNDER_DEFINED_POINTS");
            errMsg = QStringLiteral("Under Defined (%1/3 pts) — pick more points, a plane, or a line.").arg(m_points.size());
            return false;
        }
    }

    // Add fallback base plane (and fallback axis for AtAngle) if needed
    if (m_planes.empty() && (effMode == AutoOrOffset || effMode == AtAngle || effMode == ParallelAtPoint || effMode == Midplane)) {
        Geometry::Plane base;
        if (!fallbackBasePlane(base, errCode, errMsg)) return false;
        Model::DatumRefInput baseRef;
        baseRef.kind = Model::DatumRefKind::ReferencePlane;
        baseRef.plane = base;
        activeRefs.insert(activeRefs.begin(), baseRef);
        if (effMode == AtAngle && m_lines.empty()) {
            Model::DatumRefInput axRef;
            axRef.kind = Model::DatumRefKind::DatumAxis;
            axRef.point1 = toEigen(base.origin());
            axRef.axisDir = toEigen(base.xAxis()).normalized();
            axRef.point2 = axRef.point1 + axRef.axisDir * 100.0;
            activeRefs.push_back(axRef);
        }
        if (effMode == Midplane && m_baseIndex != 3 && m_state && m_state->lastFittedPlane) {
            Model::DatumRefInput fitRef;
            fitRef.kind = Model::DatumRefKind::ReferencePlane;
            fitRef.plane = *m_state->lastFittedPlane;
            activeRefs.push_back(fitRef);
        }
    } else if (effMode == AtAngle && !m_planes.empty() && m_lines.empty()) {
        Model::DatumRefInput axRef;
        axRef.kind = Model::DatumRefKind::DatumAxis;
        axRef.point1 = toEigen(m_planes[0].plane.origin());
        axRef.axisDir = toEigen(m_planes[0].plane.xAxis()).normalized();
        axRef.point2 = axRef.point1 + axRef.axisDir * 100.0;
        activeRefs.push_back(axRef);
    }

    const Model::RefPlaneMode solverMode = (effMode == AutoOrOffset) ? Model::RefPlaneMode::Offset : toSolverMode(effMode);
    if (solverMode == Model::RefPlaneMode::Midplane && activeRefs.size() < 2) {
        if (m_planes.size() == 1ULL) {
            errCode = QStringLiteral("NEED_SECOND_PLANE");
            errMsg = QStringLiteral("Midplane: 1/2 planes picked — pick a 2nd plane/face.");
            return false;
        }
        Geometry::Plane base;
        if (!fallbackBasePlane(base, errCode, errMsg)) return false;
        const Eigen::Vector3d o = toEigen(base.origin()), n = toEigen(base.normal()).normalized(), x = toEigen(base.xAxis()).normalized();
        outPlane = buildPlane(o + n * ((m_flip ? -0.5 : 0.5) * m_offsetMm), n, x, m_flip);
        outKindPrefix = QStringLiteral("Midplane");
        outRuleSummary = QStringLiteral("Midplane (half-offset)");
        return true;
    }

    const auto solved = Model::ReferenceDatumSolver::solvePlane(
        solverMode, activeRefs, m_offsetMm, m_angleDeg, m_flip, m_tangentPerp,
        m_state ? m_state->partDocument.data() : nullptr);
    if (!solved.ok) {
        errCode = QStringLiteral("PLANE_SOLVE_FAILED");
        errMsg = solved.errorMessage;
        return false;
    }
    outPlane = solved.plane;
    switch (solverMode) {
    case Model::RefPlaneMode::AtAngle: outKindPrefix = QStringLiteral("Angle Plane"); break;
    case Model::RefPlaneMode::Midplane: outKindPrefix = QStringLiteral("Midplane"); break;
    case Model::RefPlaneMode::Through3Points: outKindPrefix = QStringLiteral("3-Point Plane"); break;
    case Model::RefPlaneMode::NormalToCurveAtPoint: outKindPrefix = QStringLiteral("Normal Plane"); break;
    case Model::RefPlaneMode::ThroughLineAndPoint: outKindPrefix = QStringLiteral("Through Plane"); break;
    case Model::RefPlaneMode::ParallelAtPoint: outKindPrefix = QStringLiteral("Parallel Plane"); break;
    case Model::RefPlaneMode::TangentToCylinder: outKindPrefix = QStringLiteral("Tangent Plane"); break;
    default: outKindPrefix = QStringLiteral("Offset Plane"); break;
    }
    outRuleSummary = QStringLiteral("Fully Defined: %1").arg(solved.ruleSummary);
    return true;
}

void ConstructPlaneTool::syncDraftPreview() const
{
    if (!m_state) return;
    DatumDraftPreview preview;
    for (size_t i = 0; i < m_points.size(); ++i) preview.points.push_back({QStringLiteral("P%1").arg(i + 1ULL), m_points[i].pos, false});
    for (const auto& ln : m_lines) preview.segments.push_back({ln.p1, ln.p2, ln.label, true});
    Geometry::Plane pl; QString kind, rule, code, msg;
    if (computePlane(pl, kind, rule, code, msg)) {
        preview.plane = pl;
        preview.planeLabel = QStringLiteral("Preview: %1").arg(kind);
    }
    m_state->setDatumDraftPreview(std::move(preview));
}

void ConstructPlaneTool::refreshState()
{
    syncDraftPreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

ValidationSummary ConstructPlaneTool::validate() const
{
    Geometry::Plane p; QString kind, rule, code, msg;
    return computePlane(p, kind, rule, code, msg) ? ValidationSummary::ok() : ValidationSummary::error(code, msg);
}

std::unique_ptr<QUndoCommand> ConstructPlaneTool::commit()
{
    Geometry::Plane p; QString kind, rule, code, msg;
    if (!computePlane(p, kind, rule, code, msg) || !m_state) return nullptr;
    m_state->clearDatumDraftPreview();

    std::vector<Model::DatumRefInput> activeRefs;
    bool hasParametricRef = false;
    for (const auto& r : m_refSlots) {
        if (!r.isValid()) continue;
        if (r.sourceFeatureId > 0 || r.referencePlaneId != 0 ||
            r.kind == Model::DatumRefKind::PlanarFace ||
            r.kind == Model::DatumRefKind::CylindricalFace ||
            r.kind == Model::DatumRefKind::ReferencePlane) {
            hasParametricRef = true;
        }
        activeRefs.push_back(r);
    }
    const QString planeName = nextUniqueDatumPlaneName(m_state->partDocument.data(), kind);
    if (hasParametricRef && m_state->partDocument) {
        const Model::RefPlaneMode sm = (m_modeIndex == AutoOrOffset && activeRefs.size() == 1 &&
            (activeRefs[0].kind == Model::DatumRefKind::PlanarFace || activeRefs[0].kind == Model::DatumRefKind::ReferencePlane))
            ? Model::RefPlaneMode::Offset : toSolverMode(m_modeIndex);
        return makeAddParametricRefPlaneCommand(
            m_state, planeName, sm, std::move(activeRefs),
            m_offsetMm, m_angleDeg, m_flip, m_tangentPerp, p);
    }
    return makeAddDatumPlaneCommand(m_state, planeName, p, false);
}

void ConstructPlaneTool::onCancel()
{
    clearReferences();
}

QString ConstructPlaneTool::liveMetricText() const
{
    Geometry::Plane p; QString kind, rule, code, msg;
    if (!computePlane(p, kind, rule, code, msg)) return msg;
    return QStringLiteral("%1 | O=(%2,%3,%4) N=(%5,%6,%7)")
        .arg(rule)
        .arg(p.origin().x(), 0, 'f', 1).arg(p.origin().y(), 0, 'f', 1).arg(p.origin().z(), 0, 'f', 1)
        .arg(p.normal().x(), 0, 'f', 2).arg(p.normal().y(), 0, 'f', 2).arg(p.normal().z(), 0, 'f', 2);
}

DiagnosticSeverity ConstructPlaneTool::liveMetricSeverity() const
{
    Geometry::Plane p; QString kind, rule, code, msg;
    return computePlane(p, kind, rule, code, msg) ? DiagnosticSeverity::Info : DiagnosticSeverity::Error;
}

} // namespace TubeCAD::App
