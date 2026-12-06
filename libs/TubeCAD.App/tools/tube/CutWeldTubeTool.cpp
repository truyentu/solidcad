// libs/TubeCAD.App/tools/tube/CutWeldTubeTool.cpp
#include "CutWeldTubeTool.h"

#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/TubeCore/TubeSolidBuilder.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace TubeCAD::App {

namespace {

const QStringList kRoleOptions = {
    QStringLiteral("MainHoop"), QStringLiteral("APillarHalo"), QStringLiteral("DoorBar"),
    QStringLiteral("CrossBar"), QStringLiteral("GussetBrace"), QStringLiteral("Custom")
};

const QStringList kInputModeOptions = {
    QStringLiteral("Pick Points"), QStringLiteral("Sketch Chain")
};

const QStringList kCornerOptions = {
    QStringLiteral("Miter"), QStringLiteral("Butt 1"), QStringLiteral("Butt 2")
};

const QStringList kProfileOptions = {
    QStringLiteral("Round CHS"), QStringLiteral("Square SHS"), QStringLiteral("Rect RHS")
};

const QStringList kAlignOptions = {
    QStringLiteral("Center"), QStringLiteral("Top Flush"), QStringLiteral("Bottom Flush"),
    QStringLiteral("Left Flush"), QStringLiteral("Right Flush")
};

class AddCutWeldTubeCommand : public QUndoCommand {
public:
    AddCutWeldTubeCommand(std::shared_ptr<TubeToolSession> s, TubeCore::CutWeldMemberSpec spec, const QString& text)
        : QUndoCommand(text), m_session(std::move(s)), m_spec(std::move(spec)) {}
    void redo() override {
        if (!m_session) return;
        TubeCore::CutWeldMemberSpec run = m_spec;
        if (m_memberId > 0) run.id = m_memberId;
        m_memberId = m_session->assembly.addCutWeldMember(run);
        m_session->notifyAssemblyChanged();
    }
    void undo() override {
        if (!m_session || m_memberId <= 0) return;
        m_session->assembly.removeMember(m_memberId);
        m_session->notifyAssemblyChanged();
    }
private:
    std::shared_ptr<TubeToolSession> m_session;
    TubeCore::CutWeldMemberSpec m_spec;
    int m_memberId = -1;
};

class UpdateCutWeldTubeCommand : public QUndoCommand {
public:
    UpdateCutWeldTubeCommand(std::shared_ptr<TubeToolSession> s, int memberId,
                             TubeCore::CutWeldMemberSpec oldSpec, TubeCore::CutWeldMemberSpec newSpec)
        : QUndoCommand(QStringLiteral("Edit Cut-Weld Tube %1").arg(newSpec.name))
        , m_session(std::move(s)), m_memberId(memberId)
        , m_oldSpec(std::move(oldSpec)), m_newSpec(std::move(newSpec)) {}
    void redo() override {
        if (!m_session) return;
        m_session->assembly.updateCutWeldMember(m_memberId, m_newSpec);
        m_session->notifyAssemblyChanged();
    }
    void undo() override {
        if (!m_session) return;
        m_session->assembly.updateCutWeldMember(m_memberId, m_oldSpec);
        m_session->notifyAssemblyChanged();
    }
private:
    std::shared_ptr<TubeToolSession> m_session;
    int m_memberId = -1;
    TubeCore::CutWeldMemberSpec m_oldSpec;
    TubeCore::CutWeldMemberSpec m_newSpec;
};

class AddCutWeldGroupCommand : public QUndoCommand {
public:
    AddCutWeldGroupCommand(std::shared_ptr<TubeToolSession> s,
                           std::vector<TubeCore::StructuralMemberResult> results,
                           const QString& text)
        : QUndoCommand(text), m_session(std::move(s)), m_results(std::move(results)) {}
    void redo() override {
        if (!m_session) return;
        const bool firstRun = m_memberIds.empty();
        if (firstRun) m_memberIds.resize(m_results.size(), -1);
        for (std::size_t i = 0; i < m_results.size(); ++i) {
            TubeCore::CutWeldMemberSpec spec = m_results[i].spec;
            if (m_memberIds[i] > 0) spec.id = m_memberIds[i];
            const int id = m_session->assembly.addCutWeldMember(spec);
            m_memberIds[i] = id;
            if (id > 0 && m_results[i].wasTrimmed && !m_results[i].trimmedShape.IsNull()) {
                m_session->assembly.setNotchedShape(id, m_results[i].trimmedShape);
            }
        }
        m_session->notifyAssemblyChanged();
    }
    void undo() override {
        if (!m_session) return;
        for (auto it = m_memberIds.rbegin(); it != m_memberIds.rend(); ++it) {
            if (*it > 0) m_session->assembly.removeMember(*it);
        }
        m_session->notifyAssemblyChanged();
    }
private:
    std::shared_ptr<TubeToolSession> m_session;
    std::vector<TubeCore::StructuralMemberResult> m_results;
    std::vector<int> m_memberIds;
};

} // namespace

