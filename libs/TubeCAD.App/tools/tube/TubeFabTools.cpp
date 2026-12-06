// libs/TubeCAD.App/tools/tube/TubeFabTools.cpp
#include "TubeFabTools.h"

#include <TubeCAD/Model/Features/ImportedBodyFeature.h>
#include <TubeCAD/TubeCore/TubeNotchEngine.h>

#include <BRepBuilderAPI_Copy.hxx>
#include <Standard_Failure.hxx>

#include <Eigen/Geometry>

#include <algorithm>
#include <cmath>
#include <utility>

namespace TubeCAD::App {

namespace {

const QStringList kTabTargetOptions = {
    QStringLiteral("Tube A"),
    QStringLiteral("Tube B"),
    QStringLiteral("Both (A & B)")
};

TopoDS_Shape copyShapeSafe(const TopoDS_Shape& shape)
{
    if (shape.IsNull()) return TopoDS_Shape();
    try {
        BRepBuilderAPI_Copy copier(shape, Standard_True);
        return (copier.IsDone() && !copier.Shape().IsNull()) ? copier.Shape() : TopoDS_Shape();
    } catch (const Standard_Failure&) { return TopoDS_Shape(); }
}

bool findIntersectingPair(const TubeCore::TubeFrameAssembly& assembly, int& outA, int& outB)
{
    const auto& members = assembly.members();
    for (std::size_t i = 0; i < members.size(); ++i) {
        for (std::size_t j = i + 1; j < members.size(); ++j) {
            const double maxD = members[i].boundingRadiusMm() + members[j].boundingRadiusMm() + 5.0;
            if (!TubeCore::TubeNotchEngine::findJunctions(members[i], members[j], maxD).empty()) {
                outA = members[i].id; outB = members[j].id; return true;
            }
        }
    }
    return false;
}

struct TubeSlotUndoSnap {
    int memberId = -1;
    bool prevHasNotch = false;
    TopoDS_Shape prevNotched;
    TopoDS_Shape nextSlotted;
    TopoDS_Shape slotToolShape;
};

class CommitCornerGussetCommand : public QUndoCommand {
public:
    CommitCornerGussetCommand(
        QPointer<Model::PartDocument> doc, std::unique_ptr<Model::IFeature> feature,
        std::shared_ptr<TubeToolSession> session, std::vector<TubeSlotUndoSnap> slotUpdates,
        QString prevSummary, QString summary, const QString& text)
        : QUndoCommand(text), m_doc(std::move(doc)), m_feature(std::move(feature))
        , m_featureId(m_feature ? m_feature->id() : -1), m_session(std::move(session))
        , m_slots(std::move(slotUpdates)), m_prevSummary(std::move(prevSummary)), m_summary(std::move(summary)) {}

