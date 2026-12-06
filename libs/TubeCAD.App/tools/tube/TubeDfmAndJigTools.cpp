// libs/TubeCAD.App/tools/tube/TubeDfmAndJigTools.cpp
#include "TubeDfmAndJigTools.h"

#include <TubeCAD/TubeCore/TubeNotchEngine.h>

#include <QFileInfo>

#include <algorithm>
#include <cmath>
#include <utility>

namespace TubeCAD::App {

namespace {

constexpr std::size_t kMaxSafeStlMarkers = 900;

QString sanitizeFilenamePart(const QString& raw)
{
    QString out;
    out.reserve(raw.size());
    for (QChar ch : raw) {
        const ushort u = ch.unicode();
        const bool bad = (u < 32U) || ch == QLatin1Char('\\') || ch == QLatin1Char('/') ||
                         ch == QLatin1Char(':') || ch == QLatin1Char('*') || ch == QLatin1Char('?') ||
                         ch == QLatin1Char('"') || ch == QLatin1Char('<') || ch == QLatin1Char('>') ||
                         ch == QLatin1Char('|');
        out.append(bad ? QLatin1Char('_') : ch);
    }
    const QString trimmed = out.trimmed();
    return trimmed.isEmpty() ? QStringLiteral("Tube") : trimmed;
}

bool findIntersectingPair(const TubeCore::TubeFrameAssembly& assembly, bool orderByRole, int& outA, int& outB)
{
    const auto& members = assembly.members();
    for (std::size_t i = 0; i < members.size(); ++i) {
        for (std::size_t j = i + 1; j < members.size(); ++j) {
            const double maxD = members[i].outerRadiusMm() + members[j].outerRadiusMm() + 5.0;
            if (!TubeCore::TubeNotchEngine::findJunctions(members[i], members[j], maxD).empty()) {
                if (orderByRole) {
                    const int rI = TubeCore::tubeRolePriorityRank(members[i].role());
                    const int rJ = TubeCore::tubeRolePriorityRank(members[j].role());
                    outA = (rI >= rJ) ? members[i].id : members[j].id;
                    outB = (rI >= rJ) ? members[j].id : members[i].id;
                } else { outA = members[i].id; outB = members[j].id; }
                return true;
            }
        }
    }
    return false;
}

class CommitWeldingJigCommand : public QUndoCommand {
public:
    CommitWeldingJigCommand(std::shared_ptr<TubeToolSession> s, QString prev, QString summary, const QString& text)
        : QUndoCommand(text), m_session(std::move(s)), m_prev(std::move(prev)), m_summary(std::move(summary)) {}
    void redo() override { if (m_session) { m_session->lastFabSummary = m_summary; m_session->clearWeldingJigPreview(); } }
    void undo() override { if (m_session) m_session->lastFabSummary = m_prev; }
private:
    std::shared_ptr<TubeToolSession> m_session;
    QString m_prev, m_summary;
};

class PinDfmResultCommand : public QUndoCommand {
public:
    PinDfmResultCommand(std::shared_ptr<TubeToolSession> s, std::vector<TubeDfmMarker> prevM, std::vector<TubeDfmMarker> newM,
                        QString prevTxt, DiagnosticSeverity prevSev, QString newTxt, DiagnosticSeverity newSev,
                        QString prevSum, const QString& text)
        : QUndoCommand(text), m_session(std::move(s)), m_prevM(std::move(prevM)), m_newM(std::move(newM))
        , m_prevTxt(std::move(prevTxt)), m_prevSev(prevSev), m_newTxt(std::move(newTxt)), m_newSev(newSev), m_prevSum(std::move(prevSum)) {}
    void redo() override {
        if (!m_session) return;
        m_session->lastDfmStatusText = m_newTxt; m_session->lastDfmSeverity = m_newSev;
        m_session->lastFabSummary = m_newTxt; m_session->setDfmMarkers(m_newM);
    }
    void undo() override {
        if (!m_session) return;
        m_session->lastDfmStatusText = m_prevTxt; m_session->lastDfmSeverity = m_prevSev;
        m_session->lastFabSummary = m_prevSum; m_session->setDfmMarkers(m_prevM);
    }
private:
    std::shared_ptr<TubeToolSession> m_session;
    std::vector<TubeDfmMarker> m_prevM, m_newM;
    QString m_prevTxt; DiagnosticSeverity m_prevSev = DiagnosticSeverity::Info;
    QString m_newTxt; DiagnosticSeverity m_newSev = DiagnosticSeverity::Info;
    QString m_prevSum;
};

} // namespace

// === WeldingJigTool ===

WeldingJigTool::WeldingJigTool(std::shared_ptr<TubeToolSession> session)
    : m_session(std::move(session)) { refreshMemberChoices(); }

CommandDescriptor WeldingJigTool::descriptor() const
{
    return {
        QStringLiteral("tube.welding_jig"), QStringLiteral("Welding Jig"), WorkflowTab::TubeFrame,
        QStringLiteral("Fabricate"), QStringLiteral("crop_box"), QString(),
        QStringLiteral("Generate 3D-printable FDM welding alignment jig and export fine STL"), false
    };
}

void WeldingJigTool::refreshMemberChoices()
{
    m_memberIds.clear(); m_memberLabels.clear();
    if (!m_session) return;
    for (const auto& m : m_session->assembly.members()) {
        m_memberIds.push_back(m.id);
        m_memberLabels.append(m_session->formatMemberChoiceLabel(m));
    }
    if (m_memberIds.size() < 2) { m_tubeAId = m_memberIds.empty() ? -1 : m_memberIds.front(); m_tubeBId = -1; return; }
    const bool valid = m_session->assembly.member(m_tubeAId) && m_session->assembly.member(m_tubeBId) && m_tubeAId != m_tubeBId;
    if (!valid && !findIntersectingPair(m_session->assembly, false, m_tubeAId, m_tubeBId)) {
        m_tubeAId = m_memberIds[0]; m_tubeBId = m_memberIds[1];
    }
}

int WeldingJigTool::memberIndexForId(int id) const
{
    for (std::size_t i = 0; i < m_memberIds.size(); ++i) if (m_memberIds[i] == id) return static_cast<int>(i);
    return 0;
}

PropertySchema WeldingJigTool::propertySchema() const
{
    PropertySchema s;
    const QString mm = QStringLiteral("mm");
    const QStringList labels = m_memberLabels.isEmpty() ? QStringList{QStringLiteral("(No tubes in assembly)")} : m_memberLabels;
    s.addField(SegmentedToggleField{QStringLiteral("tubeAId"), QStringLiteral("Tube A"), labels, memberIndexForId(m_tubeAId)});
    s.addField(SegmentedToggleField{QStringLiteral("tubeBId"), QStringLiteral("Tube B"), labels, memberIndexForId(m_tubeBId)});
    s.addField(NumericExprField{QStringLiteral("armLengthMm"), QStringLiteral("Arm Length"), mm, 15.0, 150.0, 5.0, m_armLengthMm});
    s.addField(NumericExprField{QStringLiteral("wallThicknessMm"), QStringLiteral("Wall Thick"), mm, 3.0, 25.0, 1.0, m_wallThicknessMm});
    s.addField(NumericExprField{QStringLiteral("fdmClearanceMm"), QStringLiteral("FDM Clearance"), mm, 0.05, 1.5, 0.05, m_fdmClearanceMm});
    s.addField(NumericExprField{QStringLiteral("openSlotAngleDeg"), QStringLiteral("Release Slot"), QStringLiteral("deg"), 60.0, 160.0, 5.0, m_openSlotAngleDeg});
    s.addField(NumericExprField{QStringLiteral("meshDeflectionMm"), QStringLiteral("STL Deflection"), mm, 0.01, 0.50, 0.01, m_meshDeflectionMm});
    s.addField(CheckboxField{QStringLiteral("avoidAdjacentSolids"), QStringLiteral("Avoid Adjacent Gussets"), m_avoidAdjacentSolids});
    s.addField(LiveMetricBanner{QStringLiteral("status"), QStringLiteral("Welding Jig"), liveMetricSeverity(), liveMetricText()});
    return s;
}

void WeldingJigTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx; m_pickStep = 0; m_lastError.clear();
    refreshMemberChoices(); recomputePreview();
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(m_memberIds.size() < 2
            ? QStringLiteral("Add at least 2 intersecting tubes to build a 3D-printable Welding Jig")
            : QStringLiteral("Inspect amber jig preview and press OK to export atomic STL"));
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void WeldingJigTool::onEntityPicked(const PickHit& hit)
{
    if (!m_session || hit.entityId <= 0 || !m_session->assembly.member(hit.entityId)) return;
    m_lastError.clear();
    if ((m_pickStep % 2) == 0) {
        m_tubeAId = hit.entityId;
        if (m_tubeBId == m_tubeAId) { for (int id : m_memberIds) if (id != m_tubeAId) { m_tubeBId = id; break; } }
        ++m_pickStep;
    } else if (hit.entityId != m_tubeAId) { m_tubeBId = hit.entityId; ++m_pickStep; }
    recomputePreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void WeldingJigTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    m_lastError.clear();
    auto parseNum = [&](const QString& unit, double lo, double hi, double& dst, bool& validFlag) {
        bool ok = false;
        const double v = TubeToolSession::parseNumeric(value, unit, ok);
        validFlag = ok && v >= lo && v <= hi;
        if (ok) dst = v;
    };
    const QString mm = QStringLiteral("mm");
    if (key == QLatin1String("tubeAId")) { if (int id = m_session ? m_session->resolveMemberIdFromChoice(value, m_memberIds) : -1; id > 0) m_tubeAId = id; }
    else if (key == QLatin1String("tubeBId")) { if (int id = m_session ? m_session->resolveMemberIdFromChoice(value, m_memberIds) : -1; id > 0) m_tubeBId = id; }
    else if (key == QLatin1String("armLengthMm")) parseNum(mm, 15.0, 150.0, m_armLengthMm, m_armValid);
    else if (key == QLatin1String("wallThicknessMm")) parseNum(mm, 3.0, 25.0, m_wallThicknessMm, m_wallValid);
    else if (key == QLatin1String("fdmClearanceMm")) parseNum(mm, 0.05, 1.5, m_fdmClearanceMm, m_clearanceValid);
    else if (key == QLatin1String("openSlotAngleDeg")) parseNum(QStringLiteral("deg"), 60.0, 160.0, m_openSlotAngleDeg, m_slotAngleValid);
    else if (key == QLatin1String("meshDeflectionMm")) parseNum(mm, 0.01, 0.50, m_meshDeflectionMm, m_deflectionValid);
    else if (key == QLatin1String("avoidAdjacentSolids")) m_avoidAdjacentSolids = TubeToolSession::parseBool(value, m_avoidAdjacentSolids);
    else if (key == QLatin1String("exportPath")) { if (const auto* s = std::get_if<QString>(&value)) m_exportPath = s->trimmed(); return; }
    recomputePreview();
}

void WeldingJigTool::recomputePreview()
{
    m_previewJig = TubeCore::WeldingJigResult{};
    if (!m_session) return;
    const auto* tA = m_session->assembly.member(m_tubeAId);
    const auto* tB = m_session->assembly.member(m_tubeBId);
    if (!tA || !tB || tA->id == tB->id || !m_armValid || !m_wallValid || !m_clearanceValid || !m_slotAngleValid || !m_deflectionValid) {
        m_session->clearWeldingJigPreview(); return;
    }
    TubeCore::WeldingJigRequest req{m_armLengthMm, m_wallThicknessMm, m_fdmClearanceMm, m_openSlotAngleDeg, m_meshDeflectionMm, m_avoidAdjacentSolids, {}};
    if (m_avoidAdjacentSolids && m_session->partDocument) {
        for (const auto& b : m_session->partDocument->bodyRegistry().activeBodies()) {
            if (!b.shape.IsNull()) req.obstacleShapes.push_back(b.shape);
        }
    }
    m_previewJig = TubeCore::WeldingJigStlBuilder::buildJunctionJig(*tA, *tB, req);
    if (m_previewJig.success && !m_previewJig.jigShape.IsNull()) m_session->setWeldingJigPreview(m_previewJig.jigShape);
    else m_session->clearWeldingJigPreview();
}

ValidationSummary WeldingJigTool::validate() const
{
    if (!m_session || m_session->assembly.members().size() < 2) return ValidationSummary::error(QStringLiteral("ERR_NEED_TWO_TUBES"), QStringLiteral("Need >= 2 intersecting tubes to generate a Welding Jig."));
    const auto* tA = m_session->assembly.member(m_tubeAId);
    const auto* tB = m_session->assembly.member(m_tubeBId);
    if (!tA || !tB || tA->id == tB->id) return ValidationSummary::error(QStringLiteral("ERR_SELECT_DISTINCT"), QStringLiteral("Select 2 distinct tubes (Tube A and Tube B)."));
    if (!m_armValid || !m_wallValid || !m_clearanceValid || !m_slotAngleValid || !m_deflectionValid) return ValidationSummary::error(QStringLiteral("ERR_INVALID_JIG_PARAMS"), QStringLiteral("Check arm length, wall thickness, FDM clearance, slot angle, and deflection."));
    if (!m_previewJig.success || m_previewJig.jigShape.IsNull()) {
        return ValidationSummary::error(m_previewJig.errorCode.isEmpty() ? QStringLiteral("ERR_JIG_BUILD_FAILED") : m_previewJig.errorCode,
                                        m_previewJig.message.isEmpty() ? QStringLiteral("Selected tubes do not form a valid jig junction.") : m_previewJig.message);
    }
    return ValidationSummary::ok();
}

bool WeldingJigTool::isReadyToPreview() const { return validate().valid; }

std::unique_ptr<QUndoCommand> WeldingJigTool::commit()
{
    if (!isReadyToPreview() || !m_session) return nullptr;
    const auto* tA = m_session->assembly.member(m_tubeAId);
    const auto* tB = m_session->assembly.member(m_tubeBId);
    if (!tA || !tB) return nullptr;

    QString targetPath = m_exportPath;
    if (targetPath.isEmpty() && m_session->requestSaveStlPathCallback) {
        const QString suggested = QStringLiteral("WeldingJig_%1_%2.stl")
            .arg(sanitizeFilenamePart(tA->name()), sanitizeFilenamePart(tB->name()));
        targetPath = m_session->requestSaveStlPathCallback(suggested).trimmed();
    }
    if (targetPath.isEmpty()) {
        if (m_ctx.setPromptText) m_ctx.setPromptText(QStringLiteral("Welding Jig STL export cancelled"));
        return nullptr;
    }

    QString err;
    if (!TubeCore::WeldingJigStlBuilder::exportJigStl(m_previewJig.jigShape, targetPath, m_meshDeflectionMm, err)) {
        m_lastError = err.isEmpty() ? QStringLiteral("Failed to export Welding Jig STL.") : err;
        if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(ValidationSummary::error(QStringLiteral("ERR_JIG_EXPORT_FAILED"), m_lastError));
        return nullptr;
    }
    const QString summary = QStringLiteral("Welding Jig STL exported: %1 (%2 tris, +%3 mm FDM)")
        .arg(QFileInfo(targetPath).fileName()).arg(m_previewJig.triangleCount).arg(m_fdmClearanceMm, 0, 'f', 2);
    return std::make_unique<CommitWeldingJigCommand>(m_session, m_session->lastFabSummary, summary, summary);
}

void WeldingJigTool::onCancel() { if (m_session) m_session->clearWeldingJigPreview(); }

QString WeldingJigTool::liveMetricText() const
{
    if (!m_lastError.isEmpty()) return m_lastError;
    const ValidationSummary v = validate();
    if (!v.valid && !v.diagnostics.empty()) return v.diagnostics.front().message;
    return QStringLiteral("Jig Ready | %1 tris | FDM +%2 mm | Slot %3\u00B0 | Wall %4 mm")
        .arg(m_previewJig.triangleCount).arg(m_fdmClearanceMm, 0, 'f', 2).arg(m_openSlotAngleDeg, 0, 'f', 0).arg(m_wallThicknessMm, 0, 'f', 1);
}

DiagnosticSeverity WeldingJigTool::liveMetricSeverity() const
{
    return (m_lastError.isEmpty() && validate().valid) ? DiagnosticSeverity::Info : DiagnosticSeverity::Error;
}

std::vector<std::pair<QString, PropertyValue>> WeldingJigTool::syncedCardProperties() const
{
    return {{QStringLiteral("tubeAId"), memberIndexForId(m_tubeAId)}, {QStringLiteral("tubeBId"), memberIndexForId(m_tubeBId)}};
}

void WeldingJigTool::refreshFromAssembly() { m_lastError.clear(); refreshMemberChoices(); recomputePreview(); }

// === TubeDfmCheckTool ===

TubeDfmCheckTool::TubeDfmCheckTool(std::shared_ptr<TubeToolSession> session)
    : m_session(std::move(session)) { refreshMemberChoices(); }

CommandDescriptor TubeDfmCheckTool::descriptor() const
{
    return {
        QStringLiteral("tube.dfm_check"), QStringLiteral("DFM / TIG Check"), WorkflowTab::TubeFrame,
        QStringLiteral("Fabricate"), QStringLiteral("measure"), QString(),
        QStringLiteral("Check STL collision clearance map and 360-deg TIG torch weldability"), false
    };
}

void TubeDfmCheckTool::refreshMemberChoices()
{
    m_memberIds.clear(); m_memberLabels.clear();
    if (!m_session) return;
    for (const auto& m : m_session->assembly.members()) {
        m_memberIds.push_back(m.id);
        m_memberLabels.append(m_session->formatMemberChoiceLabel(m));
    }
    if (m_memberIds.size() < 2) { m_branchMemberId = m_memberIds.empty() ? -1 : m_memberIds.front(); m_headerMemberId = -1; return; }
    const bool valid = m_session->assembly.member(m_branchMemberId) && m_session->assembly.member(m_headerMemberId) && m_branchMemberId != m_headerMemberId;
    if (!valid && !findIntersectingPair(m_session->assembly, true, m_branchMemberId, m_headerMemberId)) {
        m_branchMemberId = m_memberIds.back(); m_headerMemberId = m_memberIds.front();
    }
}

int TubeDfmCheckTool::memberIndexForId(int id) const
{
    for (std::size_t i = 0; i < m_memberIds.size(); ++i) if (m_memberIds[i] == id) return static_cast<int>(i);
    return 0;
}

PropertySchema TubeDfmCheckTool::propertySchema() const
{
    PropertySchema s;
    const QString mm = QStringLiteral("mm");
    const QStringList labels = m_memberLabels.isEmpty() ? QStringList{QStringLiteral("(No tubes in assembly)")} : m_memberLabels;
    s.addField(CheckboxField{QStringLiteral("checkStlCollision"), QStringLiteral("STL Collision Map"), m_checkStlCollision});
    s.addField(NumericExprField{QStringLiteral("sampleStepMm"), QStringLiteral("Sample Step"), mm, 1.0, 20.0, 1.0, m_sampleStepMm});
    s.addField(NumericExprField{QStringLiteral("tightThresholdMm"), QStringLiteral("Tight Limit"), mm, 0.5, 50.0, 0.5, m_tightThresholdMm});
    s.addField(CheckboxField{QStringLiteral("checkTigTorch"), QStringLiteral("TIG Torch (24-pt)"), m_checkTigTorch});
    s.addField(SegmentedToggleField{QStringLiteral("branchMemberId"), QStringLiteral("TIG Branch"), labels, memberIndexForId(m_branchMemberId)});
    s.addField(SegmentedToggleField{QStringLiteral("headerMemberId"), QStringLiteral("TIG Header"), labels, memberIndexForId(m_headerMemberId)});
    // F10: Empty banner label eliminates "DFM / TIG: DFM ALERT:" duplication while preserving liveMetricText() contract
    s.addField(LiveMetricBanner{QStringLiteral("status"), QString(), liveMetricSeverity(), liveMetricText()});
    return s;
}

void TubeDfmCheckTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx; m_pickStep = 0; m_lastError.clear();
    if (m_session) {
        m_prevMarkers = m_session->dfmMarkers;
        m_prevDfmText = m_session->lastDfmStatusText;
        m_prevDfmSeverity = m_session->lastDfmSeverity;
    }
    refreshMemberChoices(); recomputeDfm();
    if (m_ctx.setPromptText) m_ctx.setPromptText(QStringLiteral("DFM / TIG Check live — press OK to keep overlay markers or Esc to clear"));
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void TubeDfmCheckTool::onEntityPicked(const PickHit& hit)
{
    if (!m_session || hit.entityId <= 0 || !m_session->assembly.member(hit.entityId)) return;
    if ((m_pickStep % 2) == 0) {
        m_branchMemberId = hit.entityId;
        if (m_headerMemberId == m_branchMemberId) { for (int id : m_memberIds) if (id != m_branchMemberId) { m_headerMemberId = id; break; } }
        ++m_pickStep;
    } else if (hit.entityId != m_branchMemberId) { m_headerMemberId = hit.entityId; ++m_pickStep; }
    recomputeDfm();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void TubeDfmCheckTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    m_lastError.clear();
    bool ok = false;
    if (key == QLatin1String("checkStlCollision")) m_checkStlCollision = TubeToolSession::parseBool(value, m_checkStlCollision);
    else if (key == QLatin1String("sampleStepMm")) { const double v = TubeToolSession::parseNumeric(value, QStringLiteral("mm"), ok); m_stepValid = ok && v >= 0.5 && v <= 20.0; if (ok) m_sampleStepMm = v; }
    else if (key == QLatin1String("tightThresholdMm")) { const double v = TubeToolSession::parseNumeric(value, QStringLiteral("mm"), ok); m_tightValid = ok && v >= 0.0 && v <= 50.0; if (ok) m_tightThresholdMm = v; }
    else if (key == QLatin1String("checkTigTorch")) m_checkTigTorch = TubeToolSession::parseBool(value, m_checkTigTorch);
    else if (key == QLatin1String("branchMemberId")) { if (int id = m_session ? m_session->resolveMemberIdFromChoice(value, m_memberIds) : -1; id > 0) m_branchMemberId = id; }
    else if (key == QLatin1String("headerMemberId")) { if (int id = m_session ? m_session->resolveMemberIdFromChoice(value, m_memberIds) : -1; id > 0) m_headerMemberId = id; }
    recomputeDfm();
}

void TubeDfmCheckTool::recomputeDfm()
{
    m_stlReport = {}; m_tigReport = {}; m_computedMarkers.clear(); m_hasAnyShapes = false; m_hasStlScan = false;
    if (!m_session || !m_stepValid || !m_tightValid) return;

    std::vector<TopoDS_Shape> allShapes;
    for (const auto& m : m_session->assembly.members()) if (!m.activeShape().IsNull()) allShapes.push_back(m.activeShape());
    if (m_session->partDocument) {
        for (const auto& b : m_session->partDocument->bodyRegistry().activeBodies()) if (!b.shape.IsNull()) allShapes.push_back(b.shape);
    }
    m_hasAnyShapes = !allShapes.empty();

    TubeCore::StlClearanceContext stlCtx;
    if (const auto& scan = m_session->scanState; scan && scan->hasRawMesh() && scan->bvh && !scan->bvh->empty() && scan->transform.isValid()) {
        stlCtx.rawMesh = scan->rawMesh; stlCtx.bvh = scan->bvh; stlCtx.transform = scan->transform;
        if (scan->cropActive && scan->cropBox.valid) stlCtx.cropBox = scan->cropBox;
        if (!scan->hiddenTriangleFlags.empty()) stlCtx.hiddenFlags = std::make_shared<const std::vector<uint8_t>>(scan->hiddenTriangleFlags);
    }
    m_hasStlScan = stlCtx.isValid();

    if (m_checkStlCollision && m_hasStlScan && m_hasAnyShapes) {
        m_stlReport = TubeCore::StlCollisionClearanceMap::evaluate(allShapes, stlCtx, m_sampleStepMm, m_tightThresholdMm);
        if (m_stlReport.valid) {
            std::vector<const TubeCore::ClearanceSamplePoint*> safePts;
            for (const auto& sp : m_stlReport.samples) {
                if (sp.severity == TubeCore::ClearanceSeverity::Collision) m_computedMarkers.push_back({sp.worldPosition, 2, false});
                else if (sp.severity == TubeCore::ClearanceSeverity::Tight) m_computedMarkers.push_back({sp.worldPosition, 1, false});
                else safePts.push_back(&sp);
            }
            const std::size_t stride = std::max<std::size_t>(1, (safePts.size() + kMaxSafeStlMarkers - 1) / kMaxSafeStlMarkers);
            for (std::size_t i = 0; i < safePts.size(); i += stride) m_computedMarkers.push_back({safePts[i]->worldPosition, 0, false});
        }
    }

    if (m_checkTigTorch) {
        const auto* branch = m_session->assembly.member(m_branchMemberId);
        const auto* header = m_session->assembly.member(m_headerMemberId);
        if (branch && header && branch->id != header->id) {
            std::vector<TopoDS_Shape> obstacles;
            for (const auto& m : m_session->assembly.members()) {
                if (m.id != branch->id && m.id != header->id && !m.activeShape().IsNull()) obstacles.push_back(m.activeShape());
            }
            if (m_session->partDocument) {
                for (const auto& b : m_session->partDocument->bodyRegistry().activeBodies()) if (!b.shape.IsNull()) obstacles.push_back(b.shape);
            }
            m_tigReport = TubeCore::TigTorchClearanceChecker::checkJunction(*branch, *header, m_hasStlScan ? &stlCtx : nullptr, obstacles, TubeCore::TigTorchSpec{});
            if (m_tigReport.valid) {
                for (const auto& pt : m_tigReport.points) m_computedMarkers.push_back({pt.weldPosition, pt.accessible ? 0 : 2, true});
            }
        }
    }
    m_session->setDfmMarkers(m_computedMarkers);
}

ValidationSummary TubeDfmCheckTool::validate() const
{
    if (!m_stepValid || !m_tightValid) return ValidationSummary::error(QStringLiteral("ERR_INVALID_DFM_PARAMS"), QStringLiteral("Sample step must be in [0.5, 20] mm and tight limit >= 0 mm."));
    return ValidationSummary::ok();
}

bool TubeDfmCheckTool::isReadyToPreview() const { return validate().valid; }

std::unique_ptr<QUndoCommand> TubeDfmCheckTool::commit()
{
    if (!isReadyToPreview() || !m_session) return nullptr;
    return std::make_unique<PinDfmResultCommand>(
        m_session, m_prevMarkers, m_computedMarkers, m_prevDfmText, m_prevDfmSeverity,
        liveMetricText(), liveMetricSeverity(), m_session->lastFabSummary, QStringLiteral("Pin DFM / TIG Check"));
}

void TubeDfmCheckTool::onCancel()
{
    if (!m_session) return;
    m_session->lastDfmStatusText = m_prevDfmText;
    m_session->lastDfmSeverity = m_prevDfmSeverity;
    m_session->setDfmMarkers(m_prevMarkers);
}

QString TubeDfmCheckTool::liveMetricText() const
{
    if (!m_lastError.isEmpty()) return m_lastError;
    if (!m_stepValid || !m_tightValid) return QStringLiteral("Check sample step [0.5..20] mm and tight limit");
    if (!m_hasAnyShapes) {
        return m_hasStlScan ? QStringLiteral("Scan ready — build tubes or brackets to run STL & TIG DFM check")
                            : QStringLiteral("Build tubes (and import STL scan) to run DFM / TIG check");
    }
    const bool hasAlert = (m_stlReport.valid && m_stlReport.collisionCount > 0) || (m_tigReport.valid && m_tigReport.blockedCount > 0);
    const bool hasTight = !hasAlert && (m_stlReport.valid && m_stlReport.tightCount > 0);
    QStringList parts;
    if (m_checkStlCollision) {
        if (m_stlReport.valid) {
            const QString sign = (m_stlReport.minClearanceMm >= 0.0) ? QStringLiteral("+") : QString();
            if (m_stlReport.collisionCount > 0) parts.append(QStringLiteral("STL %1%2 mm (%3 hits)").arg(sign).arg(m_stlReport.minClearanceMm, 0, 'f', 1).arg(m_stlReport.collisionCount));
            else if (m_stlReport.tightCount > 0) parts.append(QStringLiteral("Min STL %1%2 mm (%3 tight)").arg(sign).arg(m_stlReport.minClearanceMm, 0, 'f', 1).arg(m_stlReport.tightCount));
            else parts.append(QStringLiteral("Min STL %1%2 mm").arg(sign).arg(m_stlReport.minClearanceMm, 0, 'f', 1));
        } else parts.append(m_hasStlScan ? QStringLiteral("STL N/A") : QStringLiteral("No STL scan"));
    }
    if (m_checkTigTorch) {
        if (m_tigReport.valid) {
            if (m_tigReport.blockedCount > 0) parts.append(QStringLiteral("TIG %1/%2 (%3 blocked)").arg(m_tigReport.accessibleCount).arg(m_tigReport.totalPoints).arg(m_tigReport.blockedCount));
            else parts.append(QStringLiteral("TIG %1/%2 accessible").arg(m_tigReport.accessibleCount).arg(m_tigReport.totalPoints));
        } else if (m_memberIds.size() >= 2) parts.append(QStringLiteral("TIG: select intersecting pair"));
    }
    const QString prefix = hasAlert ? QStringLiteral("DFM ALERT: ") : (hasTight ? QStringLiteral("DFM TIGHT: ") : QStringLiteral("DFM CLEAR: "));
    return prefix + parts.join(QStringLiteral(" | "));
}

DiagnosticSeverity TubeDfmCheckTool::liveMetricSeverity() const
{
    if (!m_lastError.isEmpty() || !m_stepValid || !m_tightValid) return DiagnosticSeverity::Error;
    if ((m_stlReport.valid && m_stlReport.collisionCount > 0) || (m_tigReport.valid && m_tigReport.blockedCount > 0)) return DiagnosticSeverity::Error;
    if (m_stlReport.valid && m_stlReport.tightCount > 0) return DiagnosticSeverity::Warning;
    return DiagnosticSeverity::Info;
}

std::vector<std::pair<QString, PropertyValue>> TubeDfmCheckTool::syncedCardProperties() const
{
    return {{QStringLiteral("branchMemberId"), memberIndexForId(m_branchMemberId)}, {QStringLiteral("headerMemberId"), memberIndexForId(m_headerMemberId)}};
}

void TubeDfmCheckTool::refreshFromAssembly() { m_lastError.clear(); refreshMemberChoices(); recomputeDfm(); }

} // namespace TubeCAD::App
