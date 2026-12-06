// libs/TubeCAD.App/tools/tube/AutoNotchAllTool.cpp
#include "AutoNotchAllTool.h"

#include <BRepBuilderAPI_Copy.hxx>
#include <Standard_Failure.hxx>

#include <algorithm>
#include <utility>
#include <vector>

namespace TubeCAD::App {

namespace {

const QStringList kWallModeOptions = {QStringLiteral("Laser ID (4-Axis)"), QStringLiteral("Laser OD")};

TopoDS_Shape copyShapeSafe(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return TopoDS_Shape();
    try {
        BRepBuilderAPI_Copy copier(shape, Standard_True);
        return (copier.IsDone() && !copier.Shape().IsNull()) ? copier.Shape() : TopoDS_Shape();
    } catch (const Standard_Failure&) { return TopoDS_Shape(); }
}

struct MemberNotchSnapshot {
    int id = 0;
    bool hasNotch = false;
    TopoDS_Shape notchedShape;
};

std::vector<MemberNotchSnapshot> captureAllNotchSnapshots(const TubeCore::TubeFrameAssembly& assembly)
{
    std::vector<MemberNotchSnapshot> snaps;
    snaps.reserve(assembly.members().size());
    for (const auto& m : assembly.members()) {
        snaps.push_back({m.id, m.hasNotch, m.hasNotch ? copyShapeSafe(m.notchedShape) : TopoDS_Shape()});
    }
    return snaps;
}

void restoreNotchSnapshots(TubeCore::TubeFrameAssembly& assembly, const std::vector<MemberNotchSnapshot>& snaps)
{
    for (const auto& s : snaps) {
        if (s.hasNotch && !s.notchedShape.IsNull()) assembly.setNotchedShape(s.id, s.notchedShape);
        else assembly.clearNotch(s.id);
    }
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

class AutoNotchAllCommand : public QUndoCommand {
public:
    AutoNotchAllCommand(std::shared_ptr<TubeToolSession> session, std::vector<MemberNotchSnapshot> beforeSnaps,
                        std::vector<MemberNotchSnapshot> afterSnaps,
                        std::vector<TubeCore::NotchJointSpec> beforeJoints,
                        std::vector<TubeCore::NotchJointSpec> afterJoints,
                        QString prevSummary, QString summaryText, const QString& text)
        : QUndoCommand(text), m_session(std::move(session)), m_before(std::move(beforeSnaps))
        , m_after(std::move(afterSnaps)), m_beforeJoints(std::move(beforeJoints)), m_afterJoints(std::move(afterJoints))
        , m_prevSummary(std::move(prevSummary)), m_summary(std::move(summaryText)) {}

    void redo() override {
        if (!m_session) return;
        m_session->assembly.setNotchJoints(m_afterJoints);
        restoreNotchSnapshots(m_session->assembly, m_after);
        m_session->lastAutoNotchSummary = m_summary;
        m_session->notifyAssemblyChanged();
    }
    void undo() override {
        if (!m_session) return;
        m_session->assembly.setNotchJoints(m_beforeJoints);
        restoreNotchSnapshots(m_session->assembly, m_before);
        m_session->lastAutoNotchSummary = m_prevSummary;
        m_session->notifyAssemblyChanged();
    }
private:
    std::shared_ptr<TubeToolSession> m_session;
    std::vector<MemberNotchSnapshot> m_before;
    std::vector<MemberNotchSnapshot> m_after;
    std::vector<TubeCore::NotchJointSpec> m_beforeJoints;
    std::vector<TubeCore::NotchJointSpec> m_afterJoints;
    QString m_prevSummary;
    QString m_summary;
};

} // namespace

AutoNotchAllTool::AutoNotchAllTool(std::shared_ptr<TubeToolSession> session)
    : m_session(std::move(session)) { scanJunctionPreview(); }

CommandDescriptor AutoNotchAllTool::descriptor() const
{
    return {
        QStringLiteral("tube.auto_notch_all"), QStringLiteral("Auto-Notch All"), WorkflowTab::TubeFrame,
        QStringLiteral("Tube"), QStringLiteral("auto_notch"), QString(),
        QStringLiteral("Automatically detect and notch all intersecting tube frame junctions"), false
    };
}

PropertySchema AutoNotchAllTool::propertySchema() const
{
    PropertySchema s;
    s.addField(SegmentedToggleField{QStringLiteral("wallMode"), QStringLiteral("Wall Mode"), kWallModeOptions,
                                    m_wallMode == TubeCore::LaserWallMode::OuterDiameter ? 1 : 0});
    s.addField(NumericExprField{QStringLiteral("weldGapMm"), QStringLiteral("Weld Gap"), QStringLiteral("mm"), 0.0, 10.0, 0.5, m_weldGapMm});
    s.addField(LiveMetricBanner{QStringLiteral("status"), QStringLiteral("Auto-Notch"), liveMetricSeverity(), liveMetricText()});
    return s;
}

void AutoNotchAllTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx; m_lastError.clear();
    scanJunctionPreview();
    if (m_ctx.setPromptText) m_ctx.setPromptText(QStringLiteral("Choose Laser ID/OD and Weld Gap, then press OK to notch all junctions"));
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void AutoNotchAllTool::onEntityPicked(const PickHit&) {}

void AutoNotchAllTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    m_lastError.clear();
    if (key == QLatin1String("wallMode")) m_wallMode = parseWallMode(value, m_wallMode);
    else if (key == QLatin1String("weldGapMm")) {
        bool ok = false;
        const double v = TubeToolSession::parseNumeric(value, QStringLiteral("mm"), ok);
        m_weldGapValid = ok && v >= 0.0 && v <= 10.0;
        if (ok) m_weldGapMm = v;
    }
    scanJunctionPreview();
}

void AutoNotchAllTool::scanJunctionPreview()
{
    m_tubeCount = 0; m_detectedJunctions = 0;
    if (!m_session) return;
    const auto& members = m_session->assembly.members();
    m_tubeCount = static_cast<int>(members.size());
    if (m_tubeCount < 2 || !m_weldGapValid) return;

    for (std::size_t i = 0; i < members.size(); ++i) {
        for (std::size_t j = i + 1; j < members.size(); ++j) {
            const double maxDist = members[i].boundingRadiusMm() + members[j].boundingRadiusMm() + std::max(0.0, m_weldGapMm) - 1e-4;
            m_detectedJunctions += static_cast<int>(TubeCore::TubeNotchEngine::findJunctions(members[i], members[j], maxDist).size());
        }
    }
}

ValidationSummary AutoNotchAllTool::validate() const
{
    if (!m_session || m_tubeCount < 2) return ValidationSummary::error(QStringLiteral("ERR_NEED_TWO_TUBES"), QStringLiteral("Need >= 2 tubes in assembly for Auto-Notch."));
    if (!m_weldGapValid) return ValidationSummary::error(QStringLiteral("ERR_INVALID_WELD_GAP"), QStringLiteral("Weld gap must be between 0.0 and 10.0 mm."));
    if (m_detectedJunctions <= 0) return ValidationSummary::error(QStringLiteral("ERR_NO_JUNCTIONS"), QStringLiteral("No intersecting tube junctions detected."));
    return ValidationSummary::ok();
}

bool AutoNotchAllTool::isReadyToPreview() const { return validate().valid; }

std::unique_ptr<QUndoCommand> AutoNotchAllTool::commit()
{
    if (!isReadyToPreview() || !m_session) return nullptr;
    auto beforeSnaps = captureAllNotchSnapshots(m_session->assembly);
    auto beforeJoints = m_session->assembly.notchJoints();
    const QString prevSummary = m_session->lastAutoNotchSummary;

    TubeCore::AutoNotchOptions opts;
    opts.wallMode = m_wallMode;
    opts.weldGapMm = m_weldGapMm;
    const TubeCore::AutoNotchReport report = TubeCore::AutoNotchSolver::solve(m_session->assembly, opts);

    QString firstFailDetail;
    for (const auto& j : report.junctions) {
        if (!j.success && !j.warning) {
            firstFailDetail = QStringLiteral("#%1->#%2 %3").arg(j.branchId).arg(j.headerId)
                .arg(j.errorCode.isEmpty() ? j.message : j.errorCode);
            break;
        }
    }

    if (report.succeeded <= 0) {
        m_session->assembly.setNotchJoints(beforeJoints);
        restoreNotchSnapshots(m_session->assembly, beforeSnaps);
        m_lastError = QStringLiteral("Auto-Notch failed (%1/%2 junctions notched%3).")
            .arg(report.succeeded).arg(report.totalJunctions)
            .arg(firstFailDetail.isEmpty() ? QString() : QStringLiteral(": ") + firstFailDetail);
        if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(ValidationSummary::error(QStringLiteral("ERR_AUTONOTCH_FAILED"), m_lastError));
        return nullptr;
    }

    auto afterSnaps = captureAllNotchSnapshots(m_session->assembly);
    auto afterJoints = m_session->assembly.notchJoints();
    m_session->assembly.setNotchJoints(beforeJoints);
    restoreNotchSnapshots(m_session->assembly, beforeSnaps);
    QString summary = QStringLiteral("Auto-Notch: %1/%2 junctions notched").arg(report.succeeded).arg(report.totalJunctions);
    if (report.failed > 0) {
        summary += QStringLiteral(" (%1 failed%2)").arg(report.failed)
            .arg(firstFailDetail.isEmpty() ? QString() : QStringLiteral(": ") + firstFailDetail);
    } else if (report.warnings > 0) {
        summary += QStringLiteral(" (%1 warning%2)").arg(report.warnings).arg(report.warnings == 1 ? QString() : QStringLiteral("s"));
    }
    return std::make_unique<AutoNotchAllCommand>(
        m_session, std::move(beforeSnaps), std::move(afterSnaps),
        std::move(beforeJoints), std::move(afterJoints), prevSummary, summary, summary);
}

void AutoNotchAllTool::onCancel() {}

QString AutoNotchAllTool::liveMetricText() const
{
    if (!m_lastError.isEmpty()) return m_lastError;
    if (!m_session || m_tubeCount < 2) return QStringLiteral("Need >= 2 tubes in assembly");
    if (!m_weldGapValid) return QStringLiteral("Weld gap must be in [0, 10] mm");
    const QString modeStr = (m_wallMode == TubeCore::LaserWallMode::InnerDiameter) ? QStringLiteral("Laser ID") : QStringLiteral("Laser OD");
    return QStringLiteral("Detected %1 junctions across %2 tubes (%3, Gap %4 mm)")
        .arg(m_detectedJunctions).arg(m_tubeCount).arg(modeStr).arg(m_weldGapMm, 0, 'f', 1);
}

DiagnosticSeverity AutoNotchAllTool::liveMetricSeverity() const
{
    return (m_lastError.isEmpty() && validate().valid) ? DiagnosticSeverity::Info : DiagnosticSeverity::Error;
}

void AutoNotchAllTool::refreshFromAssembly() { m_lastError.clear(); scanJunctionPreview(); }

} // namespace TubeCAD::App
