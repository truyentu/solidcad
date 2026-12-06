// libs/TubeCAD.App/tools/tube/MirrorTubeTool.cpp
#include "MirrorTubeTool.h"

#include <utility>

namespace TubeCAD::App {

namespace {

const QStringList kMirrorPlaneOptions = {
    QStringLiteral("YZ Plane (X=0)"),
    QStringLiteral("XZ Plane (Y=0)"),
    QStringLiteral("XY Plane (Z=0)")
};

class AddMirroredTubeCommand : public QUndoCommand {
public:
    AddMirroredTubeCommand(std::shared_ptr<TubeToolSession> s, TubeCore::TubeMemberKind kind,
                           TubeCore::BentTubeSpec bent, TubeCore::CutWeldMemberSpec cw,
                           QString prevSum, QString sum, const QString& text)
        : QUndoCommand(text), m_session(std::move(s)), m_kind(kind), m_bent(std::move(bent)), m_cw(std::move(cw))
        , m_prevSum(std::move(prevSum)), m_sum(std::move(sum)) {}
    void redo() override {
        if (!m_session) return;
        if (m_kind == TubeCore::TubeMemberKind::BentTube) { auto r = m_bent; if (m_id > 0) r.id = m_id; m_id = m_session->assembly.addBentTube(r); }
        else { auto r = m_cw; if (m_id > 0) r.id = m_id; m_id = m_session->assembly.addCutWeldMember(r); }
        m_session->lastFabSummary = m_sum; m_session->notifyAssemblyChanged();
    }
    void undo() override {
        if (!m_session || m_id <= 0) return;
        m_session->assembly.removeMember(m_id); m_session->lastFabSummary = m_prevSum; m_session->notifyAssemblyChanged();
    }
private:
    std::shared_ptr<TubeToolSession> m_session;
    TubeCore::TubeMemberKind m_kind = TubeCore::TubeMemberKind::CutWeldMember;
    TubeCore::BentTubeSpec m_bent; TubeCore::CutWeldMemberSpec m_cw;
    int m_id = -1; QString m_prevSum, m_sum;
};

} // namespace

MirrorTubeTool::MirrorTubeTool(std::shared_ptr<TubeToolSession> session)
    : m_session(std::move(session)) { refreshMemberChoices(); }

CommandDescriptor MirrorTubeTool::descriptor() const
{
    return {
        QStringLiteral("tube.mirror_tube"), QStringLiteral("Mirror Tube"), WorkflowTab::TubeFrame,
        QStringLiteral("Tube"), QStringLiteral("align_321"), QString(),
        QStringLiteral("Mirror tube member across YZ/XZ/XY symmetry plane (DEC-SC-004)"), false
    };
}

void MirrorTubeTool::refreshMemberChoices()
{
    m_memberIds.clear(); m_memberLabels.clear();
    if (!m_session) return;
    for (const auto& m : m_session->assembly.members()) {
        m_memberIds.push_back(m.id);
        m_memberLabels.append(m_session->formatMemberChoiceLabel(m));
    }
    if (m_memberIds.empty()) m_sourceMemberId = -1;
    else if (!m_session->assembly.member(m_sourceMemberId)) m_sourceMemberId = m_memberIds.back();
}

int MirrorTubeTool::memberIndexForId(int id) const
{
    for (std::size_t i = 0; i < m_memberIds.size(); ++i) if (m_memberIds[i] == id) return static_cast<int>(i);
    return 0;
}

Geometry::Plane MirrorTubeTool::buildMirrorPlane() const
{
    if (m_planeIndex == 1) return Geometry::Plane(Geometry::Point3(0.0, m_planeOffsetMm, 0.0), Geometry::Vector3(0.0, 1.0, 0.0));
    if (m_planeIndex == 2) return Geometry::Plane(Geometry::Point3(0.0, 0.0, m_planeOffsetMm), Geometry::Vector3(0.0, 0.0, 1.0));
    return Geometry::Plane(Geometry::Point3(m_planeOffsetMm, 0.0, 0.0), Geometry::Vector3(1.0, 0.0, 0.0));
}

PropertySchema MirrorTubeTool::propertySchema() const
{
    PropertySchema s;
    const QStringList labels = m_memberLabels.isEmpty() ? QStringList{QStringLiteral("(No tubes in assembly)")} : m_memberLabels;
    s.addField(SegmentedToggleField{QStringLiteral("sourceMemberId"), QStringLiteral("Source Tube"), labels, memberIndexForId(m_sourceMemberId)});
    s.addField(SegmentedToggleField{QStringLiteral("mirrorPlane"), QStringLiteral("Mirror Plane"), kMirrorPlaneOptions, m_planeIndex});
    s.addField(NumericExprField{QStringLiteral("planeOffsetMm"), QStringLiteral("Plane Offset"), QStringLiteral("mm"), -5000.0, 5000.0, 10.0, m_planeOffsetMm});
    s.addField(LiveMetricBanner{QStringLiteral("status"), QStringLiteral("Mirror"), liveMetricSeverity(), liveMetricText()});
    return s;
}

void MirrorTubeTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx; m_lastError.clear();
    refreshMemberChoices();
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(m_memberIds.empty()
            ? QStringLiteral("Create a tube first before using Mirror Tube")
            : QStringLiteral("Choose source tube and symmetry plane, then press OK"));
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void MirrorTubeTool::onEntityPicked(const PickHit& hit)
{
    if (!m_session || hit.entityId <= 0 || !m_session->assembly.member(hit.entityId)) return;
    m_lastError.clear(); m_sourceMemberId = hit.entityId;
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void MirrorTubeTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    m_lastError.clear();
    if (key == QLatin1String("sourceMemberId")) { if (int id = m_session ? m_session->resolveMemberIdFromChoice(value, m_memberIds) : -1; id > 0) m_sourceMemberId = id; }
    else if (key == QLatin1String("mirrorPlane")) { if (int idx = TubeToolSession::parseChoiceIndex(value, kMirrorPlaneOptions); idx >= 0) m_planeIndex = idx; }
    else if (key == QLatin1String("planeOffsetMm")) {
        bool ok = false;
        const double v = TubeToolSession::parseNumeric(value, QStringLiteral("mm"), ok);
        m_offsetValid = ok && v >= -5000.0 && v <= 5000.0;
        if (ok) m_planeOffsetMm = v;
    }
}

ValidationSummary MirrorTubeTool::validate() const
{
    if (!m_session || m_session->assembly.members().empty()) return ValidationSummary::error(QStringLiteral("ERR_NO_TUBES"), QStringLiteral("Add at least 1 tube before mirroring."));
    if (!m_session->assembly.member(m_sourceMemberId)) return ValidationSummary::error(QStringLiteral("ERR_INVALID_SOURCE_TUBE"), QStringLiteral("Select a valid source tube member."));
    if (!m_offsetValid) return ValidationSummary::error(QStringLiteral("ERR_INVALID_OFFSET"), QStringLiteral("Plane offset must be between -5000 and 5000 mm."));
    return ValidationSummary::ok();
}

bool MirrorTubeTool::isReadyToPreview() const { return validate().valid; }

std::unique_ptr<QUndoCommand> MirrorTubeTool::commit()
{
    if (!isReadyToPreview() || !m_session) return nullptr;
    const auto* src = m_session->assembly.member(m_sourceMemberId);
    if (!src) return nullptr;

    const TubeCore::MirrorTubeResult res = TubeCore::MirrorTubeOp::mirrorMember(*src, buildMirrorPlane(), 0, src->name() + QStringLiteral("_Mirror"));
    if (!res.success) {
        m_lastError = res.message.isEmpty() ? res.errorCode : res.message;
        if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(ValidationSummary::error(res.errorCode.isEmpty() ? QStringLiteral("ERR_MIRROR_FAILED") : res.errorCode, m_lastError));
        return nullptr;
    }
    const QString summary = QStringLiteral("Mirrored %1 -> %2 (%3)").arg(src->name(), res.mirroredMember.name(), kMirrorPlaneOptions.value(m_planeIndex));
    return std::make_unique<AddMirroredTubeCommand>(
        m_session, res.mirroredMember.kind, res.mirroredMember.bentSpec, res.mirroredMember.cutWeldSpec,
        m_session->lastFabSummary, summary, summary);
}

void MirrorTubeTool::onCancel() {}

QString MirrorTubeTool::liveMetricText() const
{
    if (!m_lastError.isEmpty()) return m_lastError;
    const ValidationSummary v = validate();
    if (!v.valid && !v.diagnostics.empty()) return v.diagnostics.front().message;
    const auto* src = m_session->assembly.member(m_sourceMemberId);
    const QString kindTag = (src->kind == TubeCore::TubeMemberKind::BentTube) ? QStringLiteral("Bent (YBC preserved)") : QStringLiteral("Cut-Weld (No CLR/YBC)");
    return QStringLiteral("Mirror #%1 across %2 (offset %3 mm) | %4").arg(src->id).arg(kMirrorPlaneOptions.value(m_planeIndex)).arg(m_planeOffsetMm, 0, 'f', 1).arg(kindTag);
}

DiagnosticSeverity MirrorTubeTool::liveMetricSeverity() const
{
    return (m_lastError.isEmpty() && validate().valid) ? DiagnosticSeverity::Info : DiagnosticSeverity::Error;
}

std::vector<std::pair<QString, PropertyValue>> MirrorTubeTool::syncedCardProperties() const
{
    return {{QStringLiteral("sourceMemberId"), memberIndexForId(m_sourceMemberId)}};
}

void MirrorTubeTool::refreshFromAssembly() { m_lastError.clear(); refreshMemberChoices(); }

} // namespace TubeCAD::App
