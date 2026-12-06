// libs/TubeCAD.App/tools/tube/TubeMemberTools.cpp
#include "TubeMemberTools.h"

#include <TubeCAD/TubeCore/TubeSolidBuilder.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace TubeCAD::App {

namespace {

const QStringList kRoleOptions = {
    QStringLiteral("MainHoop"), QStringLiteral("APillarHalo"), QStringLiteral("DoorBar"),
    QStringLiteral("CrossBar"), QStringLiteral("GussetBrace"), QStringLiteral("Custom")
};

const QStringList kBentPresetOptions = {
    QStringLiteral("Custom 3-Bend Hoop"),
    QStringLiteral("U-Hoop (2-Bend)"),
    QStringLiteral("Short-Clamp Test (40mm)")
};

class AddBentTubeCommand : public QUndoCommand {
public:
    AddBentTubeCommand(std::shared_ptr<TubeToolSession> s, TubeCore::BentTubeSpec spec, const QString& text)
        : QUndoCommand(text), m_session(std::move(s)), m_spec(std::move(spec)) {}
    void redo() override {
        if (!m_session) return;
        TubeCore::BentTubeSpec run = m_spec;
        if (m_memberId > 0) run.id = m_memberId;
        m_memberId = m_session->assembly.addBentTube(run);
        m_session->clearViolationHighlights();
        m_session->notifyAssemblyChanged();
    }
    void undo() override {
        if (!m_session || m_memberId <= 0) return;
        m_session->assembly.removeMember(m_memberId);
        m_session->clearViolationHighlights();
        m_session->notifyAssemblyChanged();
    }
private:
    std::shared_ptr<TubeToolSession> m_session;
    TubeCore::BentTubeSpec m_spec;
    int m_memberId = -1;
};

class UpdateBentTubeCommand : public QUndoCommand {
public:
    UpdateBentTubeCommand(std::shared_ptr<TubeToolSession> s, int memberId,
                          TubeCore::BentTubeSpec oldSpec, TubeCore::BentTubeSpec newSpec)
        : QUndoCommand(QStringLiteral("Edit Bent Tube %1").arg(newSpec.name))
        , m_session(std::move(s)), m_memberId(memberId)
        , m_oldSpec(std::move(oldSpec)), m_newSpec(std::move(newSpec)) {}
    void redo() override {
        if (!m_session) return;
        m_session->assembly.updateBentTube(m_memberId, m_newSpec);
        m_session->clearViolationHighlights();
        m_session->notifyAssemblyChanged();
    }
    void undo() override {
        if (!m_session) return;
        m_session->assembly.updateBentTube(m_memberId, m_oldSpec);
        m_session->clearViolationHighlights();
        m_session->notifyAssemblyChanged();
    }
private:
    std::shared_ptr<TubeToolSession> m_session;
    int m_memberId = -1;
    TubeCore::BentTubeSpec m_oldSpec;
    TubeCore::BentTubeSpec m_newSpec;
};

QString formatDieOption(const TubeCore::BendingDieSpec& die)
{
    return QStringLiteral("\u00D8%1\u00D7%2 (CLR %3, MinClamp %4)")
        .arg(die.outerDiameterMm, 0, 'f', 1).arg(die.wallThicknessMm, 0, 'f', 1)
        .arg(die.clrMm, 0, 'f', 0).arg(die.minClampLengthMm, 0, 'f', 0);
}

} // namespace

BentTubeTool::BentTubeTool(std::shared_ptr<TubeToolSession> session)
    : m_session(std::move(session))
{
    int preferredIdx = 0;
    if (m_session) {
        const auto& dies = m_session->dieCatalog.allDies();
        for (std::size_t i = 0; i < dies.size(); ++i) {
            if (dies[i].id == QLatin1String("die_38x2_5")) { preferredIdx = static_cast<int>(i); break; }
        }
    }
    applyDieByIndex(preferredIdx);
    recomputeValidation();
}

CommandDescriptor BentTubeTool::descriptor() const
{
    return {
        QStringLiteral("tube.bent_tube"),
        m_editingMemberId > 0 ? QStringLiteral("Edit Bent Tube") : QStringLiteral("Bent Tube"),
        WorkflowTab::TubeFrame, QStringLiteral("Tube"), QStringLiteral("tube_route"), QString(),
        QStringLiteral("Create CNC bent tube from CLR die catalog with live Min Clamp check"), false
    };
}