    void redo() override {
        if (m_doc) {
            if (m_feature) { m_featureId = m_feature->id(); m_doc->addFeature(std::move(m_feature)); m_doc->recompute(); }
            else if (m_detached.feature) { m_doc->restoreDetachedFeature(std::move(m_detached)); }
        }
        if (m_session) {
            if (!m_slots.empty()) m_prevSlotCuts = m_session->assembly.slotCuts();
            for (const auto& s : m_slots) {
                if (s.memberId > 0 && !s.nextSlotted.IsNull()) {
                    if (!s.slotToolShape.IsNull()) {
                        TubeCore::TubeSlotCutSpec sc;
                        sc.targetMemberId = s.memberId;
                        sc.label = m_summary;
                        sc.slotToolShape = s.slotToolShape;
                        sc.valid = true;
                        m_session->assembly.addSlotCut(sc);
                    }
                    m_session->assembly.setNotchedShape(s.memberId, s.nextSlotted);
                }
            }
            m_session->lastFabSummary = m_summary; m_session->notifyAssemblyChanged();
        }
    }
    void undo() override {
        if (m_doc && m_featureId >= 0) m_detached = m_doc->detachFeatureForUndo(m_featureId);
        if (m_session) {
            if (!m_slots.empty()) m_session->assembly.setSlotCuts(m_prevSlotCuts);
            for (const auto& s : m_slots) {
                if (s.memberId <= 0) continue;
                if (s.prevHasNotch && !s.prevNotched.IsNull()) m_session->assembly.setNotchedShape(s.memberId, s.prevNotched);
                else m_session->assembly.clearNotch(s.memberId);
            }
            m_session->lastFabSummary = m_prevSummary; m_session->notifyAssemblyChanged();
        }
    }
private:
    QPointer<Model::PartDocument> m_doc; std::unique_ptr<Model::IFeature> m_feature;
    Model::DetachedFeatureRecord m_detached;
    int m_featureId = -1;
    std::shared_ptr<TubeToolSession> m_session;
    std::vector<TubeSlotUndoSnap> m_slots;
    std::vector<TubeCore::TubeSlotCutSpec> m_prevSlotCuts;
    QString m_prevSummary, m_summary;
};

} // namespace

CornerGussetTool::CornerGussetTool(std::shared_ptr<TubeToolSession> session)
    : m_session(std::move(session)) { refreshMemberChoices(); recomputePreview(); }

CommandDescriptor CornerGussetTool::descriptor() const
{
    return {
        QStringLiteral("tube.corner_gusset"), QStringLiteral("Corner Gusset"), WorkflowTab::TubeFrame,
        QStringLiteral("Fabricate"), QStringLiteral("gusset"), QString(),
        QStringLiteral("Build laser-cuttable triangular corner gusset plate with optional Tab & Slot"), false
    };
}

void CornerGussetTool::refreshMemberChoices()
{
    m_memberIds.clear(); m_memberLabels.clear();
    if (!m_session) return;
    for (const auto& m : m_session->assembly.members()) {
        m_memberIds.push_back(m.id);
        m_memberLabels.append(m_session->formatMemberChoiceLabel(m));
    }
    if (m_memberIds.size() < 2) { m_tubeAId = m_memberIds.empty() ? -1 : m_memberIds.front(); m_tubeBId = -1; return; }
    const bool valid = m_session->assembly.member(m_tubeAId) && m_session->assembly.member(m_tubeBId) && m_tubeAId != m_tubeBId;
    if (!valid && !findIntersectingPair(m_session->assembly, m_tubeAId, m_tubeBId)) {
        m_tubeAId = m_memberIds[0]; m_tubeBId = m_memberIds[1];
    }
}

int CornerGussetTool::memberIndexForId(int id) const
{
    for (std::size_t i = 0; i < m_memberIds.size(); ++i) if (m_memberIds[i] == id) return static_cast<int>(i);
    return 0;
}

PropertySchema CornerGussetTool::propertySchema() const
{
    PropertySchema s;
    const QString mm = QStringLiteral("mm");
    const QString tabMain = QStringLiteral("Gusset");
    const QString tabSlot = QStringLiteral("Tab & Slot"); // Single & per F3 (FloatingCommandCard escapes automatically!)
    const QStringList labels = m_memberLabels.isEmpty() ? QStringList{QStringLiteral("(No tubes in assembly)")} : m_memberLabels;

    // Tab 1: Gusset geometry & Flip Leg A / B (0 scroll at 1366x768)
    s.addField(SegmentedToggleField{QStringLiteral("tubeAId"), QStringLiteral("Tube A"), labels, memberIndexForId(m_tubeAId), tabMain});
    s.addField(SegmentedToggleField{QStringLiteral("tubeBId"), QStringLiteral("Tube B"), labels, memberIndexForId(m_tubeBId), tabMain});
    s.addField(NumericExprField{QStringLiteral("legLengthMm"), QStringLiteral("Leg Length"), mm, 15.0, 400.0, 5.0, m_legLengthMm, tabMain});
    s.addField(NumericExprField{QStringLiteral("thicknessMm"), QStringLiteral("Thickness"), mm, 1.0, 25.0, 0.5, m_thicknessMm, tabMain});
    s.addField(NumericExprField{QStringLiteral("weldGapMm"), QStringLiteral("Weld Gap"), mm, 0.0, 5.0, 0.25, m_weldGapMm, tabMain});
    s.addField(CheckboxField{QStringLiteral("flipLegA"), QStringLiteral("Flip Leg A"), m_flipLegA, tabMain});
    s.addField(CheckboxField{QStringLiteral("flipLegB"), QStringLiteral("Flip Leg B"), m_flipLegB, tabMain});

    // Tab 2: Relief hole, Nose Chamfer & Interlocking Tab & Slot
    s.addField(NumericExprField{QStringLiteral("lighteningHoleDiaMm"), QStringLiteral("Hole Dia"), mm, 0.0, 120.0, 2.0, m_lighteningHoleDiaMm, tabSlot});
    s.addField(NumericExprField{QStringLiteral("chamferNoseMm"), QStringLiteral("Nose Chamfer"), mm, 0.0, 80.0, 2.0, m_chamferNoseMm, tabSlot});
    s.addField(CheckboxField{QStringLiteral("addTabAndSlot"), QStringLiteral("Add Tab & Slot"), m_addTabAndSlot, tabSlot});
    s.addField(SegmentedToggleField{QStringLiteral("tabTargetMode"), QStringLiteral("Tab Target"), kTabTargetOptions, m_tabTargetMode, tabSlot});
    s.addField(NumericExprField{QStringLiteral("tabWidthMm"), QStringLiteral("Tab Width"), mm, 6.0, 100.0, 2.0, m_tabWidthMm, tabSlot});
    s.addField(NumericExprField{QStringLiteral("tabClearanceMm"), QStringLiteral("Tab Clearance"), mm, 0.0, 0.5, 0.05, m_tabClearanceMm, tabSlot});
    s.addField(LiveMetricBanner{QStringLiteral("status"), QStringLiteral("Gusset"), liveMetricSeverity(), liveMetricText()});
    return s;
}

void CornerGussetTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx; m_pickStep = 0; m_lastError.clear();
    refreshMemberChoices(); recomputePreview();
    if (m_ctx.setPromptText) {
        m_ctx.setPromptText(m_memberIds.size() < 2
            ? QStringLiteral("Add at least 2 intersecting tubes to build a Corner Gusset")
            : QStringLiteral("Select Tube A and Tube B (live 3D gusset preview), then press OK"));
    }
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

void CornerGussetTool::onEntityPicked(const PickHit& hit)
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

void CornerGussetTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    m_lastError.clear();
    const QString mm = QStringLiteral("mm");
    auto parseNum = [&](double lo, double hi, double& dst, bool& validFlag) {
        bool ok = false;
        const double v = TubeToolSession::parseNumeric(value, mm, ok);
        validFlag = ok && v >= lo && v <= hi;
        if (ok) dst = v;
    };
    if (key == QLatin1String("tubeAId")) { if (int id = m_session ? m_session->resolveMemberIdFromChoice(value, m_memberIds) : -1; id > 0) m_tubeAId = id; }
    else if (key == QLatin1String("tubeBId")) { if (int id = m_session ? m_session->resolveMemberIdFromChoice(value, m_memberIds) : -1; id > 0) m_tubeBId = id; }
    else if (key == QLatin1String("legLengthMm")) parseNum(15.0, 400.0, m_legLengthMm, m_legValid);
    else if (key == QLatin1String("thicknessMm")) parseNum(1.0, 25.0, m_thicknessMm, m_thickValid);
    else if (key == QLatin1String("weldGapMm")) parseNum(0.0, 5.0, m_weldGapMm, m_gapValid);
    else if (key == QLatin1String("lighteningHoleDiaMm")) parseNum(0.0, 120.0, m_lighteningHoleDiaMm, m_holeValid);
    else if (key == QLatin1String("chamferNoseMm")) parseNum(0.0, 80.0, m_chamferNoseMm, m_chamferValid);
    else if (key == QLatin1String("addTabAndSlot")) m_addTabAndSlot = TubeToolSession::parseBool(value, m_addTabAndSlot);
    else if (key == QLatin1String("tabTargetMode")) { if (int idx = TubeToolSession::parseChoiceIndex(value, kTabTargetOptions); idx >= 0) m_tabTargetMode = std::clamp(idx, 0, 2); }
    else if (key == QLatin1String("tabWidthMm")) parseNum(6.0, 100.0, m_tabWidthMm, m_tabWidthValid);
    else if (key == QLatin1String("tabClearanceMm")) parseNum(0.0, 0.5, m_tabClearanceMm, m_tabClearValid);
    else if (key == QLatin1String("flipLegA")) m_flipLegA = TubeToolSession::parseBool(value, m_flipLegA);
    else if (key == QLatin1String("flipLegB")) m_flipLegB = TubeToolSession::parseBool(value, m_flipLegB);
    recomputePreview();
}

