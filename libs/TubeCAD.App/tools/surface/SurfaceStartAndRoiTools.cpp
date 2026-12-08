// libs/TubeCAD.App/tools/surface/SurfaceStartAndRoiTools.cpp
#include "surface/SurfaceStartAndRoiTools.h"

#include <TubeCAD/SubDCore/InstantMeshesAdapter.h>
#include <TubeCAD/SubDCore/SubDPrimitivesExt.h>

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>

namespace TubeCAD::App {

namespace {

const QStringList kPrimTypes = {
    QStringLiteral("Plane Sheet"),
    QStringLiteral("Box"),
    QStringLiteral("Cylinder"),
    QStringLiteral("Sub-D Loft"),
    QStringLiteral("Offset Wrap +12 mm")
};

const QStringList kRoiModes = {
    QStringLiteral("Box"),
    QStringLiteral("Lasso"),
    QStringLiteral("Plane Cut"),
    QStringLiteral("Curved Wand")
};

} // namespace

// === 1. SurfaceCreatePrimitiveTool (INS-SF-01/F04) ===
SurfaceCreatePrimitiveTool::SurfaceCreatePrimitiveTool(std::shared_ptr<SurfaceToolSession> session, int initialTypeIndex)
    : m_session(std::move(session))
    , m_primType(std::clamp(initialTypeIndex, 0, static_cast<int>(kPrimTypes.size()) - 1))
{}

CommandDescriptor SurfaceCreatePrimitiveTool::descriptor() const
{
    CommandDescriptor d;
    d.id = QStringLiteral("surf.create_prim");
    d.label = QStringLiteral("Create Sub-D Primitive");
    d.tab = WorkflowTab::Solid3D;
    d.ribbonGroup = QStringLiteral("Start & Scan");
    d.iconPath = QStringLiteral("sf_create_prim");
    d.tooltip = QStringLiteral("Create Plane Sheet, Box, Cylinder, Sub-D Loft, or Offset Wrap +12 mm");
    return d;
}

PropertySchema SurfaceCreatePrimitiveTool::propertySchema() const
{
    PropertySchema s;
    s.addField(SegmentedToggleField{QStringLiteral("primType"), QStringLiteral("Primitive"), kPrimTypes, m_primType});
    s.addField(NumericExprField{QStringLiteral("widthMm"), QStringLiteral("Width"), QStringLiteral("mm"), 10.0, 4000.0, 10.0, m_widthMm});
    s.addField(NumericExprField{QStringLiteral("depthMm"), QStringLiteral("Depth"), QStringLiteral("mm"), 10.0, 4000.0, 10.0, m_depthMm});
    s.addField(NumericExprField{QStringLiteral("heightMm"), QStringLiteral("Height / Length"), QStringLiteral("mm"), 10.0, 4000.0, 10.0, m_heightMm});
    s.addField(NumericExprField{QStringLiteral("radiusMm"), QStringLiteral("Radius"), QStringLiteral("mm"), 5.0, 2000.0, 5.0, m_radiusMm});
    s.addField(NumericExprField{QStringLiteral("offsetMm"), QStringLiteral("Wrap Offset"), QStringLiteral("mm"), 2.0, 150.0, 2.0, m_offsetMm});
    s.addField(NumericExprField{QStringLiteral("uSpans"), QStringLiteral("U Spans"), QStringLiteral(""), 2.0, 32.0, 1.0, static_cast<double>(m_uSpans)});
    s.addField(NumericExprField{QStringLiteral("vSpans"), QStringLiteral("V Spans"), QStringLiteral(""), 2.0, 32.0, 1.0, static_cast<double>(m_vSpans)});
    s.addField(LiveMetricBanner{QStringLiteral("metric"), QStringLiteral("Cage"), m_metricSeverity, m_metricText});
    return s;
}

bool SurfaceCreatePrimitiveTool::buildPreviewCage(SubDCore::SubDCage& outCage, QString& errOut) const
{
    const int u = std::clamp(m_uSpans, 2, 32);
    const int v = std::clamp(m_vSpans, 2, 32);
    switch (m_primType) {
    case 0: // Plane Sheet
        outCage = SubDCore::SubDCage::makePlaneGrid(m_widthMm, m_depthMm, u, v);
        return !outCage.empty();
    case 1: // Box
        outCage = SubDCore::SubDCage::makeBox(m_widthMm * 0.5, m_depthMm * 0.5, m_heightMm * 0.5);
        return !outCage.empty();
    case 2: // Cylinder
        outCage = SubDCore::SubDCage::makeCylinder(m_radiusMm, m_heightMm, std::max(6, u), std::max(2, v), false);
        return !outCage.empty();
    case 3: { // Sub-D Loft (2 closed rectangular/oval profiles along Z)
        std::vector<SubDCore::LoftProfileLoop> loops(2);
        const int nPts = std::max(8, u);
        constexpr double kTwoPi = 6.28318530717958647692;
        for (int li = 0; li < 2; ++li) {
            loops[li].name = li == 0 ? "Section1" : "Section2";
            loops[li].closed = true;
            const double z = li == 0 ? 0.0 : m_heightMm;
            const double rx = (li == 0 ? 0.5 : 0.38) * m_widthMm;
            const double ry = (li == 0 ? 0.5 : 0.42) * m_depthMm;
            for (int k = 0; k < nPts; ++k) {
                const double a = kTwoPi * static_cast<double>(k) / static_cast<double>(nPts);
                loops[li].points.emplace_back(rx * std::cos(a), ry * std::sin(a), z);
            }
        }
        SubDCore::SubDLoftOptions lOpts;
        lOpts.uSpans = nPts;
        lOpts.vSpansPerSeg = std::max(2, v);
        const auto res = SubDCore::SubDPrimitivesExt::makeSubDLoft(loops, lOpts);
        if (!res.ok) {
            errOut = QString::fromStdString(res.errorMessage);
            return false;
        }
        outCage = res.cage;
        return true;
    }
    case 4: { // Offset Wrap +12 mm around scan BVH or default bounds
        SubDCore::OffsetWrapOptions wOpts;
        wOpts.offsetMm = m_offsetMm;
        wOpts.targetQuads = std::max(24, u * v * 4);
        if (m_session && m_session->scanState && m_session->scanState->bvh) {
            const auto res = SubDCore::SubDPrimitivesExt::makeOffsetWrap(m_session->scanState->bvh, wOpts);
            if (!res.ok) { errOut = QString::fromStdString(res.errorMessage); return false; }
            outCage = res.cage;
            return true;
        }
        Scan::BoundingBox3f bb;
        bb.valid = true;
        bb.min[0] = static_cast<float>(-0.5 * m_widthMm);
        bb.min[1] = static_cast<float>(-0.5 * m_depthMm);
        bb.min[2] = static_cast<float>(-0.5 * m_heightMm);
        bb.max[0] = static_cast<float>(0.5 * m_widthMm);
        bb.max[1] = static_cast<float>(0.5 * m_depthMm);
        bb.max[2] = static_cast<float>(0.5 * m_heightMm);
        const auto res = SubDCore::SubDPrimitivesExt::makeOffsetWrapFromBounds(bb, wOpts);
        if (!res.ok) { errOut = QString::fromStdString(res.errorMessage); return false; }
        outCage = res.cage;
        return true;
    }
    }
    return false;
}

void SurfaceCreatePrimitiveTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    SubDCore::SubDCage preview;
    QString err;
    if (buildPreviewCage(preview, err)) {
        m_metricText = QStringLiteral("%1 · %2 quads · %3 verts")
            .arg(kPrimTypes[m_primType]).arg(preview.faceCount()).arg(preview.vertexCount());
        m_metricSeverity = DiagnosticSeverity::Info;
    }
    if (m_ctx.setPromptText) m_ctx.setPromptText(QStringLiteral("Configure Sub-D primitive parameters and press OK / Enter."));
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SurfaceCreatePrimitiveTool::onEntityPicked(const PickHit&) {}

void SurfaceCreatePrimitiveTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = false;
    if (key == QLatin1String("primType")) m_primType = SurfaceToolSession::parseChoiceIndex(value, kPrimTypes);
    else if (key == QLatin1String("widthMm")) { const double v = SurfaceToolSession::parseNumeric(value, QStringLiteral("mm"), ok); if (ok) m_widthMm = v; }
    else if (key == QLatin1String("depthMm")) { const double v = SurfaceToolSession::parseNumeric(value, QStringLiteral("mm"), ok); if (ok) m_depthMm = v; }
    else if (key == QLatin1String("heightMm")) { const double v = SurfaceToolSession::parseNumeric(value, QStringLiteral("mm"), ok); if (ok) m_heightMm = v; }
    else if (key == QLatin1String("radiusMm")) { const double v = SurfaceToolSession::parseNumeric(value, QStringLiteral("mm"), ok); if (ok) m_radiusMm = v; }
    else if (key == QLatin1String("offsetMm")) { const double v = SurfaceToolSession::parseNumeric(value, QStringLiteral("mm"), ok); if (ok) m_offsetMm = v; }
    else if (key == QLatin1String("uSpans")) { const double v = SurfaceToolSession::parseNumeric(value, QStringLiteral(""), ok); if (ok) m_uSpans = static_cast<int>(std::llround(v)); }
    else if (key == QLatin1String("vSpans")) { const double v = SurfaceToolSession::parseNumeric(value, QStringLiteral(""), ok); if (ok) m_vSpans = static_cast<int>(std::llround(v)); }