CutWeldTubeTool::CutWeldTubeTool(std::shared_ptr<TubeToolSession> session)
    : m_session(std::move(session))
{}

CommandDescriptor CutWeldTubeTool::descriptor() const
{
    return {
        QStringLiteral("tube.cut_weld"),
        m_editingMemberId > 0 ? QStringLiteral("Edit Cut-Weld") : QStringLiteral("Cut-Weld Member"),
        WorkflowTab::TubeFrame, QStringLiteral("Tube"), QStringLiteral("cut_weld"), QString(),
        QStringLiteral("Create straight Round CHS or Square/Rect SHS/RHS cut-and-weld member (no CLR/YBC)"), false
    };
}

PropertySchema CutWeldTubeTool::propertySchema() const
{
    PropertySchema s;
    const QString mm = QStringLiteral("mm");
    const QString deg = QStringLiteral("deg");
    const QString tabMain = QStringLiteral("Member & Profile");
    const QString tabCoords = QStringLiteral("Coordinates");

    s.addField(SegmentedToggleField{QStringLiteral("inputMode"), QStringLiteral("Input"), kInputModeOptions, m_inputMode, tabMain});
    if (m_inputMode == 1) {
        s.addField(SegmentedToggleField{QStringLiteral("cornerMode"), QStringLiteral("Corner"), kCornerOptions, static_cast<int>(m_cornerMode), tabMain});
    }
    s.addField(SegmentedToggleField{QStringLiteral("sectionProfile"), QStringLiteral("Section"), kProfileOptions, static_cast<int>(m_sectionProfile), tabMain});
    if (m_sectionProfile == TubeCore::TubeSectionProfile::RoundChs) {
        s.addField(NumericExprField{QStringLiteral("odMm"), QStringLiteral("OD"), mm, 5.0, 500.0, 1.0, m_odMm, tabMain});
    } else if (m_sectionProfile == TubeCore::TubeSectionProfile::SquareShs) {
        s.addField(NumericExprField{QStringLiteral("sectionWidthMm"), QStringLiteral("Width"), mm, 8.0, 500.0, 5.0, m_sectionWidthMm, tabMain});
    } else {
        s.addField(NumericExprField{QStringLiteral("sectionWidthMm"), QStringLiteral("Width"), mm, 8.0, 500.0, 5.0, m_sectionWidthMm, tabMain});
        s.addField(NumericExprField{QStringLiteral("sectionHeightMm"), QStringLiteral("Height"), mm, 8.0, 500.0, 5.0, m_sectionHeightMm, tabMain});
    }
    s.addField(NumericExprField{QStringLiteral("wallMm"), QStringLiteral("Wall"), mm, 0.5, 50.0, 0.5, m_wallMm, tabMain});
    s.addField(SegmentedToggleField{QStringLiteral("role"), QStringLiteral("Role"), kRoleOptions, TubeToolSession::indexFromRole(m_role), tabMain});
    if (m_sectionProfile != TubeCore::TubeSectionProfile::RoundChs) {
        s.addField(SegmentedToggleField{QStringLiteral("alignment"), QStringLiteral("Align"), kAlignOptions, static_cast<int>(m_alignment), tabMain});
        s.addField(NumericExprField{QStringLiteral("rotationDeg"), QStringLiteral("Roll"), deg, -180.0, 180.0, 15.0, m_rotationDeg, tabMain});
    }

    // Tab 2: Raw XYZ coordinates & corner radius (keeps Tab 1 compact with zero scrolling at 1366x768)
    s.addField(NumericExprField{QStringLiteral("startX"), QStringLiteral("Start X"), mm, -1e6, 1e6, 10.0, m_startPoint.x(), tabCoords});
    s.addField(NumericExprField{QStringLiteral("startY"), QStringLiteral("Start Y"), mm, -1e6, 1e6, 10.0, m_startPoint.y(), tabCoords});
    s.addField(NumericExprField{QStringLiteral("startZ"), QStringLiteral("Start Z"), mm, -1e6, 1e6, 10.0, m_startPoint.z(), tabCoords});
    s.addField(NumericExprField{QStringLiteral("endX"), QStringLiteral("End X"), mm, -1e6, 1e6, 10.0, m_endPoint.x(), tabCoords});
    s.addField(NumericExprField{QStringLiteral("endY"), QStringLiteral("End Y"), mm, -1e6, 1e6, 10.0, m_endPoint.y(), tabCoords});
    s.addField(NumericExprField{QStringLiteral("endZ"), QStringLiteral("End Z"), mm, -1e6, 1e6, 10.0, m_endPoint.z(), tabCoords});
    s.addField(NumericExprField{QStringLiteral("cornerRadiusMm"), QStringLiteral("Corner R"), mm, 0.0, 100.0, 0.5, m_cornerRadiusMm, tabCoords});
    s.addField(LiveMetricBanner{QStringLiteral("status"), QStringLiteral("Tube"), liveMetricSeverity(), liveMetricText()});
    return s;
}

