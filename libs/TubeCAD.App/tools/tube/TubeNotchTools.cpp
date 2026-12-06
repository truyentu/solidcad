// libs/TubeCAD.App/tools/tube/TubeNotchTools.cpp
#include "TubeNotchTools.h"

#include <TubeCAD/TubeCore/TubeNotchProfileAndPreview.h>

#include <BRepBuilderAPI_Copy.hxx>
#include <Standard_Failure.hxx>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace TubeCAD::App {

namespace {

const QStringList kNotchTypeOptions = {QStringLiteral("Cope"), QStringLiteral("Miter")};
const QStringList kWallModeOptions = {QStringLiteral("Laser ID (4-Axis)"), QStringLiteral("Laser OD")};

TopoDS_Shape copyShapeSafe(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return TopoDS_Shape();
    try {
        BRepBuilderAPI_Copy copier(shape, Standard_True);
        return (copier.IsDone() && !copier.Shape().IsNull()) ? copier.Shape() : TopoDS_Shape();
    } catch (const Standard_Failure&) { return TopoDS_Shape(); }
}

TubeCore::LaserWallMode parseWallMode(const PropertyValue& value, TubeCore::LaserWallMode fallback)
{
    if (const int idx = TubeToolSession::parseChoiceIndex(value, kWallModeOptions); idx >= 0) {
        return (idx == 1) ? TubeCore::LaserWallMode::OuterDiameter : TubeCore::LaserWallMode::InnerDiameter;
    }
    if (const auto* s = std::get_if<QString>(&value)) {
        if (s->contains(QStringLiteral("OD"), Qt::CaseInsensitive) || s->contains(QStringLiteral("Outer"), Qt::CaseInsensitive)) {
            return TubeCore::LaserWallMode::OuterDiameter;
        }
        if (s->contains(QStringLiteral("ID"), Qt::CaseInsensitive) || s->contains(QStringLiteral("Inner"), Qt::CaseInsensitive)) {
            return TubeCore::LaserWallMode::InnerDiameter;
        }
    }
    return fallback;
}

class ApplyQuickNotchCommand : public QUndoCommand {
public:
    ApplyQuickNotchCommand(std::shared_ptr<TubeToolSession> session, int branchId, bool prevHasNotch,
                           TopoDS_Shape prevNotchedShape, TopoDS_Shape newNotchedShape,
                           std::vector<TubeCore::NotchJointSpec> prevJoints,
                           TubeCore::NotchJointSpec newJointSpec, const QString& text)
        : QUndoCommand(text), m_session(std::move(session)), m_branchId(branchId)
        , m_prevHasNotch(prevHasNotch), m_prevNotchedShape(std::move(prevNotchedShape))
        , m_newNotchedShape(std::move(newNotchedShape)), m_prevJoints(std::move(prevJoints))
        , m_newJointSpec(std::move(newJointSpec)) {}

    void redo() override {
        if (!m_session || m_branchId <= 0 || m_newNotchedShape.IsNull()) return;
        m_session->assembly.setNotchedShape(m_branchId, m_newNotchedShape);
        m_session->assembly.addOrUpdateNotchJoint(m_newJointSpec);
        m_session->notifyAssemblyChanged();
    }
    void undo() override {
        if (!m_session || m_branchId <= 0) return;
        m_session->assembly.setNotchJoints(m_prevJoints);
        if (m_prevHasNotch && !m_prevNotchedShape.IsNull()) m_session->assembly.setNotchedShape(m_branchId, m_prevNotchedShape);
        else m_session->assembly.clearNotch(m_branchId);
        m_session->notifyAssemblyChanged();
    }
private:
    std::shared_ptr<TubeToolSession> m_session;
    int m_branchId = -1;
    bool m_prevHasNotch = false;
    TopoDS_Shape m_prevNotchedShape;
    TopoDS_Shape m_newNotchedShape;
    std::vector<TubeCore::NotchJointSpec> m_prevJoints;
    TubeCore::NotchJointSpec m_newJointSpec;
};

} // namespace

QuickNotchTool::QuickNotchTool(std::shared_ptr<TubeToolSession> session)
    : m_session(std::move(session))
{
    refreshMemberChoices();
    recomputePreview();
}

