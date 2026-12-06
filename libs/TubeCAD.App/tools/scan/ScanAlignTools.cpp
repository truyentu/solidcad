// libs/TubeCAD.App/tools/scan/ScanAlignTools.cpp
// Interactive 3-2-1 Align & Symmetry Plane tools (ZERO VTK / ZERO QtWidgets).

#include "ScanPrepTools.h"

#include <TubeCAD/Scan/ScanAlignment.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace TubeCAD::App {

namespace {

QString nextUniquePlaneName(const Model::PartDocument* doc, const QString& baseName)
{
    if (!doc || !doc->referencePlaneByName(baseName)) return baseName;
    for (int idx = 2; idx < 1000; ++idx) {
        const QString candidate = QStringLiteral("%1_%2").arg(baseName).arg(idx);
        if (!doc->referencePlaneByName(candidate)) return candidate;
    }
    return baseName;
}

class AddSymmetryPlaneCommand : public QUndoCommand {
public:
    AddSymmetryPlaneCommand(std::weak_ptr<ScanSessionState> state, QString name, const Geometry::Plane& plane)
        : QUndoCommand(QStringLiteral("Add Symmetry Plane"))
        , m_state(std::move(state)), m_name(std::move(name)), m_plane(plane) {}

    void redo() override
    {
        auto s = m_state.lock();
        if (!s) return;
        if (s->partDocument) {
            m_planeId = (m_planeId <= 0)
                ? s->partDocument->addReferencePlane(m_name, m_plane)
                : s->partDocument->addReferencePlaneWithId(m_planeId, m_name, m_plane, true);
        }
        if (s->onReferencePlaneCreated) s->onReferencePlaneCreated(m_name, m_plane);
        else if (s->onReferencePlanesChanged) s->onReferencePlanesChanged();
    }

    void undo() override
    {
        auto s = m_state.lock();
        if (!s) return;
        if (s->partDocument && m_planeId > 0) s->partDocument->removeReferencePlane(m_planeId);
        if (s->onReferencePlanesChanged) s->onReferencePlanesChanged();
    }

private:
    std::weak_ptr<ScanSessionState> m_state;
    QString m_name;
    Geometry::Plane m_plane;
    int m_planeId = -1;
};

} // namespace

// === 4. Align321Tool (scan.align_321) ===

Align321Tool::Align321Tool(std::shared_ptr<ScanSessionState> state) : m_state(std::move(state)) {}

CommandDescriptor Align321Tool::descriptor() const
{
    return {QStringLiteral("scan.align_321"), QStringLiteral("3-2-1 Align"), WorkflowTab::ScanPrep,
            QStringLiteral("Align"), QStringLiteral("align_321"), QString(),
            QStringLiteral("Align scan to world XYZ via rigid 3-2-1 datum transform"), false};
}

PropertySchema Align321Tool::propertySchema() const
{
    PropertySchema schema;
    const QString tabSteps = QStringLiteral("3-2-1 Steps");
    const QString tabOrigin = QStringLiteral("Origin XYZ");
    schema.addField(PickSlotField{QStringLiteral("pick_origin"), QStringLiteral("3-2-1 Picks"),
        kScanMeshSelectionMask, 0, 3, false, tabSteps});
    schema.addField(SegmentedToggleField{QStringLiteral("primary"), QStringLiteral("Primary (+Z)"),
        {QStringLiteral("Z"), QStringLiteral("Y"), QStringLiteral("X"), QStringLiteral("Custom")}, m_primaryIndex, tabSteps});
    schema.addField(SegmentedToggleField{QStringLiteral("secondary"), QStringLiteral("Secondary (+X)"),
        {QStringLiteral("X"), QStringLiteral("Y"), QStringLiteral("Z"), QStringLiteral("Custom")}, m_secondaryIndex, tabSteps});
    schema.addField(CheckboxField{QStringLiteral("flipPrimary"), QStringLiteral("Flip Primary Normal"), m_flipPrimary, tabSteps});
    schema.addField(NumericExprField{QStringLiteral("ox"), QStringLiteral("Origin X"), QStringLiteral("mm"), -1e7, 1e7, 5.0, m_origin.x(), tabOrigin});
    schema.addField(NumericExprField{QStringLiteral("oy"), QStringLiteral("Origin Y"), QStringLiteral("mm"), -1e7, 1e7, 5.0, m_origin.y(), tabOrigin});
    schema.addField(NumericExprField{QStringLiteral("oz"), QStringLiteral("Origin Z"), QStringLiteral("mm"), -1e7, 1e7, 5.0, m_origin.z(), tabOrigin});
    schema.addField(CheckboxField{QStringLiteral("resetAlign"), QStringLiteral("Reset Alignment"), m_resetAlign, tabOrigin});
    schema.addField(LiveMetricBanner{QStringLiteral("metric"), QStringLiteral("Alignment"), liveMetricSeverity(), liveMetricText()});
    return schema;
}