void CornerGussetTool::recomputePreview()
{
    m_junctionFound = false; m_previewAngleDeg = 0.0;
    if (!m_session) return;
    const auto* tA = m_session->assembly.member(m_tubeAId);
    const auto* tB = m_session->assembly.member(m_tubeBId);
    if (!tA || !tB || tA->id == tB->id) return;
    const double maxD = tA->boundingRadiusMm() + tB->boundingRadiusMm() + std::max(5.0, m_weldGapMm + 2.0);
    const auto junctions = TubeCore::TubeNotchEngine::findJunctions(*tA, *tB, maxD);
    if (junctions.empty()) return;
    m_junctionFound = true; m_previewAngleDeg = junctions.front().intersectionAngleDeg;
}

ValidationSummary CornerGussetTool::validate() const
{
    if (!m_session || !m_session->partDocument) return ValidationSummary::error(QStringLiteral("ERR_NO_PART_DOCUMENT"), QStringLiteral("Active PartDocument is required to store gusset solid."));
    if (m_session->assembly.members().size() < 2) return ValidationSummary::error(QStringLiteral("ERR_NEED_TWO_TUBES"), QStringLiteral("Need >= 2 tubes in assembly."));
    const auto* tA = m_session->assembly.member(m_tubeAId);
    const auto* tB = m_session->assembly.member(m_tubeBId);
    if (!tA || !tB || tA->id == tB->id) return ValidationSummary::error(QStringLiteral("ERR_SELECT_DISTINCT"), QStringLiteral("Select 2 distinct tubes (Tube A and Tube B)."));
    if (!m_legValid || !m_thickValid || !m_gapValid || !m_holeValid || !m_chamferValid) return ValidationSummary::error(QStringLiteral("ERR_INVALID_GUSSET_PARAMS"), QStringLiteral("Check gusset leg length, thickness, weld gap, chamfer, and hole diameter."));
    if (m_addTabAndSlot && (!m_tabWidthValid || !m_tabClearValid || m_tabWidthMm >= m_legLengthMm - 4.0)) return ValidationSummary::error(QStringLiteral("ERR_INVALID_TAB_PARAMS"), QStringLiteral("Tab width must fit within leg length and clearance in [0.0, 0.5] mm."));
    if (!m_junctionFound) return ValidationSummary::error(QStringLiteral("ERR_TUBES_DO_NOT_INTERSECT"), QStringLiteral("Selected tubes do not form an intersecting corner junction."));
    if (m_previewAngleDeg < 10.0) return ValidationSummary::error(QStringLiteral("ERR_PARALLEL_TUBES"), QStringLiteral("Tubes are nearly parallel (< 10 deg); cannot build corner gusset."));
    return ValidationSummary::ok();
}