CommandDescriptor QuickNotchTool::descriptor() const
{
    return {
        QStringLiteral("tube.quick_notch"), QStringLiteral("2-Click Notch"), WorkflowTab::TubeFrame,
        QStringLiteral("Tube"), QStringLiteral("tube_notch"), QString(),
        QStringLiteral("2-click laser tube notch (4-axis ID wall compensation, Box OD Cope, or Miter)"), false
    };
}

void QuickNotchTool::refreshMemberChoices()
{
    m_memberIds.clear(); m_memberLabels.clear();
    if (!m_session) return;
    const auto& members = m_session->assembly.members();
    for (const auto& m : members) {
        m_memberIds.push_back(m.id);
        m_memberLabels.append(m_session->formatMemberChoiceLabel(m));
    }
    if (m_memberIds.size() < 2) {
        m_branchId = m_memberIds.empty() ? -1 : m_memberIds.front();
        m_headerId = -1;
        return;
    }
    if (m_session->assembly.member(m_headerId) == nullptr) {
        int bestHeaderId = m_memberIds.front(), bestRank = std::numeric_limits<int>::max();
        for (const auto& m : members) {
            const int rank = TubeCore::tubeRolePriorityRank(m.role());
            if (rank < bestRank) { bestRank = rank; bestHeaderId = m.id; }
        }
        m_headerId = bestHeaderId;
    }
    if (m_session->assembly.member(m_branchId) == nullptr || m_branchId == m_headerId) {
        m_branchId = -1;
        for (auto it = m_memberIds.rbegin(); it != m_memberIds.rend(); ++it) {
            if (*it != m_headerId) { m_branchId = *it; break; }
        }
    }
}

int QuickNotchTool::memberIndexForId(int id) const
{
    for (std::size_t i = 0; i < m_memberIds.size(); ++i) if (m_memberIds[i] == id) return static_cast<int>(i);
    return 0;
}

PropertySchema QuickNotchTool::propertySchema() const
{
    PropertySchema s;
    const QStringList labels = m_memberLabels.isEmpty() ? QStringList{QStringLiteral("(No tubes in assembly)")} : m_memberLabels;
    s.addField(SegmentedToggleField{QStringLiteral("branchMemberId"), QStringLiteral("Branch"), labels, memberIndexForId(m_branchId)});
    s.addField(SegmentedToggleField{QStringLiteral("headerMemberId"), QStringLiteral("Header"), labels, memberIndexForId(m_headerId)});
    s.addField(SegmentedToggleField{QStringLiteral("notchType"), QStringLiteral("Notch Type"), kNotchTypeOptions, m_notchType == TubeCore::NotchType::Miter ? 1 : 0});
    s.addField(SegmentedToggleField{QStringLiteral("wallMode"), QStringLiteral("Wall Mode"), kWallModeOptions, m_wallMode == TubeCore::LaserWallMode::OuterDiameter ? 1 : 0});
    s.addField(NumericExprField{QStringLiteral("weldGapMm"), QStringLiteral("Weld Gap"), QStringLiteral("mm"), 0.0, 10.0, 0.5, m_weldGapMm});
    s.addField(CheckboxField{QStringLiteral("flipKeepSide"), QStringLiteral("Flip Keep Side"), m_flipKeepSide});
    s.addField(LiveMetricBanner{QStringLiteral("status"), QStringLiteral("Notch"), liveMetricSeverity(), liveMetricText()});
    return s;
}