void CutWeldTubeTool::enterEditMode(int memberId, const TubeCore::CutWeldMemberSpec& spec)
{
    m_editingMemberId = memberId;
    m_editingName = spec.name;
    m_inputMode = 0;
    m_role = spec.role;
    m_sectionProfile = spec.sectionProfile;
    m_odMm = spec.outerDiameterMm;
    m_sectionWidthMm = spec.sectionWidthMm;
    m_sectionHeightMm = spec.sectionHeightMm;
    m_wallMm = spec.wallThicknessMm;
    m_cornerRadiusMm = spec.cornerRadiusMm;
    m_alignment = spec.alignment;
    m_rotationDeg = spec.rotationDeg;
    m_refUpHint = spec.refUpHint;
    m_startPoint = spec.startPoint;
    m_endPoint = spec.endPoint;
    m_odValid = true;
    m_wallValid = true;
    m_coordsValid = true;
    m_pickCount = 0;
    m_chainSegments.clear();
}

void CutWeldTubeTool::prefillFromCylinder(
    const Eigen::Vector3d& startWorld,
    const Eigen::Vector3d& endWorld,
    double outerDiameterMm,
    double wallThicknessMm)
{
    resetEditState();
    m_inputMode = 0;
    m_sectionProfile = TubeCore::TubeSectionProfile::RoundChs;
    m_startPoint = startWorld;
    m_endPoint = endWorld;
    m_odMm = std::clamp(outerDiameterMm, 6.0, 400.0);
    m_wallMm = std::clamp(wallThicknessMm, 0.5, 0.4 * m_odMm);
    m_odValid = true;
    m_wallValid = true;
    m_coordsValid = true;
    m_pickCount = 2;
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

void CutWeldTubeTool::setSketchChainSegments(
    int sketchId,
    std::vector<TubeCore::StructuralSegmentInput> segments)
{
    m_inputMode = 1;
    m_chainSketchId = sketchId;
    m_chainSegments = std::move(segments);
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

void CutWeldTubeTool::autoPopulateSketchChainIfEmpty()
{
    if (!m_chainSegments.empty() || !m_session || !m_session->partDocument) return;
    const auto sketches = m_session->partDocument->sketches();
    for (auto it = sketches.rbegin(); it != sketches.rend(); ++it) {
        if (!*it) continue;
        auto segs = TubeCore::TubeSectionProfileBuilder::extractSegmentsFromSketch(**it);
        if (!segs.empty()) {
            m_chainSketchId = (*it)->id();
            m_chainSegments = std::move(segs);
            return;
        }
    }
}

void CutWeldTubeTool::resetEditState()
{
    m_editingMemberId = -1;
    m_editingName.clear();
}

void CutWeldTubeTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    m_pickCount = 0;
    if (m_inputMode == 1) autoPopulateSketchChainIfEmpty();
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(m_inputMode == 1
            ? QStringLiteral("Sketch Chain: click any 2D sketch line to populate chain, choose Miter/Butt, then press OK")
            : QStringLiteral("Click Start & End points (or adjust Profile/XYZ), then press OK"));
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

void CutWeldTubeTool::onEntityPicked(const PickHit& hit)
{
    const Eigen::Vector3d pt(hit.worldX, hit.worldY, hit.worldZ);
    if (!pt.allFinite()) return;
    if (m_inputMode == 1) {
        if (m_session && m_session->partDocument && hit.entityId > 0) {
            for (const auto* sk : m_session->partDocument->sketches()) {
                if (!sk) continue;
                if (sk->id() == hit.entityId || sk->entity(hit.entityId) != nullptr) {
                    auto segs = TubeCore::TubeSectionProfileBuilder::extractSegmentsFromSketch(*sk);
                    if (!segs.empty()) {
                        m_chainSketchId = sk->id();
                        m_chainSegments = std::move(segs);
                        if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
                        if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
                        return;
                    }
                }
            }
        }
        return;
    }
    if ((m_pickCount % 2) == 0) m_startPoint = pt; else m_endPoint = pt;
    ++m_pickCount;
    m_coordsValid = true;
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText((m_pickCount % 2) == 1
            ? QStringLiteral("Start point set — click End point or press OK")
            : QStringLiteral("Start & End set — press OK to build Cut-Weld member"));
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

void CutWeldTubeTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = false;
    const QString mm = QStringLiteral("mm");
    const QString deg = QStringLiteral("deg");
    auto setCoord = [&](double& target) {
        const double v = TubeToolSession::parseNumeric(value, mm, ok);
        m_coordsValid = ok;
        if (ok) target = v;
    };

    if (key == QLatin1String("inputMode")) {
        if (const int idx = TubeToolSession::parseChoiceIndex(value, kInputModeOptions); idx >= 0) {
            m_inputMode = idx;
            if (m_inputMode == 1) autoPopulateSketchChainIfEmpty();
        }
    } else if (key == QLatin1String("cornerMode")) {
        if (const int idx = TubeToolSession::parseChoiceIndex(value, kCornerOptions); idx >= 0) {
            m_cornerMode = static_cast<TubeCore::StructuralCornerMode>(idx);
        }
    } else if (key == QLatin1String("sectionProfile")) {
        if (const int idx = TubeToolSession::parseChoiceIndex(value, kProfileOptions); idx >= 0) {
            m_sectionProfile = static_cast<TubeCore::TubeSectionProfile>(idx);
            if (m_sectionProfile == TubeCore::TubeSectionProfile::SquareShs) {
                m_sectionHeightMm = m_sectionWidthMm;
            }
        }
    } else if (key == QLatin1String("role")) {
        if (const int idx = TubeToolSession::parseChoiceIndex(value, kRoleOptions); idx >= 0) {
            m_role = TubeToolSession::roleFromIndex(idx);
        }
    } else if (key == QLatin1String("alignment")) {
        if (const int idx = TubeToolSession::parseChoiceIndex(value, kAlignOptions); idx >= 0) {
            m_alignment = static_cast<TubeCore::ProfileAlignment>(idx);
        }
    } else if (key == QLatin1String("odMm")) {
        const double v = TubeToolSession::parseNumeric(value, mm, ok);
        m_odValid = ok && v > 0.0;
        if (ok) m_odMm = v;
    } else if (key == QLatin1String("sectionWidthMm")) {
        const double v = TubeToolSession::parseNumeric(value, mm, ok);
        m_odValid = ok && v >= 4.0;
        if (ok) {
            m_sectionWidthMm = v;
            if (m_sectionProfile == TubeCore::TubeSectionProfile::SquareShs) m_sectionHeightMm = v;
        }
    } else if (key == QLatin1String("sectionHeightMm")) {
        const double v = TubeToolSession::parseNumeric(value, mm, ok);
        m_odValid = ok && v >= 4.0;
        if (ok) m_sectionHeightMm = v;
    } else if (key == QLatin1String("wallMm")) {
        const double v = TubeToolSession::parseNumeric(value, mm, ok);
        m_wallValid = ok && v > 0.0;
        if (ok) m_wallMm = v;
    } else if (key == QLatin1String("cornerRadiusMm")) {
        const double v = TubeToolSession::parseNumeric(value, mm, ok);
        if (ok && v >= 0.0) m_cornerRadiusMm = v;
    } else if (key == QLatin1String("rotationDeg")) {
        const double v = TubeToolSession::parseNumeric(value, deg, ok);
        if (ok) m_rotationDeg = v;
    } else if (key == QLatin1String("startX")) { setCoord(m_startPoint.x());
    } else if (key == QLatin1String("startY")) { setCoord(m_startPoint.y());
    } else if (key == QLatin1String("startZ")) { setCoord(m_startPoint.z());
    } else if (key == QLatin1String("endX"))   { setCoord(m_endPoint.x());
    } else if (key == QLatin1String("endY"))   { setCoord(m_endPoint.y());
    } else if (key == QLatin1String("endZ"))   { setCoord(m_endPoint.z()); }

    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
    if (m_ctx.requestViewportRefresh) m_ctx.requestViewportRefresh();
}

TubeCore::CutWeldMemberSpec CutWeldTubeTool::buildSpec() const
{
    TubeCore::CutWeldMemberSpec spec;
    spec.role = m_role;
    spec.sectionProfile = m_sectionProfile;
    spec.sectionWidthMm = m_sectionWidthMm;
    spec.sectionHeightMm = (m_sectionProfile == TubeCore::TubeSectionProfile::SquareShs) ? m_sectionWidthMm : m_sectionHeightMm;
    spec.outerDiameterMm = (m_sectionProfile == TubeCore::TubeSectionProfile::RoundChs)
        ? m_odMm : std::min(spec.sectionWidthMm, spec.sectionHeightMm);
    spec.wallThicknessMm = m_wallMm;
    spec.cornerRadiusMm = m_cornerRadiusMm;
    spec.alignment = m_alignment;
    spec.rotationDeg = m_rotationDeg;
    spec.refUpHint = m_refUpHint;
    spec.startPoint = m_startPoint;
    spec.endPoint = m_endPoint;
    if (m_editingMemberId > 0 && !m_editingName.isEmpty()) {
        spec.id = m_editingMemberId;
        spec.name = m_editingName;
    } else {
        const int nextNum = m_session ? (static_cast<int>(m_session->assembly.members().size()) + 1) : 1;
        spec.name = QStringLiteral("%1_%2").arg(kRoleOptions[TubeToolSession::indexFromRole(m_role)]).arg(nextNum);
    }
    return spec;
}

ValidationSummary CutWeldTubeTool::validate() const
{
    if (!m_session) return ValidationSummary::error(QStringLiteral("ERR_NO_SESSION"), QStringLiteral("No active tube session."));
    if (!m_odValid || !m_wallValid || !m_coordsValid) {
        return ValidationSummary::error(QStringLiteral("ERR_INVALID_INPUT"), QStringLiteral("Enter valid numeric dimensions, wall, and XYZ coordinates."));
    }
    const double minOuter = (m_sectionProfile == TubeCore::TubeSectionProfile::RoundChs)
        ? m_odMm
        : std::min(m_sectionWidthMm, (m_sectionProfile == TubeCore::TubeSectionProfile::SquareShs) ? m_sectionWidthMm : m_sectionHeightMm);
    if (2.0 * m_wallMm >= minOuter - 0.1) {
        return ValidationSummary::error(QStringLiteral("ERR_INVALID_WALL"), QStringLiteral("Wall thickness must be less than OD / 2 (or min section / 2)."));
    }
    if (m_inputMode == 1) {
        if (m_chainSegments.empty()) {
            return ValidationSummary::error(QStringLiteral("ERR_EMPTY_SKETCH_CHAIN"), QStringLiteral("Select a 2D Sketch with line segments for Sketch Chain."));
        }
        return ValidationSummary::ok();
    }
    const double len = (m_endPoint - m_startPoint).norm();
    if (!std::isfinite(len) || len < 5.0) {
        return ValidationSummary::error(QStringLiteral("ERR_SHORT_TUBE"), QStringLiteral("Cut-Weld tube length must be at least 5.0 mm."));
    }
    return ValidationSummary::ok();
}

bool CutWeldTubeTool::isReadyToPreview() const { return validate().valid; }

bool CutWeldTubeTool::buildGhostPreview(TubeGhostPreviewData& out) const
{
    if (!isReadyToPreview()) return false;
    const TubeCore::CutWeldMemberSpec spec = buildSpec();
    if (m_inputMode == 1) {
        std::vector<TubeCore::StructuralMemberResult> group;
        QString err;
        if (!TubeCore::TubeSectionProfileBuilder::buildStructuralGroup(m_chainSegments, spec, m_cornerMode, group, err)) {
            return false;
        }
        for (const auto& item : group) {
            if (!item.trimmedShape.IsNull()) out.primaryCyanShapes.push_back(item.trimmedShape);
            out.centerlinePolylines.push_back({item.spec.startPoint, item.spec.endPoint});
        }
        return !out.primaryCyanShapes.empty();
    }
    TopoDS_Shape solid;
    QString err;
    if (!TubeCore::TubeSolidBuilder::buildCutWeldHollowSolid(spec, solid, err) || solid.IsNull()) {
        return false;
    }
    out.primaryCyanShapes.push_back(solid);
    out.centerlinePolylines.push_back({spec.startPoint, spec.endPoint});
    return true;
}

std::unique_ptr<QUndoCommand> CutWeldTubeTool::commit()
{
    if (!isReadyToPreview()) return nullptr;
    const TubeCore::CutWeldMemberSpec spec = buildSpec();
    if (m_inputMode == 1 && m_editingMemberId <= 0) {
        std::vector<TubeCore::StructuralMemberResult> group;
        QString err;
        if (!TubeCore::TubeSectionProfileBuilder::buildStructuralGroup(m_chainSegments, spec, m_cornerMode, group, err) || group.empty()) {
            if (m_ctx.setValidationSummary) {
                m_ctx.setValidationSummary(ValidationSummary::error(QStringLiteral("ERR_CHAIN_BUILD"), err));
            }
            return nullptr;
        }
        const int baseNum = m_session ? (static_cast<int>(m_session->assembly.members().size()) + 1) : 1;
        for (std::size_t i = 0; i < group.size(); ++i) {
            group[i].spec.name = QStringLiteral("%1_%2")
                .arg(kRoleOptions[TubeToolSession::indexFromRole(m_role)]).arg(baseNum + static_cast<int>(i));
        }
        return std::make_unique<AddCutWeldGroupCommand>(
            m_session, std::move(group), QStringLiteral("Add Structural Chain (%1 members)").arg(static_cast<int>(m_chainSegments.size())));
    }

    TopoDS_Shape probeSolid;
    QString buildErr;
    if (!TubeCore::TubeSolidBuilder::buildCutWeldHollowSolid(spec, probeSolid, buildErr) || probeSolid.IsNull()) {
        if (m_ctx.setValidationSummary) {
            m_ctx.setValidationSummary(ValidationSummary::error(
                QStringLiteral("ERR_SOLID_BUILD_FAILED"),
                buildErr.isEmpty() ? QStringLiteral("Failed to build CutWeld hollow solid.") : buildErr));
        }
        return nullptr;
    }
    if (m_editingMemberId > 0) {
        const auto* oldMember = m_session->assembly.member(m_editingMemberId);
        if (!oldMember || oldMember->kind != TubeCore::TubeMemberKind::CutWeldMember) return nullptr;
        const int editId = m_editingMemberId;
        const TubeCore::CutWeldMemberSpec oldSpec = oldMember->cutWeldSpec;
        resetEditState();
        return std::make_unique<UpdateCutWeldTubeCommand>(m_session, editId, oldSpec, spec);
    }
    return std::make_unique<AddCutWeldTubeCommand>(m_session, spec, QStringLiteral("Add Cut-Weld Tube %1").arg(spec.name));
}

void CutWeldTubeTool::onCancel() { resetEditState(); }

QString CutWeldTubeTool::liveMetricText() const
{
    const ValidationSummary v = validate();
    if (!v.valid && !v.diagnostics.empty()) return v.diagnostics.front().message;
    if (m_inputMode == 1) {
        const QString cName = kCornerOptions[std::clamp(static_cast<int>(m_cornerMode), 0, 2)];
        const QString pName = kProfileOptions[std::clamp(static_cast<int>(m_sectionProfile), 0, 2)];
        return QStringLiteral("Sketch Chain: %1 members | %2 | %3 (No CLR/YBC)")
            .arg(static_cast<int>(m_chainSegments.size())).arg(pName, cName);
    }
    const double len = (m_endPoint - m_startPoint).norm();
    if (m_sectionProfile == TubeCore::TubeSectionProfile::SquareShs) {
        return QStringLiteral("Cut-Weld SHS %1\u00D7%1\u00D7%2 | L = %3 mm (No CLR/YBC)")
            .arg(m_sectionWidthMm, 0, 'f', 0).arg(m_wallMm, 0, 'f', 1).arg(len, 0, 'f', 1);
    }
    if (m_sectionProfile == TubeCore::TubeSectionProfile::RectangularRhs) {
        return QStringLiteral("Cut-Weld RHS %1\u00D7%2\u00D7%3 | L = %4 mm (No CLR/YBC)")
            .arg(m_sectionWidthMm, 0, 'f', 0).arg(m_sectionHeightMm, 0, 'f', 0).arg(m_wallMm, 0, 'f', 1).arg(len, 0, 'f', 1);
    }
    return QStringLiteral("Cut-Weld Straight: \u00D8%1\u00D7%2 | L = %3 mm (No CLR/YBC)")
        .arg(m_odMm, 0, 'f', 1).arg(m_wallMm, 0, 'f', 1).arg(len, 0, 'f', 1);
}

DiagnosticSeverity CutWeldTubeTool::liveMetricSeverity() const
{
    return validate().valid ? DiagnosticSeverity::Info : DiagnosticSeverity::Error;
}

std::vector<std::pair<QString, PropertyValue>> CutWeldTubeTool::syncedCardProperties() const
{
    return {{QStringLiteral("startX"), m_startPoint.x()}, {QStringLiteral("startY"), m_startPoint.y()},
            {QStringLiteral("startZ"), m_startPoint.z()}, {QStringLiteral("endX"), m_endPoint.x()},
            {QStringLiteral("endY"), m_endPoint.y()}, {QStringLiteral("endZ"), m_endPoint.z()},
            {QStringLiteral("odMm"), m_odMm}, {QStringLiteral("wallMm"), m_wallMm}};
}

} // namespace TubeCAD::App