void Align321Tool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    m_pickedCount = 0;
    m_hasRawP1 = m_hasRawP2 = m_hasRawP3 = false;
    if (m_state) m_state->clearDatumDraftPreview();
    if (m_ctx.setPromptText) m_ctx.setPromptText(QStringLiteral("3-2-1 Align: Pick 1=Plane (+Z), Pick 2=Axis (+X), Pick 3=Origin (0,0,0)"));
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void Align321Tool::onEntityPicked(const PickHit& hit)
{
    const Eigen::Vector3d worldPt(hit.worldX, hit.worldY, hit.worldZ);
    if (!worldPt.allFinite()) return;
    // F5: Always convert World -> RAW so repeated/already-aligned scans compute exact rigid 3-2-1 frame!
    const Eigen::Vector3d rawPt = (m_state && m_state->hasRawMesh()) ? m_state->transform.worldToRaw(worldPt) : worldPt;
    const double s = (m_state && m_state->transform.isValid()) ? m_state->transform.scale : 1.0;
    const Eigen::Vector3d scaledRawPt = rawPt * s;

    if (m_pickedCount == 0 || m_pickedCount >= 3) {
        // Step 1: Primary Plane (+Z) + default Origin = Pick 1
        m_pickedCount = 1;
        m_rawP1 = rawPt;
        m_hasRawP1 = true;
        m_hasRawP2 = false;
        m_hasRawP3 = false;
        m_origin = Eigen::Vector3d(roundScanCoord2(scaledRawPt.x()), roundScanCoord2(scaledRawPt.y()), roundScanCoord2(scaledRawPt.z()));
        m_originValid[0] = m_originValid[1] = m_originValid[2] = true;
        if (m_secondaryIndex == 3) m_secondaryIndex = 0;
        if (m_state && m_state->bvh && !m_state->bvh->empty()) {
            Scan::QueryFilter f;
            if (m_state->cropActive && m_state->cropBox.valid) f.cropBox = &m_state->cropBox;
            if (!m_state->hiddenTriangleFlags.empty()) f.hiddenFlags = &m_state->hiddenTriangleFlags;
            Scan::ClosestPointHit cp;
            if (m_state->bvh->closestPoint(rawPt, cp, std::numeric_limits<double>::infinity(), &f) &&
                cp.normal.squaredNorm() > 1e-12) {
                m_customPrimary = cp.normal.normalized();
                m_primaryIndex = 3; // Custom
            }
        }
        if (m_ctx.setPromptText) m_ctx.setPromptText(QStringLiteral("3-2-1 Align [1/3 Plane OK]: Click 2nd point for +X Secondary Axis (or OK now)"));
    } else if (m_pickedCount == 1) {
        // Step 2: Secondary Axis (+X) projected perpendicular to Primary Normal in RAW space
        m_pickedCount = 2;
        m_rawP2 = rawPt;
        m_hasRawP2 = true;
        Eigen::Vector3d n = resolvedPrimaryNormal();
        if (n.squaredNorm() > 1e-12) n.normalize();
        else n = Eigen::Vector3d::UnitZ();
        Eigen::Vector3d d = m_rawP2 - m_rawP1;
        d = d - d.dot(n) * n;
        if (d.norm() > 1e-4) {
            m_customSecondary = d.normalized();
            m_secondaryIndex = 3; // Custom
        }
        if (m_ctx.setPromptText) m_ctx.setPromptText(QStringLiteral("3-2-1 Align [2/3 Axis OK]: Click 3rd point for Origin (0,0,0) (or OK now)"));
    } else {
        // Step 3: Explicit Origin (0,0,0) in RAW scaled space
        m_pickedCount = 3;
        m_rawP3 = rawPt;
        m_hasRawP3 = true;
        m_origin = Eigen::Vector3d(roundScanCoord2(scaledRawPt.x()), roundScanCoord2(scaledRawPt.y()), roundScanCoord2(scaledRawPt.z()));
        m_originValid[0] = m_originValid[1] = m_originValid[2] = true;
        if (m_ctx.setPromptText) m_ctx.setPromptText(QStringLiteral("3-2-1 Align [3/3 Ready]: Press OK to apply rigid alignment"));
    }

    updateDraftPreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void Align321Tool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    if (key == QLatin1String("primary")) {
        if (const auto* idx = std::get_if<int>(&value)) m_primaryIndex = std::clamp(*idx, 0, 3);
        else if (const auto* s = std::get_if<QString>(&value)) {
            if (s->compare(QLatin1String("Y"), Qt::CaseInsensitive) == 0) m_primaryIndex = 1;
            else if (s->compare(QLatin1String("X"), Qt::CaseInsensitive) == 0) m_primaryIndex = 2;
            else if (s->compare(QLatin1String("Custom"), Qt::CaseInsensitive) == 0) m_primaryIndex = 3;
            else m_primaryIndex = 0;
        }
    } else if (key == QLatin1String("secondary")) {
        if (const auto* idx = std::get_if<int>(&value)) m_secondaryIndex = std::clamp(*idx, 0, 3);
        else if (const auto* s = std::get_if<QString>(&value)) {
            if (s->compare(QLatin1String("Y"), Qt::CaseInsensitive) == 0) m_secondaryIndex = 1;
            else if (s->compare(QLatin1String("Z"), Qt::CaseInsensitive) == 0) m_secondaryIndex = 2;
            else if (s->compare(QLatin1String("Custom"), Qt::CaseInsensitive) == 0) m_secondaryIndex = 3;
            else m_secondaryIndex = 0;
        }
    } else if (key == QLatin1String("ox")) m_origin.x() = parseScanNumericProperty(value, QStringLiteral("mm"), m_originValid[0]);
    else if (key == QLatin1String("oy")) m_origin.y() = parseScanNumericProperty(value, QStringLiteral("mm"), m_originValid[1]);
    else if (key == QLatin1String("oz")) m_origin.z() = parseScanNumericProperty(value, QStringLiteral("mm"), m_originValid[2]);
    else if (key == QLatin1String("nx")) { bool ok = false; double v = parseScanNumericProperty(value, QString(), ok); if (ok) m_customPrimary.x() = v; }
    else if (key == QLatin1String("ny")) { bool ok = false; double v = parseScanNumericProperty(value, QString(), ok); if (ok) m_customPrimary.y() = v; }
    else if (key == QLatin1String("nz")) { bool ok = false; double v = parseScanNumericProperty(value, QString(), ok); if (ok) m_customPrimary.z() = v; }
    else if (key == QLatin1String("flipPrimary")) { if (const auto* b = std::get_if<bool>(&value)) m_flipPrimary = *b; }
    else if (key == QLatin1String("resetAlign")) { if (const auto* b = std::get_if<bool>(&value)) m_resetAlign = *b; }
    updateDraftPreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

Eigen::Vector3d Align321Tool::resolvedPrimaryNormal() const
{
    if (m_primaryIndex == 1) return Eigen::Vector3d::UnitY();
    if (m_primaryIndex == 2) return Eigen::Vector3d::UnitX();
    return (m_primaryIndex == 3) ? m_customPrimary : Eigen::Vector3d::UnitZ();
}

Eigen::Vector3d Align321Tool::resolvedSecondaryAxis() const
{
    if (m_secondaryIndex == 1) return Eigen::Vector3d::UnitY();
    if (m_secondaryIndex == 2) return Eigen::Vector3d::UnitZ();
    return (m_secondaryIndex == 3) ? m_customSecondary : Eigen::Vector3d::UnitX();
}

QStringList Align321Tool::stepChipLabels() const
{
    QStringList chips;
    if (m_hasRawP1) chips.append(QStringLiteral("1. Plane \u2713"));
    if (m_hasRawP2) chips.append(QStringLiteral("2. Axis \u2713"));
    if (m_hasRawP3) chips.append(QStringLiteral("3. Origin \u2713"));
    return chips;
}

void Align321Tool::updateDraftPreview() const
{
    if (!m_state || !m_state->hasRawMesh()) return;
    if (!m_hasRawP1 && !m_hasRawP2 && !m_hasRawP3) {
        m_state->clearDatumDraftPreview();
        return;
    }
    DatumDraftPreview prev;
    const auto& xf = m_state->transform;
    const double s = (xf.isValid() && xf.scale > 1e-12) ? xf.scale : 1.0;
    const Eigen::Vector3d originWorld = xf.rawToWorld(m_origin / s);

    if (m_hasRawP1) prev.points.push_back({QStringLiteral("1. Plane"), xf.rawToWorld(m_rawP1), false});
    if (m_hasRawP2) prev.points.push_back({QStringLiteral("2. Axis"), xf.rawToWorld(m_rawP2), false});
    if (m_hasRawP3) prev.points.push_back({QStringLiteral("3. Origin"), xf.rawToWorld(m_rawP3), true});

    double axisLen = 60.0;
    const auto wb = transformBoundsToWorld(m_state->rawMesh->bounds(), xf);
    if (wb.valid) {
        const double diag = std::hypot(std::hypot(double(wb.extentX()), double(wb.extentY())), double(wb.extentZ()));
        axisLen = std::clamp(diag * 0.18, 35.0, 220.0);
    }

    Eigen::Vector3d zRaw = resolvedPrimaryNormal();
    if (zRaw.squaredNorm() > 1e-12) zRaw.normalize();
    else zRaw = Eigen::Vector3d::UnitZ();
    if (m_flipPrimary) zRaw = -zRaw;
    Eigen::Vector3d zWorld = xf.rawNormalToWorld(zRaw);
    if (zWorld.squaredNorm() > 1e-12) zWorld.normalize();

    Eigen::Vector3d xRaw = resolvedSecondaryAxis();
    xRaw = xRaw - xRaw.dot(zRaw) * zRaw;
    if (xRaw.squaredNorm() > 1e-12) {
        xRaw.normalize();
        Eigen::Vector3d xWorld = xf.rawNormalToWorld(xRaw);
        if (xWorld.squaredNorm() > 1e-12) {
            xWorld.normalize();
            prev.segments.push_back({originWorld, originWorld + axisLen * xWorld, QStringLiteral("+X"), false});
        }
    }
    prev.segments.push_back({originWorld, originWorld + axisLen * zWorld, QStringLiteral("+Z"), false});
    m_state->setDatumDraftPreview(std::move(prev));
}

ValidationSummary Align321Tool::validate() const
{
    if (!m_state || !m_state->hasRawMesh()) {
        return ValidationSummary::error(QStringLiteral("NO_SCAN"), QStringLiteral("Import an STL scan before running 3-2-1 Align."));
    }
    if (m_resetAlign) return ValidationSummary::ok();
    if (!m_originValid[0] || !m_originValid[1] || !m_originValid[2] || !m_origin.allFinite()) {
        return ValidationSummary::error(QStringLiteral("INVALID_ORIGIN"), QStringLiteral("Origin XYZ coordinates must be finite."));
    }
    const auto res = Scan::computeAlign321(resolvedPrimaryNormal(), resolvedSecondaryAxis(), m_origin, m_flipPrimary, false);
    return res.ok ? ValidationSummary::ok()
                  : ValidationSummary::error(QString::fromStdString(res.errorCode), QString::fromStdString(res.errorMessage));
}

bool Align321Tool::isReadyToPreview() const { const auto s = validate(); return s.valid && !s.hasErrors(); }

std::unique_ptr<QUndoCommand> Align321Tool::commit()
{
    const auto s = validate();
    if (!s.valid || s.hasErrors() || !m_state || !m_state->hasRawMesh()) return nullptr;
    m_state->clearDatumDraftPreview();
    Scan::ScanTransform nextXf = m_state->transform;
    if (m_resetAlign) {
        nextXf.alignmentMatrix = Eigen::Matrix4d::Identity();
    } else {
        const auto res = Scan::computeAlign321(resolvedPrimaryNormal(), resolvedSecondaryAxis(), m_origin, m_flipPrimary, false);
        if (!res.ok) return nullptr;
        nextXf.alignmentMatrix = res.alignmentMatrix;
    }
    return std::make_unique<UpdateScanTransformCommand>(
        m_state, m_state->rawMesh, m_state->transform, nextXf, QStringLiteral("3-2-1 Scan Alignment"));
}

void Align321Tool::onCancel()
{
    m_pickedCount = 0;
    m_hasRawP1 = m_hasRawP2 = m_hasRawP3 = false;
    if (m_state) m_state->clearDatumDraftPreview();
}

std::vector<std::pair<QString, PropertyValue>> Align321Tool::syncedCardProperties() const
{
    return {
        {QStringLiteral("ox"), m_origin.x()},
        {QStringLiteral("oy"), m_origin.y()},
        {QStringLiteral("oz"), m_origin.z()},
        {QStringLiteral("primary"), m_primaryIndex},
        {QStringLiteral("secondary"), m_secondaryIndex}
    };
}

QString Align321Tool::liveMetricText() const
{
    if (!m_state || !m_state->hasRawMesh()) return QStringLiteral("No scan loaded");
    if (m_resetAlign) return QStringLiteral("Reset alignment matrix to Identity");
    const auto res = Scan::computeAlign321(resolvedPrimaryNormal(), resolvedSecondaryAxis(), m_origin, m_flipPrimary, false);
    if (!res.ok) return QStringLiteral("[%1] %2").arg(QString::fromStdString(res.errorCode), QString::fromStdString(res.errorMessage));
    return QStringLiteral("Rigid OK (det=%1) | Origin=(%2, %3, %4)")
        .arg(res.alignmentMatrix.block<3, 3>(0, 0).determinant(), 0, 'f', 2)
        .arg(m_origin.x(), 0, 'f', 1).arg(m_origin.y(), 0, 'f', 1).arg(m_origin.z(), 0, 'f', 1);
}

DiagnosticSeverity Align321Tool::liveMetricSeverity() const
{
    const auto s = validate();
    return (!s.valid || s.hasErrors()) ? DiagnosticSeverity::Error : DiagnosticSeverity::Info;
}

// === 5. SymmetryPlaneTool (scan.symmetry_plane) ===

SymmetryPlaneTool::SymmetryPlaneTool(std::shared_ptr<ScanSessionState> state)
    : m_state(std::move(state))
{
    seedOffsetFromWorldBounds();
}

void SymmetryPlaneTool::seedOffsetFromWorldBounds()
{
    if (!m_state || !m_state->hasRawMesh()) return;
    const Scan::BoundingBox3f wb = transformBoundsToWorld(m_state->rawMesh->bounds(), m_state->transform);
    if (wb.valid) {
        m_offsetX = roundScanCoord2(0.5 * (double(wb.min[0]) + double(wb.max[0])));
        m_offsetXValid = true;
    }
}

CommandDescriptor SymmetryPlaneTool::descriptor() const
{
    return {QStringLiteral("scan.symmetry_plane"), QStringLiteral("Symmetry Plane"), WorkflowTab::ScanPrep,
            QStringLiteral("Align"), QStringLiteral("fit_plane"), QString(),
            QStringLiteral("Fit bilateral symmetry plane using Symmetric ICP"), false};
}

PropertySchema SymmetryPlaneTool::propertySchema() const
{
    PropertySchema schema;
    schema.addField(PickSlotField{QStringLiteral("pair"), QStringLiteral("Left / Right Points"), kScanMeshSelectionMask, 0, 2, false});
    schema.addField(NumericExprField{QStringLiteral("offsetX"), QStringLiteral("Initial Plane X"), QStringLiteral("mm"), -1e7, 1e7, 5.0, m_offsetX});
    schema.addField(CheckboxField{QStringLiteral("useIcp"), QStringLiteral("Refine with Symmetric ICP (5 iters)"), m_useIcp});
    schema.addField(LiveMetricBanner{QStringLiteral("metric"), QStringLiteral("Symmetry"), liveMetricSeverity(), liveMetricText()});
    return schema;
}

void SymmetryPlaneTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    m_pickedCount = 0;
    seedOffsetFromWorldBounds();
    if (m_ctx.setPromptText) m_ctx.setPromptText(QStringLiteral("Symmetry Plane: pick Left/Right points on scan or adjust Initial Plane X"));
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SymmetryPlaneTool::onEntityPicked(const PickHit& hit)
{
    const Eigen::Vector3d worldPt(hit.worldX, hit.worldY, hit.worldZ);
    if (m_pickedCount == 0 || m_pickedCount >= 2) { m_leftWorld = worldPt; m_pickedCount = 1; }
    else { m_rightWorld = worldPt; m_pickedCount = 2; m_offsetX = roundScanCoord2(0.5 * (m_leftWorld.x() + m_rightWorld.x())); m_offsetXValid = true; }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void SymmetryPlaneTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    if (key == QLatin1String("offsetX") || key == QLatin1String("offset_x")) {
        m_offsetX = parseScanNumericProperty(value, QStringLiteral("mm"), m_offsetXValid);
        m_pickedCount = 0;
    } else if (key == QLatin1String("useIcp")) {
        if (const auto* b = std::get_if<bool>(&value)) m_useIcp = *b;
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

std::vector<std::pair<QString, PropertyValue>> SymmetryPlaneTool::syncedCardProperties() const
{
    return {{QStringLiteral("offsetX"), m_offsetX}};
}

void SymmetryPlaneTool::resolveSeedPoints(Eigen::Vector3d& outLeftRaw, Eigen::Vector3d& outRightRaw) const
{
    Eigen::Vector3d leftWorld = m_leftWorld;
    Eigen::Vector3d rightWorld = m_rightWorld;
    if (m_pickedCount < 2) {
        double my = 0.0, mz = 0.0, hw = 50.0;
        if (m_state && m_state->hasRawMesh()) {
            const Scan::BoundingBox3f wb = transformBoundsToWorld(m_state->rawMesh->bounds(), m_state->transform);
            if (wb.valid) {
                my = 0.5 * (double(wb.min[1]) + double(wb.max[1]));
                mz = 0.5 * (double(wb.min[2]) + double(wb.max[2]));
                hw = std::max(10.0, 0.25 * double(wb.extentX()));
            }
        }
        leftWorld = {m_offsetX - hw, my, mz};
        rightWorld = {m_offsetX + hw, my, mz};
    }
    if (m_state && m_state->hasRawMesh()) {
        outLeftRaw = m_state->transform.worldToRaw(leftWorld);
        outRightRaw = m_state->transform.worldToRaw(rightWorld);
    } else {
        outLeftRaw = leftWorld;
        outRightRaw = rightWorld;
    }
}

ValidationSummary SymmetryPlaneTool::validate() const
{
    if (!m_state || !m_state->hasRawMesh()) {
        return ValidationSummary::error(QStringLiteral("NO_SCAN"), QStringLiteral("Import an STL scan before fitting a Symmetry Plane."));
    }
    if (m_pickedCount == 1) return ValidationSummary::error(QStringLiteral("NEED_RIGHT_POINT"), QStringLiteral("Pick the opposite (Right) point on the scan mesh."));
    if (!m_offsetXValid || !std::isfinite(m_offsetX)) return ValidationSummary::error(QStringLiteral("INVALID_OFFSET"), QStringLiteral("Initial Plane X must be finite."));
    Eigen::Vector3d pL, pR;
    resolveSeedPoints(pL, pR);
    return ((pR - pL).norm() > 1e-6)
        ? ValidationSummary::ok()
        : ValidationSummary::error(QStringLiteral("COINCIDENT_SEEDS"), QStringLiteral("Left and right seed points must be distinct."));
}

bool SymmetryPlaneTool::isReadyToPreview() const { const auto s = validate(); return s.valid && !s.hasErrors(); }

std::unique_ptr<QUndoCommand> SymmetryPlaneTool::commit()
{
    const auto s = validate();
    if (!s.valid || s.hasErrors() || !m_state || !m_state->hasRawMesh()) return nullptr;
    Eigen::Vector3d pL, pR;
    resolveSeedPoints(pL, pR);
    const Scan::BoundingBox3f* cropPtr = (m_state->cropActive && m_state->cropBox.valid) ? &m_state->cropBox : nullptr;
    const auto res = Scan::computeSymmetryPlane(pL, pR, m_state->rawMesh.get(), m_state->bvh.get(), cropPtr, m_useIcp ? 5 : 0);
    if (!res.ok) {
        if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(ValidationSummary::error(QStringLiteral("SYMMETRY_ERROR"), QString::fromStdString(res.errorMessage)));
        return nullptr;
    }
    const Eigen::Vector3d wO = m_state->transform.rawToWorld(res.origin);
    Eigen::Vector3d wN = m_state->transform.rawNormalToWorld(res.normal);
    if (wN.squaredNorm() <= 1e-12) wN = res.normal.normalized();
    const Geometry::Plane worldPlane(Geometry::Point3(wO.x(), wO.y(), wO.z()), Geometry::Vector3(wN.x(), wN.y(), wN.z()));
    const QString planeName = nextUniquePlaneName(m_state->partDocument.data(), QStringLiteral("SymmetryPlane"));
    return std::make_unique<AddSymmetryPlaneCommand>(m_state, planeName, worldPlane);
}

void SymmetryPlaneTool::onCancel() { m_pickedCount = 0; }

QString SymmetryPlaneTool::liveMetricText() const
{
    if (!m_state || !m_state->hasRawMesh()) return QStringLiteral("No scan loaded");
    if (m_pickedCount == 1) return QStringLiteral("1/2 points picked — pick opposite side");
    const bool bvhReady = (m_state->bvh != nullptr && !m_state->bvh->empty());
    return QStringLiteral("%1 | %2")
        .arg(m_pickedCount == 2 ? QStringLiteral("Picked pair") : QStringLiteral("X=%1 mm").arg(m_offsetX, 0, 'f', 1))
        .arg((m_useIcp && bvhReady) ? QStringLiteral("Symmetric ICP (5 iters)") : QStringLiteral("Midplane seed"));
}

DiagnosticSeverity SymmetryPlaneTool::liveMetricSeverity() const
{
    const auto s = validate();
    return (!s.valid || s.hasErrors()) ? DiagnosticSeverity::Warning : DiagnosticSeverity::Info;
}

} // namespace TubeCAD::App