    SubDCore::SubDCage preview;
    QString err;
    if (buildPreviewCage(preview, err)) {
        m_metricText = QStringLiteral("%1 · %2 quads · %3 verts")
            .arg(kPrimTypes[m_primType]).arg(preview.faceCount()).arg(preview.vertexCount());
        m_metricSeverity = DiagnosticSeverity::Info;
    } else {
        m_metricText = err;
        m_metricSeverity = DiagnosticSeverity::Error;
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

ValidationSummary SurfaceCreatePrimitiveTool::validate() const
{
    ValidationSummary vs;
    if (m_widthMm <= 1.0 || m_depthMm <= 1.0 || m_heightMm <= 1.0 || m_radiusMm <= 1.0) {
        vs.addDiagnostic(DiagnosticSeverity::Error, QStringLiteral("ERR_SUBD_DIM"),
                         QStringLiteral("Primitive dimensions must be > 1.0 mm."));
        return vs;
    }
    vs.addDiagnostic(DiagnosticSeverity::Info, QStringLiteral("OK"),
                     m_metricText.isEmpty() ? QStringLiteral("Ready to create Sub-D cage.") : m_metricText);
    return vs;
}

bool SurfaceCreatePrimitiveTool::isReadyToPreview() const { return validate().valid; }

std::unique_ptr<QUndoCommand> SurfaceCreatePrimitiveTool::commit()
{
    if (!m_session) return nullptr;
    SubDCore::SubDCage next;
    QString err;
    if (!buildPreviewCage(next, err)) return nullptr;
    const SubDCore::SubDCage before = m_session->activeCage;
    if (!m_session->inSubDEditMode) {
        m_session->activeCage = next;
        m_session->beginNewSession(m_session->activeSubDName);
    } else {
        m_session->pushLocalUndoSnapshot();
        m_session->activeCage = next;
        m_session->clearTopologyBoundWave2State(true);
        m_session->clearSelection();
        m_session->checkCageSelfIntersection();
        m_session->notifyTopologyChanged();
    }
    return m_session->makeLocalCageUndoCommand(QStringLiteral("Create %1").arg(kPrimTypes[m_primType]), before, next);
}

void SurfaceCreatePrimitiveTool::onCancel() {}

// === 2. SurfaceSmartRoiTool (INS-SF-01/F05) ===
SurfaceSmartRoiTool::SurfaceSmartRoiTool(std::shared_ptr<SurfaceToolSession> session)
    : m_session(std::move(session))
{}

CommandDescriptor SurfaceSmartRoiTool::descriptor() const
{
    CommandDescriptor d;
    d.id = QStringLiteral("surf.smart_roi");
    d.label = QStringLiteral("Smart Scan ROI");
    d.tab = WorkflowTab::Solid3D;
    d.ribbonGroup = QStringLiteral("Start & Scan");
    d.iconPath = QStringLiteral("sf_smart_roi");
    d.tooltip = QStringLiteral("Zero-copy Smart Scan ROI (Box / Lasso / Plane / Curved Wand) with Keep Holes");
    return d;
}

PropertySchema SurfaceSmartRoiTool::propertySchema() const
{
    PropertySchema s;
    s.addField(SegmentedToggleField{QStringLiteral("roiMode"), QStringLiteral("ROI Mode"), kRoiModes, m_mode});
    s.addField(NumericExprField{QStringLiteral("maxDihedralDeg"), QStringLiteral("Curved Step Angle"), QStringLiteral("deg"), 4.0, 60.0, 1.0, m_maxDihedralDeg});
    s.addField(CheckboxField{QStringLiteral("antiBleed"), QStringLiteral("Anti-Bleed Front-Only Camera"), m_antiBleed});
    s.addField(CheckboxField{QStringLiteral("fillPinholes"), QStringLiteral("Fill Pinholes (<= 30 edges)"), m_fillPinholes});
    s.addField(CheckboxField{QStringLiteral("preserveHoles"), QStringLiteral("Keep Mounting Holes Open"), m_preserveHoles});
    s.addField(LiveMetricBanner{QStringLiteral("metric"), QStringLiteral("ROI Status"), m_metricSeverity, m_metricText});
    return s;
}

SubDCore::SmartRoiOptions SurfaceSmartRoiTool::buildOptions() const
{
    SubDCore::SmartRoiOptions opts;
    opts.mode = static_cast<SubDCore::SmartRoiMode>(std::clamp(m_mode, 0, 3));
    if (m_session && m_session->scanState && m_session->scanState->rawMesh) {
        const auto& raw = *m_session->scanState->rawMesh;
        const Scan::BoundingBox3f rawBounds = raw.bounds();
        const bool denseScan = raw.triangleCount() > 300000ULL;
        Scan::BoundingBox3f roiBox = (m_session->scanState->cropActive && m_session->scanState->cropBox.valid)
            ? m_session->scanState->cropBox : rawBounds;

        Eigen::Vector3d center = roiBox.valid
            ? Eigen::Vector3d(0.5 * (roiBox.min[0] + roiBox.max[0]),
                              0.5 * (roiBox.min[1] + roiBox.max[1]),
                              0.5 * (roiBox.min[2] + roiBox.max[2]))
            : Eigen::Vector3d::Zero();
        if (m_hasSeedPoint) center = m_seedPoint;

        Eigen::Vector3d surfNormal = Eigen::Vector3d::UnitZ();
        if (m_session->scanState->bvh && !m_session->scanState->bvh->empty() && roiBox.valid) {
            const Eigen::Vector3d span(roiBox.max[0] - roiBox.min[0],
                                       roiBox.max[1] - roiBox.min[1],
                                       roiBox.max[2] - roiBox.min[2]);
            Scan::ClosestPointHit hit;
            if (m_session->scanState->bvh->closestPoint(center, hit, std::max(50.0, span.norm()))) {
                center = hit.position;
                if (hit.normal.squaredNorm() > 1e-8) surfNormal = hit.normal.normalized();
            }
        }
        if (denseScan && !m_session->scanState->cropActive && roiBox.valid) {
            constexpr float kHalfMm = 75.0f;
            roiBox.min[0] = static_cast<float>(center.x()) - kHalfMm;
            roiBox.max[0] = static_cast<float>(center.x()) + kHalfMm;
            roiBox.min[1] = static_cast<float>(center.y()) - kHalfMm;
            roiBox.max[1] = static_cast<float>(center.y()) + kHalfMm;
            roiBox.min[2] = static_cast<float>(center.z()) - kHalfMm;
            roiBox.max[2] = static_cast<float>(center.z()) + kHalfMm;
            roiBox.valid = true;
        }

        opts.box = roiBox;
        opts.curvedFlood.searchBox = roiBox;
        opts.curvedFlood.seedPoint = center;
        if (denseScan) opts.curvedFlood.maxRadiusMm = 90.0;
        opts.planeCut.broadphaseBox = roiBox;
        opts.planeCut.origin = center;
        opts.planeCut.normal = surfNormal;

        // Populate default orthographic LassoFrustum aligned with local fairing normal
        opts.lasso.broadphaseBox = roiBox;
        opts.lasso.orthographic = true;
        Eigen::Vector3d fwd = -surfNormal;
        if (m_session->scanState->lastCameraDirRaw.has_value() &&
            m_session->scanState->lastCameraDirRaw->squaredNorm() > 1e-8 &&
            m_session->scanState->lastCameraDirRaw->normalized().dot(surfNormal) < -0.15) {
            fwd = m_session->scanState->lastCameraDirRaw->normalized();
        }
        const Eigen::Vector3d refUp = (std::abs(fwd.z()) < 0.9) ? Eigen::Vector3d::UnitZ() : Eigen::Vector3d::UnitY();
        const Eigen::Vector3d rAx = refUp.cross(fwd).normalized();
        const Eigen::Vector3d uAx = fwd.cross(rAx).normalized();
        const double halfExtent = roiBox.valid
            ? std::max(25.0, 0.55 * Eigen::Vector3d(roiBox.max[0] - roiBox.min[0],
                                                    roiBox.max[1] - roiBox.min[1],
                                                    roiBox.max[2] - roiBox.min[2]).norm())
            : 100.0;
        opts.lasso.origin = center - fwd * 500.0;
        opts.lasso.forward = fwd;
        opts.lasso.right = rAx;
        opts.lasso.up = uAx;
        opts.lasso.polygon2D = {
            {-halfExtent, -halfExtent}, {halfExtent, -halfExtent},
            {halfExtent, halfExtent}, {-halfExtent, halfExtent}
        };
    }
    opts.curvedFlood.maxDihedralDeg = m_maxDihedralDeg;
    opts.lasso.antiBleedFrontOnly = m_antiBleed;
    opts.cleanOpts.fillPinholes = m_fillPinholes;
    opts.cleanOpts.maxPinholeBoundaryEdges = m_maxPinholeEdges;
    opts.preserveNonPinholeHoles = m_preserveHoles;
    return opts;
}

void SurfaceSmartRoiTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    const bool hasScan = m_session && m_session->scanState && m_session->scanState->rawMesh && m_session->scanState->bvh;
    m_metricText = hasScan
        ? QStringLiteral("Scan ready (%1 tris). Pick seed or Apply ROI.")
              .arg(m_session->scanState->rawMesh->triangleCount())
        : QStringLiteral("Load an STL scan first to extract Smart Scan ROI.");
    m_metricSeverity = hasScan ? DiagnosticSeverity::Info : DiagnosticSeverity::Warning;
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SurfaceSmartRoiTool::onEntityPicked(const PickHit& hit)
{
    m_seedPoint = Eigen::Vector3d(hit.worldX, hit.worldY, hit.worldZ);
    m_hasSeedPoint = true;
    m_metricText = QStringLiteral("Seed picked at (%1, %2, %3) mm")
        .arg(hit.worldX, 0, 'f', 1).arg(hit.worldY, 0, 'f', 1).arg(hit.worldZ, 0, 'f', 1);
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SurfaceSmartRoiTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = false;
    if (key == QLatin1String("roiMode")) m_mode = SurfaceToolSession::parseChoiceIndex(value, kRoiModes);
    else if (key == QLatin1String("maxDihedralDeg")) { const double v = SurfaceToolSession::parseNumeric(value, QStringLiteral("deg"), ok); if (ok) m_maxDihedralDeg = v; }
    else if (key == QLatin1String("antiBleed")) m_antiBleed = SurfaceToolSession::parseBool(value, m_antiBleed);
    else if (key == QLatin1String("fillPinholes")) m_fillPinholes = SurfaceToolSession::parseBool(value, m_fillPinholes);
    else if (key == QLatin1String("preserveHoles")) m_preserveHoles = SurfaceToolSession::parseBool(value, m_preserveHoles);
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

ValidationSummary SurfaceSmartRoiTool::validate() const
{
    ValidationSummary vs;
    const bool hasScan = m_session && m_session->scanState && m_session->scanState->rawMesh && m_session->scanState->bvh;
    if (!hasScan) {
        vs.addDiagnostic(DiagnosticSeverity::Error, QStringLiteral("ERR_ROI_EMPTY_OR_DEGENERATE"),
                         QStringLiteral("No STL scan loaded."));
        return vs;
    }
    vs.addDiagnostic(DiagnosticSeverity::Info, QStringLiteral("OK"), m_metricText);
    return vs;
}

bool SurfaceSmartRoiTool::isReadyToPreview() const { return validate().valid; }

std::unique_ptr<QUndoCommand> SurfaceSmartRoiTool::commit()
{
    if (!validate().valid) return nullptr;
    const auto opts = buildOptions();
    const auto res = SubDCore::ScanSmartRoiOps::extractAndClean(
        *m_session->scanState->rawMesh, *m_session->scanState->bvh, opts);
    m_session->roiOptions = opts;
    m_session->lastRoiResult = res;
    if (!res.ok) {
        m_metricSeverity = DiagnosticSeverity::Error;
        m_metricText = QString::fromStdString(res.errorMessage);
        return nullptr;
    }
    m_metricSeverity = DiagnosticSeverity::Info;
    m_metricText = QStringLiteral("%1 tris clean · %2 pinholes filled · %3 holes kept")
        .arg(res.mesh.triangles.size()).arg(res.pinholesFilledCount).arg(res.preservedHoleLoopCount);
    m_session->lastStatusSummary = m_metricText;
    return std::make_unique<QUndoCommand>(QStringLiteral("Smart Scan ROI"));
}

void SurfaceSmartRoiTool::onCancel() {}

// === 3. SurfaceAutoQuadWrapTool (INS-SF-01/F06) ===
SurfaceAutoQuadWrapTool::SurfaceAutoQuadWrapTool(std::shared_ptr<SurfaceToolSession> session)
    : m_session(std::move(session))
{}

CommandDescriptor SurfaceAutoQuadWrapTool::descriptor() const
{
    CommandDescriptor d;
    d.id = QStringLiteral("surf.auto_quad_wrap");
    d.label = QStringLiteral("Auto-Quad Wrap");
    d.tab = WorkflowTab::Solid3D;
    d.ribbonGroup = QStringLiteral("Start & Scan");
    d.iconPath = QStringLiteral("sf_auto_quad");
    d.tooltip = QStringLiteral("1-click pure quad wrap (100..1200 quads, multi-scale crease filter +-1.8 mm)");
    return d;
}

PropertySchema SurfaceAutoQuadWrapTool::propertySchema() const
{
    PropertySchema s;
    s.addField(SliderField{QStringLiteral("targetQuads"), QStringLiteral("Target Quads"), 100.0, 1200.0, static_cast<double>(m_targetQuads)});
    s.addField(NumericExprField{QStringLiteral("creaseDeg"), QStringLiteral("Crease Angle"), QStringLiteral("deg"), 20.0, 60.0, 1.0, m_creaseDeg});
    s.addField(CheckboxField{QStringLiteral("alignBoundaries"), QStringLiteral("Align to Boundaries"), m_alignBoundaries});
    s.addField(CheckboxField{QStringLiteral("useSymmetryGuide"), QStringLiteral("Link Symmetry Plane Guide"), m_useSymmetryGuide});
    s.addField(LiveMetricBanner{QStringLiteral("metric"), QStringLiteral("Quad Wrap"), m_metricSeverity, m_metricText});
    return s;
}

void SurfaceAutoQuadWrapTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    const bool hasRoi = m_session && m_session->lastRoiResult.ok && !m_session->lastRoiResult.mesh.empty();
    m_metricText = hasRoi
        ? QStringLiteral("ROI ready (%1 tris) -> Target %2 quads")
              .arg(m_session->lastRoiResult.mesh.triangles.size()).arg(m_targetQuads)
        : QStringLiteral("Run Smart Scan ROI first to extract a clean scan region.");
    m_metricSeverity = hasRoi ? DiagnosticSeverity::Info : DiagnosticSeverity::Warning;
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SurfaceAutoQuadWrapTool::onEntityPicked(const PickHit&) {}

void SurfaceAutoQuadWrapTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = false;
    if (key == QLatin1String("targetQuads")) {
        const double v = SurfaceToolSession::parseNumeric(value, QStringLiteral(""), ok);
        if (ok) m_targetQuads = std::clamp(static_cast<int>(std::llround(v)), 100, 1200);
    } else if (key == QLatin1String("creaseDeg")) {
        const double v = SurfaceToolSession::parseNumeric(value, QStringLiteral("deg"), ok);
        if (ok) m_creaseDeg = std::clamp(v, 20.0, 60.0);
    } else if (key == QLatin1String("alignBoundaries")) {
        m_alignBoundaries = SurfaceToolSession::parseBool(value, m_alignBoundaries);
    } else if (key == QLatin1String("useSymmetryGuide")) {
        m_useSymmetryGuide = SurfaceToolSession::parseBool(value, m_useSymmetryGuide);
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

ValidationSummary SurfaceAutoQuadWrapTool::validate() const
{
    ValidationSummary vs;
    const bool hasRoi = m_session && m_session->lastRoiResult.ok && !m_session->lastRoiResult.mesh.empty();
    if (!hasRoi) {
        vs.addDiagnostic(DiagnosticSeverity::Error, QStringLiteral("ERR_ROI_REQUIRED"),
                         QStringLiteral("No clean Smart Scan ROI available for Auto-Quad Wrap."));
        return vs;
    }
    vs.addDiagnostic(DiagnosticSeverity::Info, QStringLiteral("OK"), m_metricText);
    return vs;
}

bool SurfaceAutoQuadWrapTool::isReadyToPreview() const { return validate().valid; }

std::unique_ptr<QUndoCommand> SurfaceAutoQuadWrapTool::commit()
{
    if (!validate().valid) return nullptr;
    SubDCore::QuadRemeshOptions opts;
    opts.targetFaces = m_targetQuads;
    opts.creaseAngleDeg = m_creaseDeg;
    opts.alignToBoundaries = m_alignBoundaries;
    opts.pureQuad = true;
    opts.deterministic = true;
    opts.useSymmetryGuide = m_useSymmetryGuide && m_session->symmetrySpec.has_value();
    if (opts.useSymmetryGuide) {
        opts.symOrigin = m_session->symmetrySpec->origin;
        opts.symNormal = m_session->symmetrySpec->normal;
    }
    SubDCore::InstantMeshesAdapter adapter;
    const auto res = adapter.remesh(m_session->lastRoiResult.mesh, opts);
    if (!res.ok) {
        m_metricSeverity = DiagnosticSeverity::Error;
        m_metricText = QString::fromStdString(res.errorMessage);
        return nullptr;
    }
    const SubDCore::SubDCage before = m_session->activeCage;
    m_session->quadRemeshOptions = opts;
    if (!m_session->inSubDEditMode) {
        m_session->activeCage = res.cage;
        m_session->beginNewSession(m_session->activeSubDName);
    } else {
        m_session->pushLocalUndoSnapshot();
        m_session->activeCage = res.cage;
        m_session->checkCageSelfIntersection();
        m_session->notifyTopologyChanged();
    }
    m_metricText = QStringLiteral("%1 quads (100% Quad) · %2 creases · %3 ms")
        .arg(res.cage.faceCount()).arg(res.creaseEdgeCount).arg(res.remeshTimeMs, 0, 'f', 0);
    m_session->lastStatusSummary = m_metricText;
    return m_session->makeLocalCageUndoCommand(QStringLiteral("Auto-Quad Wrap"), before, res.cage);
}

void SurfaceAutoQuadWrapTool::onCancel() {}

} // namespace TubeCAD::App