bool CornerGussetTool::isReadyToPreview() const { return validate().valid; }

bool CornerGussetTool::buildGhostPreview(TubeGhostPreviewData& out) const
{
    if (!isReadyToPreview() || !m_session) return false;
    const auto* tA = m_session->assembly.member(m_tubeAId);
    const auto* tB = m_session->assembly.member(m_tubeBId);
    if (!tA || !tB) return false;
    TubeCore::CornerGussetRequest gusReq{
        m_legLengthMm, m_thicknessMm, m_weldGapMm, m_lighteningHoleDiaMm,
        m_flipLegA, m_flipLegB, m_chamferNoseMm, m_tabTargetMode};
    const auto gusRes = TubeCore::CornerGussetBuilder::buildCornerGusset(*tA, *tB, gusReq);
    if (!gusRes.success || gusRes.gussetShape.IsNull()) return false;
    out.primaryCyanShapes.push_back(gusRes.gussetShape);
    return true;
}

std::unique_ptr<QUndoCommand> CornerGussetTool::commit()
{
    if (!isReadyToPreview() || !m_session || !m_session->partDocument) return nullptr;
    const auto* tA = m_session->assembly.member(m_tubeAId);
    const auto* tB = m_session->assembly.member(m_tubeBId);
    if (!tA || !tB) return nullptr;

    TubeCore::CornerGussetRequest gusReq{
        m_legLengthMm, m_thicknessMm, m_weldGapMm, m_lighteningHoleDiaMm,
        m_flipLegA, m_flipLegB, m_chamferNoseMm, m_tabTargetMode};
    const TubeCore::CornerGussetResult gusRes = TubeCore::CornerGussetBuilder::buildCornerGusset(*tA, *tB, gusReq);
    if (!gusRes.success || gusRes.gussetShape.IsNull()) {
        m_lastError = gusRes.message.isEmpty() ? gusRes.errorCode : gusRes.message;
        if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(ValidationSummary::error(gusRes.errorCode.isEmpty() ? QStringLiteral("ERR_GUSSET_FAILED") : gusRes.errorCode, m_lastError));
        return nullptr;
    }

    TopoDS_Shape finalPlate = gusRes.gussetShape;
    std::vector<TubeSlotUndoSnap> slotUpdates;

    if (m_addTabAndSlot) {
        const double maxD = tA->boundingRadiusMm() + tB->boundingRadiusMm() + std::max(5.0, m_weldGapMm + 2.0);
        const auto junctions = TubeCore::TubeNotchEngine::findJunctions(*tA, *tB, maxD);
        const Eigen::Vector3d pJ = gusRes.junctionPoint, tDirA = gusRes.dirA.normalized(), tDirB = gusRes.dirB.normalized();
        const double sinA = std::max(1e-6, tDirA.cross(tDirB).norm());
        const Eigen::Vector3d mA = (tDirB - tDirB.dot(tDirA) * tDirA).normalized();
        const Eigen::Vector3d mB = (tDirA - tDirA.dot(tDirB) * tDirB).normalized();
        const Eigen::Vector3d ptOnA = junctions.empty() ? pJ : junctions.front().pointOnA;
        const Eigen::Vector3d ptOnB = junctions.empty() ? pJ : junctions.front().pointOnB;
        const double oA = (ptOnA - pJ).dot(mA) + tA->directionalHalfExtentMm(mA) + m_weldGapMm;
        const double oB = (ptOnB - pJ).dot(mB) + tB->directionalHalfExtentMm(mB) + m_weldGapMm;
        const Eigen::Vector3d v0 = pJ + (oB / sinA) * tDirA + (oA / sinA) * tDirB;

        auto applyOneSide = [&](const TubeCore::TubeFrameMember* tube, const Eigen::Vector3d& legDir,
                                const Eigen::Vector3d& inwardNorm) -> bool {
            const Eigen::Vector3d edgeMid = v0 + 0.5 * m_legLengthMm * legDir;
            TubeCore::TabAndSlotRequest tsReq;
            tsReq.contactPoint = edgeMid - m_weldGapMm * inwardNorm;
            tsReq.tabProtrudeDir = -inwardNorm;
            tsReq.tabWidthDir = legDir;
            tsReq.tabWidthMm = m_tabWidthMm;
            tsReq.tabDepthMm = std::max(1.0, tube->wallThicknessMm());
            tsReq.plateThicknessMm = m_thicknessMm;
            tsReq.fitClearanceMm = m_tabClearanceMm;
            const auto tsRes = TubeCore::TabAndSlotBuilder::applyTabAndSlot(finalPlate, tube->activeShape(), tsReq);
            if (!tsRes.success || tsRes.tabbedPlateShape.IsNull() || tsRes.slottedReceiverShape.IsNull()) {
                m_lastError = tsRes.message.isEmpty() ? tsRes.errorCode : tsRes.message;
                if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(ValidationSummary::error(tsRes.errorCode.isEmpty() ? QStringLiteral("ERR_TAB_SLOT_FAILED") : tsRes.errorCode, m_lastError));
                return false;
            }
            finalPlate = tsRes.tabbedPlateShape;
            slotUpdates.push_back({
                tube->id,
                tube->hasNotch,
                tube->hasNotch ? copyShapeSafe(tube->notchedShape) : TopoDS_Shape(),
                tsRes.slottedReceiverShape,
                copyShapeSafe(tsRes.slotToolShape)
            });
            return true;
        };

        if ((m_tabTargetMode == 0 || m_tabTargetMode == 2) && !applyOneSide(tA, tDirA, mA)) return nullptr;
        if ((m_tabTargetMode == 1 || m_tabTargetMode == 2) && !applyOneSide(tB, tDirB, mB)) return nullptr;
    }

    auto feature = std::make_unique<Model::ImportedBodyFeature>(m_session->partDocument->nextObjectId());
    feature->setName(QStringLiteral("CornerGusset_%1_%2").arg(m_tubeAId).arg(m_tubeBId));
    feature->setImportedShape(finalPlate);
    const QString summary = m_addTabAndSlot
        ? QStringLiteral("Corner Gusset + Tab & Slot (%1) created (#%2 / #%3, t=%4 mm)")
            .arg(kTabTargetOptions.value(m_tabTargetMode)).arg(m_tubeAId).arg(m_tubeBId).arg(m_thicknessMm, 0, 'f', 1)
        : QStringLiteral("Corner Gusset created (#%1 / #%2, %3 deg, t=%4 mm)").arg(m_tubeAId).arg(m_tubeBId).arg(gusRes.cornerAngleDeg, 0, 'f', 1).arg(m_thicknessMm, 0, 'f', 1);
    return std::make_unique<CommitCornerGussetCommand>(
        m_session->partDocument, std::move(feature), m_session, std::move(slotUpdates),
        m_session->lastFabSummary, summary, summary);
}