void QuickNotchTool::swapBranchAndHeader()
{
    if (m_branchId <= 0 || m_headerId <= 0 || m_branchId == m_headerId) return;
    std::swap(m_branchId, m_headerId);
    m_lastError.clear();
    m_hasPickPoint = false;
    recomputePreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

TubeCore::NotchRequest QuickNotchTool::buildNotchRequest() const
{
    TubeCore::NotchRequest req;
    req.branchId = m_branchId;
    req.headerId = m_headerId;
    req.type = m_notchType;
    req.wallMode = m_wallMode;
    req.weldGapMm = m_weldGapMm;
    req.flipKeepSide = m_flipKeepSide;
    req.hasPickPoint = m_hasPickPoint;
    req.pickPoint = m_pickPoint;
    return req;
}

void QuickNotchTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx; m_pickStep = 0; m_lastError.clear();
    refreshMemberChoices(); recomputePreview();
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(m_memberIds.size() < 2
            ? QStringLiteral("Add at least 2 tubes to use 2-Click Notch")
            : QStringLiteral("Click Branch (cyan) then Header (green) \u2014 crimson shows removed waste"));
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void QuickNotchTool::onEntityPicked(const PickHit& hit)
{
    if (!m_session || hit.entityId <= 0 || m_session->assembly.member(hit.entityId) == nullptr) return;
    m_lastError.clear();
    if ((m_pickStep % 2) == 0) {
        m_branchId = hit.entityId;
        m_pickPoint = Eigen::Vector3d(hit.worldX, hit.worldY, hit.worldZ);
        m_hasPickPoint = m_pickPoint.allFinite();
        if (m_headerId == m_branchId) {
            for (int id : m_memberIds) { if (id != m_branchId) { m_headerId = id; break; } }
        }
        ++m_pickStep;
    } else if (hit.entityId != m_branchId) {
        m_headerId = hit.entityId;
        ++m_pickStep;
    } else {
        m_pickPoint = Eigen::Vector3d(hit.worldX, hit.worldY, hit.worldZ);
        m_hasPickPoint = m_pickPoint.allFinite();
    }
    recomputePreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void QuickNotchTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    m_lastError.clear();
    if (key == QLatin1String("branchMemberId")) {
        if (const int id = m_session ? m_session->resolveMemberIdFromChoice(value, m_memberIds) : -1; id > 0) { m_branchId = id; m_hasPickPoint = false; }
    } else if (key == QLatin1String("headerMemberId")) {
        if (const int id = m_session ? m_session->resolveMemberIdFromChoice(value, m_memberIds) : -1; id > 0) { m_headerId = id; m_hasPickPoint = false; }
    } else if (key == QLatin1String("notchType")) {
        if (const int idx = TubeToolSession::parseChoiceIndex(value, kNotchTypeOptions); idx >= 0) {
            m_notchType = (idx == 1) ? TubeCore::NotchType::Miter : TubeCore::NotchType::Cope;
        }
    } else if (key == QLatin1String("wallMode")) {
        m_wallMode = parseWallMode(value, m_wallMode);
    } else if (key == QLatin1String("weldGapMm")) {
        bool ok = false;
        const double v = TubeToolSession::parseNumeric(value, QStringLiteral("mm"), ok);
        m_weldGapValid = ok && v >= 0.0 && v <= 10.0;
        if (ok) m_weldGapMm = v;
    } else if (key == QLatin1String("flipKeepSide")) {
        m_flipKeepSide = TubeToolSession::parseBool(value, m_flipKeepSide);
    }
    recomputePreview();
}

void QuickNotchTool::recomputePreview()
{
    m_junctionFound = false; m_previewAngleDeg = 0.0;
    if (!m_session || !m_weldGapValid) return;
    const auto* branch = m_session->assembly.member(m_branchId);
    const auto* header = m_session->assembly.member(m_headerId);
    if (!branch || !header || branch->id == header->id) return;

    const double maxDist = branch->boundingRadiusMm() + header->boundingRadiusMm() + std::max(0.0, m_weldGapMm) - 1e-4;
    const auto junctions = TubeCore::TubeNotchEngine::findJunctions(*branch, *header, maxDist);
    if (junctions.empty()) return;

    const TubeCore::CenterlineJunctionInfo* chosen = &junctions.front();
    if (m_hasPickPoint && junctions.size() > 1) {
        double bestDist = std::numeric_limits<double>::infinity();
        for (const auto& j : junctions) {
            if (const double d = (j.junctionPoint - m_pickPoint).norm(); d < bestDist) { bestDist = d; chosen = &j; }
        }
    }
    m_junctionFound = true;
    m_previewAngleDeg = chosen->intersectionAngleDeg;
}

ValidationSummary QuickNotchTool::validate() const
{
    if (!m_session || m_session->assembly.members().size() < 2) return ValidationSummary::error(QStringLiteral("ERR_NEED_TWO_TUBES"), QStringLiteral("Need >= 2 tubes in assembly."));
    const auto* branch = m_session->assembly.member(m_branchId);
    const auto* header = m_session->assembly.member(m_headerId);
    if (!branch || !header || branch->id == header->id) return ValidationSummary::error(QStringLiteral("ERR_SELECT_DISTINCT"), QStringLiteral("Select 2 distinct tubes (Branch and Header)."));
    if (!m_weldGapValid) return ValidationSummary::error(QStringLiteral("ERR_INVALID_WELD_GAP"), QStringLiteral("Weld gap must be between 0.0 and 10.0 mm."));
    if (!m_junctionFound) return ValidationSummary::error(QStringLiteral("ERR_TUBES_DO_NOT_INTERSECT"), QStringLiteral("Selected tubes do not intersect within R_b + R_h + gap."));
    if (m_notchType == TubeCore::NotchType::Cope && m_previewAngleDeg < 10.0) return ValidationSummary::error(QStringLiteral("ERR_PARALLEL_TUBES"), QStringLiteral("Intersection angle (< 10 deg) is too shallow for a Cope notch."));
    return ValidationSummary::ok();
}

bool QuickNotchTool::isReadyToPreview() const { return validate().valid; }

bool QuickNotchTool::buildGhostPreview(TubeGhostPreviewData& out) const
{
    if (!isReadyToPreview() || !m_session) return false;
    const auto* branch = m_session->assembly.member(m_branchId);
    const auto* header = m_session->assembly.member(m_headerId);
    if (!branch || !header) return false;
    const auto prev = TubeCore::TubeNotchProfileAndPreview::buildNotchPreview(*branch, *header, buildNotchRequest());
    if (!prev.ok) return false;
    if (!prev.keptBranchShape.IsNull()) out.primaryCyanShapes.push_back(prev.keptBranchShape);
    if (!prev.headerShape.IsNull()) out.secondaryGreenShapes.push_back(prev.headerShape);
    if (!prev.removedWasteShape.IsNull()) out.removedRedShapes.push_back(prev.removedWasteShape);
    return !out.primaryCyanShapes.empty();
}

std::unique_ptr<QUndoCommand> QuickNotchTool::commit()
{
    if (!isReadyToPreview() || !m_session) return nullptr;
    const auto* branch = m_session->assembly.member(m_branchId);
    if (!branch) return nullptr;

    const bool prevHasNotch = branch->hasNotch;
    const TopoDS_Shape prevNotched = prevHasNotch ? copyShapeSafe(branch->notchedShape) : TopoDS_Shape();

    const TubeCore::NotchResult res = TubeCore::TubeNotchEngine::applyNotch(m_session->assembly, buildNotchRequest());
    if (!res.success || res.notchedShape.IsNull()) {
        m_lastError = res.diagnosticMessage.isEmpty() ? res.errorCode : res.diagnosticMessage;
        if (m_ctx.setValidationSummary) {
            m_ctx.setValidationSummary(ValidationSummary::error(
                res.errorCode.isEmpty() ? QStringLiteral("ERR_NOTCH_FAILED") : res.errorCode, m_lastError));
        }
        return nullptr;
    }

    TubeCore::NotchJointSpec jSpec;
    jSpec.branchMemberId = m_branchId;
    jSpec.headerMemberId = m_headerId;
    jSpec.mode = (m_notchType == TubeCore::NotchType::Miter)
        ? TubeCore::NotchJointMode::Miter
        : (m_wallMode == TubeCore::LaserWallMode::OuterDiameter
            ? TubeCore::NotchJointMode::CopeLaserOd
            : TubeCore::NotchJointMode::CopeLaserId);
    jSpec.weldGapMm = std::max(0.0, m_weldGapMm);
    jSpec.flipSide = m_flipKeepSide;
    jSpec.valid = true;
    jSpec.diagnostic = res.diagnosticMessage;
    jSpec.junctionPointWorld = res.junctionPoint;

    const QString label = QStringLiteral("Notch #%1 -> #%2 (%3)").arg(m_branchId).arg(m_headerId)
        .arg(m_notchType == TubeCore::NotchType::Miter ? QStringLiteral("Miter") : QStringLiteral("Cope"));
    return std::make_unique<ApplyQuickNotchCommand>(
        m_session, m_branchId, prevHasNotch, prevNotched, res.notchedShape,
        m_session->assembly.notchJoints(), std::move(jSpec), label);
}

void QuickNotchTool::onCancel() {}

QString QuickNotchTool::liveMetricText() const
{
    if (!m_lastError.isEmpty()) return m_lastError;
    if (!m_session || m_session->assembly.members().size() < 2) return QStringLiteral("Need >= 2 tubes in assembly");
    const ValidationSummary v = validate();
    if (!v.valid && !v.diagnostics.empty()) return v.diagnostics.front().message;

    const auto* branch = m_session->assembly.member(m_branchId);
    const auto* header = m_session->assembly.member(m_headerId);
    const QString flipTag = m_flipKeepSide ? QStringLiteral(" [Flip]") : QString();
    if (m_notchType == TubeCore::NotchType::Miter) {
        return QStringLiteral("Miter | Angle %1\u00B0 | Gap %2 mm%3").arg(m_previewAngleDeg, 0, 'f', 1).arg(m_weldGapMm, 0, 'f', 1).arg(flipTag);
    }
    if (branch && header && TubeCore::TubeNotchProfileAndPreview::requiresBoxOdFallback(*branch, *header, buildNotchRequest())) {
        return QStringLiteral("Box OD Cope (SHS/RHS auto-switch from ID) | Angle %1\u00B0 | Gap %2 mm%3")
            .arg(m_previewAngleDeg, 0, 'f', 1).arg(m_weldGapMm, 0, 'f', 1).arg(flipTag);
    }
    if (m_wallMode == TubeCore::LaserWallMode::InnerDiameter) {
        return QStringLiteral("Cope Laser ID | Angle %1\u00B0 | Gap %2 mm | ID Pen: 0.00 mm%3")
            .arg(m_previewAngleDeg, 0, 'f', 1).arg(m_weldGapMm, 0, 'f', 1).arg(flipTag);
    }
    const double alphaRad = std::clamp(m_previewAngleDeg * (M_PI / 180.0), 0.1, 0.5 * M_PI);
    const double tWall = branch ? branch->wallThicknessMm() : 0.0;
    const double rCut = header ? (header->outerRadiusMm() + std::max(0.0, m_weldGapMm)) : 0.0;
    const double rOut = branch ? branch->outerRadiusMm() : 0.0;
    const double rIn = branch ? branch->innerRadiusMm() : 0.0;
    const double heelIntr = tWall * std::cos(alphaRad);
    const double flankIntr = (rCut > 0.0) ? (rCut - std::sqrt(std::max(0.0, rCut * rCut - std::max(0.0, rOut * rOut - rIn * rIn)))) : 0.0;
    const double estIntr = std::max({0.0, heelIntr, flankIntr});
    return QStringLiteral("Cope Laser OD | Angle %1\u00B0 | Gap %2 mm | OD Wall Intrusion ~%3 mm%4")
        .arg(m_previewAngleDeg, 0, 'f', 1).arg(m_weldGapMm, 0, 'f', 1).arg(estIntr, 0, 'f', 1).arg(flipTag);
}

DiagnosticSeverity QuickNotchTool::liveMetricSeverity() const
{
    return (m_lastError.isEmpty() && validate().valid) ? DiagnosticSeverity::Info : DiagnosticSeverity::Error;
}

std::vector<std::pair<QString, PropertyValue>> QuickNotchTool::syncedCardProperties() const
{
    return {{QStringLiteral("branchMemberId"), memberIndexForId(m_branchId)},
            {QStringLiteral("headerMemberId"), memberIndexForId(m_headerId)}};
}

void QuickNotchTool::refreshFromAssembly()
{
    m_lastError.clear();
    m_hasPickPoint = false;
    refreshMemberChoices();
    recomputePreview();
}

} // namespace TubeCAD::App
