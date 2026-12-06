// libs/TubeCAD.App/tools/scan/ScanDatumPointLineTools.cpp
// Layer-3 3D Reference Point (6 modes) & Reference Axis (5 modes) interactive tools (ZERO VTK / ZERO QtWidgets).

#include "ScanDatumPointLineTools.h"

#include <TubeCAD/Model/Documents/PartDocument.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace TubeCAD::App {

namespace {

int gDatumPointCounter = 1;
int gDatumLineCounter = 1;

class AddDatumPointCommand : public QUndoCommand {
public:
    AddDatumPointCommand(std::weak_ptr<ScanSessionState> state, QString name, const Eigen::Vector3d& posWorld)
        : QUndoCommand(QStringLiteral("Add %1").arg(name))
        , m_state(std::move(state)), m_name(std::move(name)), m_posWorld(posWorld) {}

    void redo() override
    {
        auto s = m_state.lock();
        if (!s || !s->onDatumPointAdded) return;
        m_pointId = s->onDatumPointAdded(m_name, m_posWorld);
    }

    void undo() override
    {
        auto s = m_state.lock();
        if (!s || !s->onDatumPointRemoved || m_pointId < 0) return;
        s->onDatumPointRemoved(m_pointId);
        m_pointId = -1;
    }

private:
    std::weak_ptr<ScanSessionState> m_state;
    QString m_name;
    Eigen::Vector3d m_posWorld;
    int m_pointId = -1;
};

} // namespace

std::unique_ptr<QUndoCommand> makeAddDatumPointCommand(
    std::weak_ptr<ScanSessionState> state, QString name, const Eigen::Vector3d& posWorld)
{
    return std::make_unique<AddDatumPointCommand>(std::move(state), std::move(name), posWorld);
}

// === DatumPointTool (datum.point) ===

DatumPointTool::DatumPointTool(std::shared_ptr<ScanSessionState> state)
    : ScanDatumToolBase(std::move(state)) {}

CommandDescriptor DatumPointTool::descriptor() const
{
    return {QStringLiteral("datum.point"), QStringLiteral("Reference Point"), WorkflowTab::DatumSTL,
            QStringLiteral("Construct"), QStringLiteral("measure"), QString(),
            QStringLiteral("Reference Point: Surface/XYZ, Midpoint, Arc Center, Center of Face, Intersection, Along Curve %"), false};
}

PropertySchema DatumPointTool::propertySchema() const
{
    PropertySchema schema;
    schema.addField(PickSlotField{QStringLiteral("pick_pt"), QStringLiteral("Pick B-Rep / Datum / STL"), kScanMeshSelectionMask, 0, 3, false});
    schema.addField(SegmentedToggleField{QStringLiteral("mode"), QStringLiteral("Method"),
        {QStringLiteral("Surface / XYZ"), QStringLiteral("Midpoint"), QStringLiteral("Arc Center"),
         QStringLiteral("Face Center"), QStringLiteral("Intersection"), QStringLiteral("Along Curve %")}, m_modeIndex});
    schema.addField(SliderField{QStringLiteral("alongPercent"), QStringLiteral("Along %"), 0.0, 100.0, m_alongPercent});
    schema.addField(NumericExprField{QStringLiteral("x_mm"), QStringLiteral("X"), QStringLiteral("mm"), -10000.0, 10000.0, 1.0, m_xMm});
    schema.addField(NumericExprField{QStringLiteral("y_mm"), QStringLiteral("Y"), QStringLiteral("mm"), -10000.0, 10000.0, 1.0, m_yMm});
    schema.addField(NumericExprField{QStringLiteral("z_mm"), QStringLiteral("Z"), QStringLiteral("mm"), -10000.0, 10000.0, 1.0, m_zMm});
    schema.addField(LiveMetricBanner{QStringLiteral("point_status"), QStringLiteral("Reference Point"), liveMetricSeverity(), liveMetricText()});
    return schema;
}

void DatumPointTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    onCancel();
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(QStringLiteral("Reference Point: pick B-Rep Face/Arc/Edge/Vertex or enter XYZ, then click OK"));
    }
    syncDraftPreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void DatumPointTool::addTypedReference(const Model::DatumRefInput& ref)
{
    if (!ref.isValid()) return;
    if (m_modeIndex == 0 || m_modeIndex == 2 || m_modeIndex == 3 || m_modeIndex == 5) {
        m_typedRefs = {ref};
    } else {
        if (m_typedRefs.size() >= 3ULL) m_typedRefs.clear();
        m_typedRefs.push_back(ref);
    }
    m_hasManualEdit = false;
    Eigen::Vector3d pos; QString code, msg;
    if (computePoint(pos, code, msg)) {
        m_xMm = roundScanCoord2(pos.x()); m_yMm = roundScanCoord2(pos.y()); m_zMm = roundScanCoord2(pos.z());
        m_xValid = m_yValid = m_zValid = true;
        m_syncCoords = true;
    }
    syncDraftPreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void DatumPointTool::onEntityPicked(const PickHit& hit)
{
    const Eigen::Vector3d pt(hit.worldX, hit.worldY, hit.worldZ);
    if (!pt.allFinite()) return;
    m_hasManualEdit = false;
    if (m_modeIndex == 0) m_pickedWorldPts = {pt};
    else if (m_modeIndex == 1) {
        if (m_pickedWorldPts.size() >= 2ULL) m_pickedWorldPts.clear();
        m_pickedWorldPts.push_back(pt);
    } else {
        Model::DatumRefInput ref;
        ref.kind = Model::DatumRefKind::Point;
        ref.point1 = pt;
        ref.label = hit.label;
        addTypedReference(ref);
        return;
    }

    Eigen::Vector3d pos; QString code, msg;
    if (computePoint(pos, code, msg)) {
        m_xMm = roundScanCoord2(pos.x()); m_yMm = roundScanCoord2(pos.y()); m_zMm = roundScanCoord2(pos.z());
        m_xValid = m_yValid = m_zValid = true; m_syncCoords = true;
    } else if (!m_pickedWorldPts.empty()) {
        m_xMm = roundScanCoord2(m_pickedWorldPts.back().x());
        m_yMm = roundScanCoord2(m_pickedWorldPts.back().y());
        m_zMm = roundScanCoord2(m_pickedWorldPts.back().z());
        m_xValid = m_yValid = m_zValid = true; m_syncCoords = true;
    }
    syncDraftPreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void DatumPointTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    m_syncCoords = false;
    if (key == QLatin1String("mode")) {
        if (const auto* i = std::get_if<int>(&value)) m_modeIndex = std::clamp(*i, 0, 5);
        m_pickedWorldPts.clear();
        m_typedRefs.clear();
    } else if (key == QLatin1String("alongPercent")) {
        if (const auto* d = std::get_if<double>(&value)) m_alongPercent = std::clamp(*d, 0.0, 100.0);
        Eigen::Vector3d pos; QString c, m;
        if (computePoint(pos, c, m)) {
            m_xMm = roundScanCoord2(pos.x()); m_yMm = roundScanCoord2(pos.y()); m_zMm = roundScanCoord2(pos.z());
            m_syncCoords = true;
        }
    } else if (key == QLatin1String("x_mm")) { m_xMm = parseScanNumericProperty(value, QStringLiteral("mm"), m_xValid); m_hasManualEdit = true; }
    else if (key == QLatin1String("y_mm")) { m_yMm = parseScanNumericProperty(value, QStringLiteral("mm"), m_yValid); m_hasManualEdit = true; }
    else if (key == QLatin1String("z_mm")) { m_zMm = parseScanNumericProperty(value, QStringLiteral("mm"), m_zValid); m_hasManualEdit = true; }
    syncDraftPreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

bool DatumPointTool::computePoint(Eigen::Vector3d& outPos, QString& errCode, QString& errMsg) const
{
    if (!m_xValid || !m_yValid || !m_zValid ||
        !std::isfinite(m_xMm) || !std::isfinite(m_yMm) || !std::isfinite(m_zMm)) {
        errCode = QStringLiteral("INVALID_COORD");
        errMsg = QStringLiteral("Point coordinates X, Y, Z must be finite numbers.");
        return false;
    }
    if (m_modeIndex >= 2) {
        const auto solved = Model::ReferenceDatumSolver::solvePoint(
            static_cast<Model::RefPointMode>(m_modeIndex), m_typedRefs,
            {m_xMm, m_yMm, m_zMm}, m_alongPercent / 100.0,
            m_state ? m_state->partDocument.data() : nullptr);
        if (!solved.ok) { errCode = QStringLiteral("POINT_SOLVE_FAILED"); errMsg = solved.errorMessage; return false; }
        outPos = solved.pointWorld;
        return true;
    }
    if (m_modeIndex == 1) {
        if (m_pickedWorldPts.size() < 2ULL) {
            errCode = QStringLiteral("NEED_TWO_POINTS");
            errMsg = QStringLiteral("Midpoint mode: click %1 more point(s).").arg(2ULL - m_pickedWorldPts.size());
            return false;
        }
        outPos = 0.5 * (m_pickedWorldPts[0] + m_pickedWorldPts[1]);
        return true;
    }
    if (!m_hasManualEdit && m_pickedWorldPts.empty() && m_typedRefs.empty()) {
        errCode = QStringLiteral("NEED_POINT");
        errMsg = QStringLiteral("Click a point on B-Rep/STL or type X, Y, Z coordinates.");
        return false;
    }
    if (!m_hasManualEdit && !m_pickedWorldPts.empty()) outPos = m_pickedWorldPts.back();
    else if (!m_hasManualEdit && !m_typedRefs.empty()) outPos = m_typedRefs.back().point1;
    else outPos = {m_xMm, m_yMm, m_zMm};
    return true;
}

ValidationSummary DatumPointTool::validate() const
{
    Eigen::Vector3d pos; QString code, msg;
    return computePoint(pos, code, msg) ? ValidationSummary::ok() : ValidationSummary::error(code, msg);
}

std::unique_ptr<QUndoCommand> DatumPointTool::commit()
{
    Eigen::Vector3d pos; QString code, msg;
    if (!computePoint(pos, code, msg) || !m_state) return nullptr;
    m_state->clearDatumDraftPreview();
    const QString name = QStringLiteral("Datum Point %1").arg(gDatumPointCounter++);
    return makeAddDatumPointCommand(m_state, name, pos);
}

void DatumPointTool::onCancel()
{
    m_pickedWorldPts.clear();
    m_typedRefs.clear();
    m_hasManualEdit = false; m_syncCoords = false;
    m_xValid = m_yValid = m_zValid = true;
    if (m_state) m_state->clearDatumDraftPreview();
}

void DatumPointTool::syncDraftPreview() const
{
    if (!m_state) return;
    DatumDraftPreview preview;
    if (m_modeIndex == 1) {
        for (size_t i = 0; i < m_pickedWorldPts.size(); ++i) {
            preview.points.push_back({QStringLiteral("P%1").arg(i + 1ULL), m_pickedWorldPts[i], false});
        }
        if (m_pickedWorldPts.size() >= 2ULL) {
            preview.segments.push_back({m_pickedWorldPts[0], m_pickedWorldPts[1], QStringLiteral("Span"), true});
        }
    }
    Eigen::Vector3d pos; QString code, msg;
    if (computePoint(pos, code, msg)) {
        preview.points.push_back({QStringLiteral("Preview Point"), pos, true});
    }
    m_state->setDatumDraftPreview(std::move(preview));
}

QString DatumPointTool::liveMetricText() const
{
    Eigen::Vector3d pos; QString code, msg;
    if (!computePoint(pos, code, msg)) return msg;
    return QStringLiteral("P = (%1, %2, %3) mm").arg(pos.x(), 0, 'f', 2).arg(pos.y(), 0, 'f', 2).arg(pos.z(), 0, 'f', 2);
}

DiagnosticSeverity DatumPointTool::liveMetricSeverity() const
{
    Eigen::Vector3d pos; QString code, msg;
    return computePoint(pos, code, msg) ? DiagnosticSeverity::Info : DiagnosticSeverity::Error;
}

std::vector<std::pair<QString, PropertyValue>> DatumPointTool::syncedCardProperties() const
{
    if (!m_syncCoords) return {};
    return {{QStringLiteral("x_mm"), m_xMm}, {QStringLiteral("y_mm"), m_yMm}, {QStringLiteral("z_mm"), m_zMm}};
}

// === DatumLineTool (datum.line_2pt — 5-Mode Reference Axis) ===

DatumLineTool::DatumLineTool(std::shared_ptr<ScanSessionState> state)
    : ScanDatumToolBase(std::move(state)) {}

CommandDescriptor DatumLineTool::descriptor() const
{
    return {QStringLiteral("datum.line_2pt"), QStringLiteral("Reference Axis"), WorkflowTab::DatumSTL,
            QStringLiteral("Construct"), QStringLiteral("fit_cylinder"), QString(),
            QStringLiteral("Reference Axis: 2 Points, Cylindrical/Conical Face, Two Planes, Linear Edge, Point & Face"), false};
}

PropertySchema DatumLineTool::propertySchema() const
{
    PropertySchema schema;
    schema.addField(PickSlotField{QStringLiteral("pick_pts"), QStringLiteral("Pick B-Rep / Datum Refs"), kScanMeshSelectionMask, 0, 2, false});
    schema.addField(SegmentedToggleField{QStringLiteral("mode"), QStringLiteral("Axis Mode"),
        {QStringLiteral("2 Points"), QStringLiteral("Cyl / Cone"), QStringLiteral("Two Planes"),
         QStringLiteral("Linear Edge"), QStringLiteral("Point & Face")}, m_modeIndex});
    schema.addField(NumericExprField{QStringLiteral("p1x"), QStringLiteral("P1 X"), QStringLiteral("mm"), -10000.0, 10000.0, 1.0, m_p1x});
    schema.addField(NumericExprField{QStringLiteral("p1y"), QStringLiteral("P1 Y"), QStringLiteral("mm"), -10000.0, 10000.0, 1.0, m_p1y});
    schema.addField(NumericExprField{QStringLiteral("p1z"), QStringLiteral("P1 Z"), QStringLiteral("mm"), -10000.0, 10000.0, 1.0, m_p1z});
    schema.addField(NumericExprField{QStringLiteral("p2x"), QStringLiteral("P2 X"), QStringLiteral("mm"), -10000.0, 10000.0, 1.0, m_p2x});
    schema.addField(NumericExprField{QStringLiteral("p2y"), QStringLiteral("P2 Y"), QStringLiteral("mm"), -10000.0, 10000.0, 1.0, m_p2y});
    schema.addField(NumericExprField{QStringLiteral("p2z"), QStringLiteral("P2 Z"), QStringLiteral("mm"), -10000.0, 10000.0, 1.0, m_p2z});
    schema.addField(LiveMetricBanner{QStringLiteral("line_status"), QStringLiteral("Reference Axis"), liveMetricSeverity(), liveMetricText()});
    return schema;
}

void DatumLineTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    onCancel();
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(QStringLiteral("Reference Axis: click Cyl/Cone face, 2 Planes, Linear Edge, 2 Points, or Point & Face"));
    }
    syncDraftPreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void DatumLineTool::addTypedReference(const Model::DatumRefInput& ref)
{
    if (!ref.isValid()) return;
    if (m_modeIndex == 0 && (ref.kind == Model::DatumRefKind::CylindricalFace || ref.kind == Model::DatumRefKind::ConicalFace)) {
        m_modeIndex = 1;
    } else if (m_modeIndex == 0 && ref.kind == Model::DatumRefKind::LinearEdge) {
        m_modeIndex = 3;
    }
    if (m_modeIndex == 1 || m_modeIndex == 3) {
        m_typedRefs = {ref};
    } else {
        if (m_typedRefs.size() >= 2ULL) m_typedRefs.clear();
        m_typedRefs.push_back(ref);
    }
    m_hasManualEdit = false;
    Eigen::Vector3d p1, p2; QString code, msg;
    if (computeSegment(p1, p2, code, msg)) {
        m_p1x = roundScanCoord2(p1.x()); m_p1y = roundScanCoord2(p1.y()); m_p1z = roundScanCoord2(p1.z());
        m_p2x = roundScanCoord2(p2.x()); m_p2y = roundScanCoord2(p2.y()); m_p2z = roundScanCoord2(p2.z());
        m_syncCoords = true;
    }
    syncDraftPreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void DatumLineTool::onEntityPicked(const PickHit& hit)
{
    const Eigen::Vector3d pt(hit.worldX, hit.worldY, hit.worldZ);
    if (!pt.allFinite()) return;
    if (m_modeIndex != 0) {
        Model::DatumRefInput ref;
        ref.kind = Model::DatumRefKind::Point;
        ref.point1 = pt;
        ref.label = hit.label;
        addTypedReference(ref);
        return;
    }
    if (m_pickedWorldPts.size() >= 2ULL) m_pickedWorldPts.clear();
    m_pickedWorldPts.push_back(pt);
    m_hasManualEdit = false;
    if (m_pickedWorldPts.size() == 1ULL) {
        m_p1x = roundScanCoord2(pt.x()); m_p1y = roundScanCoord2(pt.y()); m_p1z = roundScanCoord2(pt.z());
        m_p1xValid = m_p1yValid = m_p1zValid = true;
    } else {
        m_p2x = roundScanCoord2(pt.x()); m_p2y = roundScanCoord2(pt.y()); m_p2z = roundScanCoord2(pt.z());
        m_p2xValid = m_p2yValid = m_p2zValid = true;
    }
    m_syncCoords = true;
    syncDraftPreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void DatumLineTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    m_syncCoords = false;
    if (key == QLatin1String("mode")) {
        if (const auto* i = std::get_if<int>(&value)) m_modeIndex = std::clamp(*i, 0, 4);
        m_pickedWorldPts.clear(); m_typedRefs.clear();
    } else if (key == QLatin1String("p1x")) { m_p1x = parseScanNumericProperty(value, QStringLiteral("mm"), m_p1xValid); m_hasManualEdit = true; }
    else if (key == QLatin1String("p1y")) { m_p1y = parseScanNumericProperty(value, QStringLiteral("mm"), m_p1yValid); m_hasManualEdit = true; }
    else if (key == QLatin1String("p1z")) { m_p1z = parseScanNumericProperty(value, QStringLiteral("mm"), m_p1zValid); m_hasManualEdit = true; }
    else if (key == QLatin1String("p2x")) { m_p2x = parseScanNumericProperty(value, QStringLiteral("mm"), m_p2xValid); m_hasManualEdit = true; }
    else if (key == QLatin1String("p2y")) { m_p2y = parseScanNumericProperty(value, QStringLiteral("mm"), m_p2yValid); m_hasManualEdit = true; }
    else if (key == QLatin1String("p2z")) { m_p2z = parseScanNumericProperty(value, QStringLiteral("mm"), m_p2zValid); m_hasManualEdit = true; }
    syncDraftPreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

bool DatumLineTool::computeSegment(Eigen::Vector3d& p1, Eigen::Vector3d& p2, QString& errCode, QString& errMsg) const
{
    if (m_modeIndex >= 1) {
        const auto solved = Model::ReferenceDatumSolver::solveAxis(
            static_cast<Model::RefAxisMode>(m_modeIndex), m_typedRefs,
            m_state ? m_state->partDocument.data() : nullptr);
        if (!solved.ok) { errCode = QStringLiteral("AXIS_SOLVE_FAILED"); errMsg = solved.errorMessage; return false; }
        const double half = 0.5 * std::max(40.0, solved.spanLengthMm);
        p1 = solved.origin - solved.unitDir * half;
        p2 = solved.origin + solved.unitDir * half;
        return true;
    }

    if (!m_p1xValid || !m_p1yValid || !m_p1zValid || !m_p2xValid || !m_p2yValid || !m_p2zValid ||
        !std::isfinite(m_p1x) || !std::isfinite(m_p1y) || !std::isfinite(m_p1z) ||
        !std::isfinite(m_p2x) || !std::isfinite(m_p2y) || !std::isfinite(m_p2z)) {
        errCode = QStringLiteral("INVALID_COORD");
        errMsg = QStringLiteral("Endpoint coordinates must be finite numbers.");
        return false;
    }
    if (!m_hasManualEdit && m_pickedWorldPts.size() < 2ULL) {
        errCode = QStringLiteral("NEED_TWO_POINTS");
        errMsg = m_pickedWorldPts.empty()
            ? QStringLiteral("Click 2 points (or enter P1 & P2).")
            : QStringLiteral("P1 picked — click a 2nd point.");
        return false;
    }
    p1 = (m_hasManualEdit || m_pickedWorldPts.size() < 2ULL) ? Eigen::Vector3d(m_p1x, m_p1y, m_p1z) : m_pickedWorldPts[0];
    p2 = (m_hasManualEdit || m_pickedWorldPts.size() < 2ULL) ? Eigen::Vector3d(m_p2x, m_p2y, m_p2z) : m_pickedWorldPts[1];
    if ((p2 - p1).norm() < 0.5) {
        errCode = QStringLiteral("DEGENERATE_LINE");
        errMsg = QStringLiteral("P1 and P2 must be at least 0.5 mm apart.");
        return false;
    }
    return true;
}

ValidationSummary DatumLineTool::validate() const
{
    Eigen::Vector3d p1, p2; QString code, msg;
    return computeSegment(p1, p2, code, msg) ? ValidationSummary::ok() : ValidationSummary::error(code, msg);
}

std::unique_ptr<QUndoCommand> DatumLineTool::commit()
{
    Eigen::Vector3d p1, p2; QString code, msg;
    if (!computeSegment(p1, p2, code, msg) || !m_state) return nullptr;
    m_state->clearDatumDraftPreview();
    const Eigen::Vector3d delta = p2 - p1;
    const double len = delta.norm();
    const Eigen::Vector3d mid = 0.5 * (p1 + p2);
    const QString name = QStringLiteral("Datum Axis %1 (%2 mm)").arg(gDatumLineCounter++).arg(len, 0, 'f', 1);
    return makeAddDatumAxisCommand(m_state, name, mid, delta / len, len * 0.5, QStringLiteral("line"));
}

void DatumLineTool::onCancel()
{
    m_pickedWorldPts.clear(); m_typedRefs.clear();
    m_hasManualEdit = false; m_syncCoords = false;
    m_p1xValid = m_p1yValid = m_p1zValid = m_p2xValid = m_p2yValid = m_p2zValid = true;
    if (m_state) m_state->clearDatumDraftPreview();
}

void DatumLineTool::syncDraftPreview() const
{
    if (!m_state) return;
    DatumDraftPreview preview;
    Eigen::Vector3d p1, p2; QString code, msg;
    if (computeSegment(p1, p2, code, msg)) {
        preview.points.push_back({QStringLiteral("P1"), p1, false});
        preview.points.push_back({QStringLiteral("P2"), p2, false});
        preview.segments.push_back({p1, p2, QStringLiteral("Axis (%1 mm)").arg((p2 - p1).norm(), 0, 'f', 1), false});
    } else if (m_modeIndex == 0 && !m_pickedWorldPts.empty()) {
        preview.points.push_back({QStringLiteral("P1"), m_pickedWorldPts[0], false});
    }
    m_state->setDatumDraftPreview(std::move(preview));
}

QString DatumLineTool::liveMetricText() const
{
    Eigen::Vector3d p1, p2; QString code, msg;
    if (!computeSegment(p1, p2, code, msg)) return msg;
    const Eigen::Vector3d d = p2 - p1;
    const double len = d.norm();
    const Eigen::Vector3d u = d / len;
    return QStringLiteral("L = %1 mm | Dir = (%2, %3, %4)")
        .arg(len, 0, 'f', 2).arg(u.x(), 0, 'f', 2).arg(u.y(), 0, 'f', 2).arg(u.z(), 0, 'f', 2);
}

DiagnosticSeverity DatumLineTool::liveMetricSeverity() const
{
    Eigen::Vector3d p1, p2; QString code, msg;
    return computeSegment(p1, p2, code, msg) ? DiagnosticSeverity::Info : DiagnosticSeverity::Error;
}

std::vector<std::pair<QString, PropertyValue>> DatumLineTool::syncedCardProperties() const
{
    if (!m_syncCoords) return {};
    return {
        {QStringLiteral("p1x"), m_p1x}, {QStringLiteral("p1y"), m_p1y}, {QStringLiteral("p1z"), m_p1z},
        {QStringLiteral("p2x"), m_p2x}, {QStringLiteral("p2y"), m_p2y}, {QStringLiteral("p2z"), m_p2z}
    };
}

} // namespace TubeCAD::App