void CornerGussetTool::onCancel() {}

QString CornerGussetTool::liveMetricText() const
{
    if (!m_lastError.isEmpty()) return m_lastError;
    const ValidationSummary v = validate();
    if (!v.valid && !v.diagnostics.empty()) return v.diagnostics.front().message;
    const QString tabTag = m_addTabAndSlot
        ? QStringLiteral(" | Tab %1 mm (\u00B1%2)").arg(m_tabWidthMm, 0, 'f', 0).arg(m_tabClearanceMm, 0, 'f', 2) : QString();
    return QStringLiteral("Corner %1\u00B0 | Leg %2 | t=%3 | Gap %4 mm%5")
        .arg(m_previewAngleDeg, 0, 'f', 1).arg(m_legLengthMm, 0, 'f', 0)
        .arg(m_thicknessMm, 0, 'f', 1).arg(m_weldGapMm, 0, 'f', 1).arg(tabTag);
}

DiagnosticSeverity CornerGussetTool::liveMetricSeverity() const
{
    return (m_lastError.isEmpty() && validate().valid) ? DiagnosticSeverity::Info : DiagnosticSeverity::Error;
}

std::vector<std::pair<QString, PropertyValue>> CornerGussetTool::syncedCardProperties() const
{
    return {{QStringLiteral("tubeAId"), memberIndexForId(m_tubeAId)}, {QStringLiteral("tubeBId"), memberIndexForId(m_tubeBId)}};
}