QStringList BentTubeTool::dieChoiceLabels() const
{
    QStringList labels;
    if (m_session) {
        for (const auto& die : m_session->dieCatalog.allDies()) labels.append(formatDieOption(die));
    }
    if (labels.isEmpty()) labels.append(QStringLiteral("\u00D838.1\u00D72.5 (CLR 114, MinClamp 65)"));
    return labels;
}

PropertySchema BentTubeTool::propertySchema() const
{
    PropertySchema s;
    const QString mm = QStringLiteral("mm");
    const QString tabMain = QStringLiteral("Tube & Path");
    const QString tabDims = QStringLiteral("Dimensions & YBC");

    s.addField(SegmentedToggleField{QStringLiteral("dieId"), QStringLiteral("Die"), dieChoiceLabels(), m_dieIndex, tabMain});
    s.addField(SegmentedToggleField{QStringLiteral("role"), QStringLiteral("Role"), kRoleOptions, TubeToolSession::indexFromRole(m_role), tabMain});
    s.addField(SegmentedToggleField{QStringLiteral("presetOrPoints"), QStringLiteral("Profile"), kBentPresetOptions, m_presetIndex, tabMain});
    s.addField(NumericExprField{QStringLiteral("customClrMm"), QStringLiteral("CLR"), mm, 5.0, 5000.0, 5.0, m_clrMm, tabMain});
    s.addField(NumericExprField{QStringLiteral("customMinClampMm"), QStringLiteral("Min Clamp"), mm, 0.0, 2000.0, 5.0, m_minClampLengthMm, tabMain});

    s.addField(NumericExprField{QStringLiteral("widthMm"), QStringLiteral("Width"), mm, 10.0, 10000.0, 10.0, m_widthMm, tabDims});
    s.addField(NumericExprField{QStringLiteral("heightMm"), QStringLiteral("Height"), mm, 10.0, 10000.0, 10.0, m_heightMm, tabDims});
    s.addField(NumericExprField{QStringLiteral("legLengthMm"), QStringLiteral("Leg Len"), mm, 10.0, 10000.0, 10.0, m_legLengthMm, tabDims});
    s.addField(NumericExprField{QStringLiteral("midFlatMm"), QStringLiteral("Mid Flat"), mm, 10.0, 10000.0, 10.0, m_midFlatMm, tabDims});
    s.addField(LiveMetricBanner{QStringLiteral("status"), QStringLiteral("DFM"), liveMetricSeverity(), liveMetricText()});
    return s;
}

void BentTubeTool::enterEditMode(int memberId, const TubeCore::BentTubeSpec& spec)
{
    m_editingMemberId = memberId;
    m_editingName = spec.name;
    m_role = spec.role;
    m_dieId = spec.dieId;
    m_outerDiameterMm = spec.outerDiameterMm;
    m_wallThicknessMm = spec.wallThicknessMm;
    m_clrMm = spec.clrMm;
    m_minClampLengthMm = spec.minClampLengthMm;
    m_maxBendAngleDeg = spec.maxBendAngleDeg;
    m_pickedPoints = spec.piPoints;
    m_dimsValid = true;
    m_clrValid = true;
    m_minClampValid = true;
    if (m_session) {
        const auto& dies = m_session->dieCatalog.allDies();
        for (std::size_t i = 0; i < dies.size(); ++i) {
            if (dies[i].id == spec.dieId) { m_dieIndex = static_cast<int>(i); break; }
        }
    }
    recomputeValidation();
}

void BentTubeTool::resetEditState()
{
    m_editingMemberId = -1;
    m_editingName.clear();
}

void BentTubeTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    recomputeValidation();
    if (m_ctx.setPromptText) m_ctx.setPromptText(QStringLiteral("Select CLR die & hoop dimensions (or click 3D PI points), then press OK"));
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