void CornerGussetTool::refreshFromAssembly() { m_lastError.clear(); refreshMemberChoices(); recomputePreview(); }

void CornerGussetTool::prefillForTune(
    int tubeAId, int tubeBId, double legLengthMm, double thicknessMm,
    double weldGapMm, double lighteningHoleDiaMm, double chamferNoseMm,
    bool addTabAndSlot, int tabTargetMode, double tabWidthMm,
    double tabClearanceMm, bool flipLegA, bool flipLegB)
{
    m_lastError.clear();
    refreshMemberChoices();
    if (m_session && m_session->assembly.member(tubeAId)) m_tubeAId = tubeAId;
    if (m_session && m_session->assembly.member(tubeBId)) m_tubeBId = tubeBId;
    m_legLengthMm = std::clamp(legLengthMm, 15.0, 400.0);
    m_thicknessMm = std::clamp(thicknessMm, 1.0, 25.0);
    m_weldGapMm = std::clamp(weldGapMm, 0.0, 5.0);
    m_lighteningHoleDiaMm = std::clamp(lighteningHoleDiaMm, 0.0, 120.0);
    m_chamferNoseMm = std::clamp(chamferNoseMm, 0.0, 80.0);
    m_addTabAndSlot = addTabAndSlot;
    m_tabTargetMode = std::clamp(tabTargetMode, 0, 2);
    m_tabWidthMm = std::clamp(tabWidthMm, 6.0, 100.0);
    m_tabClearanceMm = std::clamp(tabClearanceMm, 0.0, 0.5);
    m_flipLegA = flipLegA;
    m_flipLegB = flipLegB;
    m_legValid = m_thickValid = m_gapValid = m_holeValid = m_chamferValid = m_tabWidthValid = m_tabClearValid = true;
    recomputePreview();
    if (m_ctx.setValidationSummary) m_ctx.setValidationSummary(validate());
}

} // namespace TubeCAD::App