void BentTubeTool::onEntityPicked(const PickHit& hit)
{
    const Eigen::Vector3d pt(hit.worldX, hit.worldY, hit.worldZ);
    if (!pt.allFinite() || (!m_pickedPoints.empty() && (pt - m_pickedPoints.back()).norm() < 1.0)) return;
    m_pickedPoints.push_back(pt);
    recomputeValidation();
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(QStringLiteral("Bent Tube: %1 PI point(s) picked — click more or press OK").arg(static_cast<int>(m_pickedPoints.size())));
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

void BentTubeTool::applyDieByIndex(int index)
{
    if (!m_session || m_session->dieCatalog.allDies().empty()) return;
    const auto& dies = m_session->dieCatalog.allDies();
    const int clamped = std::clamp(index, 0, static_cast<int>(dies.size()) - 1);
    const auto& die = dies[static_cast<std::size_t>(clamped)];
    m_dieIndex = clamped; m_dieId = die.id;
    m_outerDiameterMm = die.outerDiameterMm; m_wallThicknessMm = die.wallThicknessMm;
    m_clrMm = die.clrMm; m_minClampLengthMm = die.minClampLengthMm; m_maxBendAngleDeg = die.maxBendAngleDeg;
    m_clrValid = true; m_minClampValid = true;
}

void BentTubeTool::applyPresetDefaults(int presetIndex)
{
    m_presetIndex = std::clamp(presetIndex, 0, static_cast<int>(kBentPresetOptions.size()) - 1);
    m_pickedPoints.clear(); m_dimsValid = true;
    const double safeLeg = std::max(300.0, m_clrMm + m_minClampLengthMm + 50.0);
    const double safeSpan = std::max(400.0, 2.0 * m_clrMm + m_minClampLengthMm + 50.0);
    if (m_presetIndex == 2) {
        m_legLengthMm = safeLeg; m_widthMm = safeSpan; m_midFlatMm = 2.0 * m_clrMm + 40.0; m_heightMm = safeLeg;
    } else if (m_presetIndex == 1) {
        m_widthMm = safeSpan + 30.0; m_heightMm = std::max(400.0, safeLeg + 30.0);
    } else {
        m_legLengthMm = safeLeg; m_widthMm = safeSpan; m_midFlatMm = safeSpan; m_heightMm = safeLeg;
    }
}

void BentTubeTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    const QString mm = QStringLiteral("mm");
    auto updateDim = [&](double& target) {
        bool ok = false;
        const double v = TubeToolSession::parseNumeric(value, mm, ok);
        if (ok) target = v;
        m_dimsValid = ok && m_widthMm >= 10.0 && m_heightMm >= 10.0 && m_legLengthMm >= 10.0 && m_midFlatMm >= 10.0;
    };

    if (key == QLatin1String("dieId") && m_session) {
        const auto& dies = m_session->dieCatalog.allDies();
        int chosen = -1;
        if (const auto* idx = std::get_if<int>(&value)) chosen = *idx;
        else if (const auto* text = std::get_if<QString>(&value)) {
            const QString trimmed = text->trimmed();
            for (std::size_t i = 0; i < dies.size(); ++i) {
                if (dies[i].id.compare(trimmed, Qt::CaseInsensitive) == 0 ||
                    dies[i].name.compare(trimmed, Qt::CaseInsensitive) == 0 ||
                    formatDieOption(dies[i]).compare(trimmed, Qt::CaseInsensitive) == 0) {
                    chosen = static_cast<int>(i); break;
                }
            }
        }
        if (chosen >= 0 && chosen < static_cast<int>(dies.size())) applyDieByIndex(chosen);
    } else if (key == QLatin1String("role")) {
        if (const int idx = TubeToolSession::parseChoiceIndex(value, kRoleOptions); idx >= 0) m_role = TubeToolSession::roleFromIndex(idx);
    } else if (key == QLatin1String("presetOrPoints")) {
        if (const int idx = TubeToolSession::parseChoiceIndex(value, kBentPresetOptions); idx >= 0) applyPresetDefaults(idx);
    } else if (key == QLatin1String("widthMm"))     { updateDim(m_widthMm);
    } else if (key == QLatin1String("heightMm"))    { updateDim(m_heightMm);
    } else if (key == QLatin1String("legLengthMm")) { updateDim(m_legLengthMm);
    } else if (key == QLatin1String("midFlatMm"))   { updateDim(m_midFlatMm);
    } else if (key == QLatin1String("customClrMm")) {
        bool ok = false;
        const double v = TubeToolSession::parseNumeric(value, mm, ok);
        m_clrValid = ok && v > 0.5 * m_outerDiameterMm;
        if (ok) m_clrMm = v;
    } else if (key == QLatin1String("customMinClampMm")) {
        bool ok = false;
        const double v = TubeToolSession::parseNumeric(value, mm, ok);
        m_minClampValid = ok && v >= 0.0;
        if (ok) m_minClampLengthMm = v;
    }

    recomputeValidation();
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

TubeCore::BentTubeSpec BentTubeTool::buildSpec() const
{
    TubeCore::BentTubeSpec spec;
    spec.role = m_role; spec.dieId = m_dieId;
    spec.outerDiameterMm = m_outerDiameterMm; spec.wallThicknessMm = m_wallThicknessMm;
    spec.clrMm = m_clrMm; spec.minClampLengthMm = m_minClampLengthMm; spec.maxBendAngleDeg = m_maxBendAngleDeg;
    if (m_editingMemberId > 0 && !m_editingName.isEmpty()) {
        spec.id = m_editingMemberId;
        spec.name = m_editingName;
    } else {
        const int nextNum = m_session ? (static_cast<int>(m_session->assembly.members().size()) + 1) : 1;
        spec.name = QStringLiteral("%1_%2").arg(kRoleOptions[TubeToolSession::indexFromRole(m_role)]).arg(nextNum);
    }

    if (m_pickedPoints.size() >= 2) { spec.piPoints = m_pickedPoints; return spec; }
    if (m_presetIndex == 1) {
        const double halfW = 0.5 * m_widthMm;
        spec.piPoints = {{-halfW, 0.0, 0.0}, {-halfW, 0.0, m_heightMm}, {halfW, 0.0, m_heightMm}, {halfW, 0.0, 0.0}};
        return spec;
    }
    const double zMid = m_legLengthMm - m_midFlatMm;
    spec.piPoints = {{0.0, 0.0, 0.0}, {0.0, 0.0, m_legLengthMm}, {m_widthMm, 0.0, m_legLengthMm},
                     {m_widthMm, 0.0, zMid}, {m_widthMm + m_heightMm, 0.0, zMid}};
    return spec;
}

void BentTubeTool::recomputeValidation()
{
    m_lastReport = TubeCore::BentTubeValidator::validate(buildSpec());
    updateHighlightsFromReport();
}

void BentTubeTool::updateHighlightsFromReport()
{
    if (!m_session) return;
    std::vector<TubeHighlightSegment> highlights;
    const double hlRadius = 0.5 * m_outerDiameterMm + 2.0;

    if (m_lastReport.hasClampViolation) {
        for (int idx : m_lastReport.violatingSegmentIndices) {
            if (idx >= 0 && idx < static_cast<int>(m_lastReport.straightSegments.size())) {
                const auto& seg = m_lastReport.straightSegments[static_cast<std::size_t>(idx)];
                highlights.push_back({seg.pStart, seg.pEnd, hlRadius, true, QStringLiteral("ERR_MIN_CLAMP_VIOLATION Seg #%1").arg(idx)});
            }
        }
    } else if (!m_lastReport.valid && m_lastReport.errorCode == QLatin1String("ERR_BEND_OVERLAP")) {
        const TubeCore::BentTubeSpec spec = buildSpec();
        for (int idx : m_lastReport.violatingSegmentIndices) {
            if (idx >= 0 && static_cast<std::size_t>(idx + 1) < spec.piPoints.size()) {
                highlights.push_back({spec.piPoints[static_cast<std::size_t>(idx)],
                                      spec.piPoints[static_cast<std::size_t>(idx + 1)],
                                      hlRadius, true, QStringLiteral("ERR_BEND_OVERLAP Seg #%1").arg(idx)});
            }
        }
    }
    m_session->setViolationHighlights(std::move(highlights));
}

ValidationSummary BentTubeTool::validate() const
{
    if (!m_session) return ValidationSummary::error(QStringLiteral("ERR_NO_SESSION"), QStringLiteral("No active tube session."));
    if (!m_dimsValid || !m_clrValid || !m_minClampValid) {
        return ValidationSummary::error(QStringLiteral("ERR_INVALID_INPUT"), QStringLiteral("Check positive tube dimensions, CLR > OD/2, and Min Clamp >= 0."));
    }
    if (!m_lastReport.valid) return ValidationSummary::error(m_lastReport.errorCode, m_lastReport.message);
    ValidationSummary summary = ValidationSummary::ok();
    if (m_lastReport.hasClampViolation) {
        summary.addDiagnostic(DiagnosticSeverity::Warning, QStringLiteral("ERR_MIN_CLAMP_VIOLATION"), liveMetricText());
    }
    return summary;
}

bool BentTubeTool::isReadyToPreview() const { return m_session && m_dimsValid && m_clrValid && m_minClampValid && m_lastReport.valid; }

bool BentTubeTool::buildGhostPreview(TubeGhostPreviewData& out) const
{
    const TubeCore::BentTubeSpec spec = buildSpec();
    if (spec.piPoints.size() >= 2) out.centerlinePolylines.push_back(spec.piPoints);
    if (!isReadyToPreview()) return !out.centerlinePolylines.empty();
    TopoDS_Shape solid;
    QString err;
    if (TubeCore::TubeSolidBuilder::buildBentTubeHollowSolid(spec, m_lastReport, solid, err) && !solid.IsNull()) {
        out.primaryCyanShapes.push_back(solid);
    }
    return !out.primaryCyanShapes.empty() || !out.centerlinePolylines.empty();
}

std::unique_ptr<QUndoCommand> BentTubeTool::commit()
{
    if (!isReadyToPreview()) return nullptr;
    const TubeCore::BentTubeSpec spec = buildSpec();
    TopoDS_Shape probeSolid;
    QString buildErr;
    if (!TubeCore::TubeSolidBuilder::buildBentTubeHollowSolid(spec, m_lastReport, probeSolid, buildErr) || probeSolid.IsNull()) {
        if (m_ctx.setValidationSummary) {
            m_ctx.setValidationSummary(ValidationSummary::error(
                QStringLiteral("ERR_SOLID_BUILD_FAILED"),
                buildErr.isEmpty() ? QStringLiteral("Failed to build BentTube hollow solid.") : buildErr));
        }
        return nullptr;
    }
    if (m_editingMemberId > 0) {
        const auto* oldMember = m_session->assembly.member(m_editingMemberId);
        if (!oldMember || oldMember->kind != TubeCore::TubeMemberKind::BentTube) return nullptr;
        const int editId = m_editingMemberId;
        const TubeCore::BentTubeSpec oldSpec = oldMember->bentSpec;
        resetEditState();
        return std::make_unique<UpdateBentTubeCommand>(m_session, editId, oldSpec, spec);
    }
    return std::make_unique<AddBentTubeCommand>(m_session, spec, QStringLiteral("Add Bent Tube %1").arg(spec.name));
}

void BentTubeTool::onCancel()
{
    resetEditState();
    if (m_session) m_session->clearViolationHighlights();
}

QString BentTubeTool::liveMetricText() const
{
    if (!m_dimsValid || !m_clrValid || !m_minClampValid) return QStringLiteral("Invalid tube dimensions or CLR <= OD/2");
    if (!m_lastReport.valid) return QStringLiteral("%1: %2").arg(m_lastReport.errorCode, m_lastReport.message);
    if (m_lastReport.hasClampViolation && !m_lastReport.violatingSegmentIndices.empty()) {
        const int idx = m_lastReport.violatingSegmentIndices.front();
        const double len = (idx >= 0 && idx < static_cast<int>(m_lastReport.straightSegments.size()))
            ? m_lastReport.straightSegments[static_cast<std::size_t>(idx)].lengthMm : 0.0;
        return QStringLiteral("ERR_MIN_CLAMP_VIOLATION: Seg #%1 = %2 mm < %3 mm (red preview)")
            .arg(idx).arg(len, 0, 'f', 1).arg(m_minClampLengthMm, 0, 'f', 1);
    }
    double minSeg = std::numeric_limits<double>::infinity();
    for (const auto& seg : m_lastReport.straightSegments) minSeg = std::min(minSeg, seg.lengthMm);
    return QStringLiteral("Bendable: %1 bends | DevLen %2 mm | MinSeg %3 >= %4 mm")
        .arg(static_cast<int>(m_lastReport.bendArcs.size())).arg(m_lastReport.totalDevelopedLengthMm, 0, 'f', 0)
        .arg(std::isfinite(minSeg) ? minSeg : 0.0, 0, 'f', 0).arg(m_minClampLengthMm, 0, 'f', 0);
}

DiagnosticSeverity BentTubeTool::liveMetricSeverity() const
{
    return (!m_dimsValid || !m_clrValid || !m_minClampValid || !m_lastReport.valid || m_lastReport.hasClampViolation)
        ? DiagnosticSeverity::Error : DiagnosticSeverity::Info;
}

std::vector<std::pair<QString, PropertyValue>> BentTubeTool::syncedCardProperties() const
{
    return {{QStringLiteral("widthMm"), m_widthMm}, {QStringLiteral("heightMm"), m_heightMm},
            {QStringLiteral("legLengthMm"), m_legLengthMm}, {QStringLiteral("midFlatMm"), m_midFlatMm},
            {QStringLiteral("customClrMm"), m_clrMm}, {QStringLiteral("customMinClampMm"), m_minClampLengthMm}};
}

} // namespace TubeCAD::App
