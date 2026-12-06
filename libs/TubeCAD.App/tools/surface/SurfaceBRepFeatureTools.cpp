// libs/TubeCAD.App/tools/surface/SurfaceBRepFeatureTools.cpp
// Layer 4 headless implementations for Overbuild & Trim, Split Panels + Gap & Up-to-Fairing Boss (ZERO QtWidgets/VTK).
#include <surface/SurfaceFitAndBRepTools.h>

#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/SplitPanelsFeature.h>
#include <TubeCAD/Model/Features/SubDSurfaceFeature.h>
#include <TubeCAD/Model/Features/SurfaceTrimFeature.h>
#include <TubeCAD/Model/Sketch/Sketch.h>

#include <algorithm>
#include <cmath>

namespace TubeCAD::App {
namespace {

CommandDescriptor makeBRepToolDesc(const QString& id, const QString& label, const QString& icon, const QString& tooltip)
{
    CommandDescriptor d;
    d.id = id;
    d.label = label;
    d.tab = WorkflowTab::Solid3D;
    d.ribbonGroup = QStringLiteral("Solid & Panels");
    d.iconPath = icon;
    d.tooltip = tooltip;
    return d;
}

QString firstDiagText(const ValidationSummary& v)
{
    if (v.diagnostics.empty()) return QString();
    const auto& d = v.diagnostics.front();
    return d.code.isEmpty() ? d.message : QStringLiteral("%1: %2").arg(d.code, d.message);
}

Model::IFeature* resolveTargetSurfaceFeature(Model::PartDocument* doc, int explicitId)
{
    if (!doc) return nullptr;
    if (explicitId > 0) return doc->feature(explicitId);
    const auto feats = doc->features();
    for (auto it = feats.rbegin(); it != feats.rend(); ++it) {
        if (*it && !(*it)->isSuppressed() && (*it)->hasShape()) {
            if (dynamic_cast<Model::SubDSurfaceFeature*>(*it) || dynamic_cast<Model::SurfaceTrimFeature*>(*it)) {
                return *it;
            }
        }
    }
    for (auto it = feats.rbegin(); it != feats.rend(); ++it) {
        if (*it && !(*it)->isSuppressed() && (*it)->hasShape()) return *it;
    }
    return nullptr;
}

Model::Sketch* resolveLatestSketch(Model::PartDocument* doc, int explicitId)
{
    if (!doc) return nullptr;
    if (explicitId > 0) return doc->sketch(explicitId);
    const auto sks = doc->sketches();
    for (auto it = sks.rbegin(); it != sks.rend(); ++it) {
        if (*it && !(*it)->entities().empty()) return *it;
    }
    return nullptr;
}

class AddSurfaceDocFeatureCmd final : public QUndoCommand {
public:
    AddSurfaceDocFeatureCmd(Model::PartDocument* doc, std::unique_ptr<Model::IFeature> feat, const QString& label)
        : QUndoCommand(label), m_doc(doc), m_featureId(feat ? feat->id() : -1), m_initial(std::move(feat)) {}

    void redo() override
    {
        if (!m_doc) return;
        if (m_initial) {
            m_doc->addFeature(std::move(m_initial));
            m_doc->recompute();
        } else if (m_detached.feature) {
            m_doc->restoreDetachedFeature(std::move(m_detached));
            m_doc->recompute();
        }
    }

    void undo() override
    {
        if (!m_doc || m_featureId < 0) return;
        m_detached = m_doc->detachFeatureForUndo(m_featureId);
        m_doc->recompute();
    }

private:
    QPointer<Model::PartDocument> m_doc;
    int m_featureId = -1;
    std::unique_ptr<Model::IFeature> m_initial;
    Model::DetachedFeatureRecord m_detached;
};

} // namespace

// ============================================================================
// SurfaceOverbuildTrimTool (INS-SF-04/F03)
// ============================================================================

SurfaceOverbuildTrimTool::SurfaceOverbuildTrimTool(std::shared_ptr<SurfaceToolSession> session)
    : m_session(std::move(session))
{}

CommandDescriptor SurfaceOverbuildTrimTool::descriptor() const
{
    return makeBRepToolDesc(QStringLiteral("surf.overbuild_trim"), QStringLiteral("Overbuild & Trim"),
                            QStringLiteral("sf_trim_split"),
                            QStringLiteral("Trim Solid or SurfaceShell cleanly with analytic 2D Sketch"));
}

PropertySchema SurfaceOverbuildTrimTool::propertySchema() const
{
    PropertySchema s;
    s.addField(SegmentedToggleField{QStringLiteral("projectionMode"), QStringLiteral("Projection"),
                                    {QStringLiteral("Forward (+N)"), QStringLiteral("Bidirectional"), QStringLiteral("Custom Dir")},
                                    m_projectionMode});
    s.addField(SegmentedToggleField{QStringLiteral("trimAction"), QStringLiteral("Action"),
                                    {QStringLiteral("Keep Selected"), QStringLiteral("Remove Selected")}, m_trimAction});
    s.addField(NumericExprField{QStringLiteral("fuzzyTolMm"), QStringLiteral("Fuzzy Tolerance"), QStringLiteral("mm"), 1e-4, 0.1, 1e-3, m_fuzzyTolMm});
    return s;
}

void SurfaceOverbuildTrimTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    m_metricText = QStringLiteral("Select Target Body & 2D Trim Sketch (Analytic 2.1x fast path).");
}

void SurfaceOverbuildTrimTool::onEntityPicked(const PickHit& hit)
{
    if (hit.label.startsWith(QLatin1String("sketch_"))) {
        m_sketchId = hit.entityId > 0 ? hit.entityId : hit.label.mid(7).toInt();
    } else if (hit.entityId > 0) {
        m_targetFeatureId = hit.entityId;
    }
}

void SurfaceOverbuildTrimTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = false;
    if (key == QLatin1String("projectionMode")) {
        m_projectionMode = SurfaceToolSession::parseChoiceIndex(value, {QStringLiteral("Forward"), QStringLiteral("Bidirectional"), QStringLiteral("Custom")});
    } else if (key == QLatin1String("trimAction")) {
        m_trimAction = SurfaceToolSession::parseChoiceIndex(value, {QStringLiteral("Keep"), QStringLiteral("Remove")});
    } else if (key == QLatin1String("fuzzyTolMm")) {
        const double v = SurfaceToolSession::parseNumeric(value, QStringLiteral("mm"), ok);
        if (ok) m_fuzzyTolMm = std::clamp(v, 1e-4, 0.1);
    } else if (key == QLatin1String("targetFeatureId")) {
        const double v = SurfaceToolSession::parseNumeric(value, QString(), ok);
        if (ok) m_targetFeatureId = static_cast<int>(v);
    } else if (key == QLatin1String("sketchId")) {
        const double v = SurfaceToolSession::parseNumeric(value, QString(), ok);
        if (ok) m_sketchId = static_cast<int>(v);
    }
}

ValidationSummary SurfaceOverbuildTrimTool::validate() const
{
    if (!m_session || !m_session->partDocument) {
        return ValidationSummary::error(QStringLiteral("ERR_NO_DOC"), QStringLiteral("No PartDocument active."));
    }
    if (!resolveTargetSurfaceFeature(m_session->partDocument, m_targetFeatureId)) {
        return ValidationSummary::error(QStringLiteral("ERR_NO_TARGET"), QStringLiteral("Finish Sub-D into a B-Rep body before Overbuild & Trim."));
    }
    if (!resolveLatestSketch(m_session->partDocument, m_sketchId)) {
        return ValidationSummary::error(QStringLiteral("ERR_NO_SKETCH"), QStringLiteral("Create a 2D Trim Sketch before applying Overbuild & Trim."));
    }
    return ValidationSummary::ok();
}

bool SurfaceOverbuildTrimTool::isReadyToPreview() const { return validate().valid; }

std::unique_ptr<QUndoCommand> SurfaceOverbuildTrimTool::commit()
{
    const auto v = validate();
    if (!v.valid) {
        m_metricSeverity = DiagnosticSeverity::Warning;
        m_metricText = firstDiagText(v);
        return nullptr;
    }
    auto* doc = m_session->partDocument.data();
    auto* target = resolveTargetSurfaceFeature(doc, m_targetFeatureId);
    auto* sk = resolveLatestSketch(doc, m_sketchId);
    const int fid = doc->nextObjectId();
    auto feat = std::make_unique<Model::SurfaceTrimFeature>(fid);
    feat->setName(QStringLiteral("SurfaceTrim%1").arg(fid));
    feat->setTargetBody(target);
    feat->setTrimSketch(sk);
    feat->setProjectionMode(static_cast<SurfaceBRep::ProjectionDirectionMode>(std::clamp(m_projectionMode, 0, 2)));
    feat->setTrimAction(static_cast<SurfaceBRep::TrimActionMode>(std::clamp(m_trimAction, 0, 1)));
    feat->setFuzzyTolMm(m_fuzzyTolMm);
    m_lastDiagnosticCode.clear();
    m_lastOpenEndpoints3D.clear();
    if (!feat->recompute()) {
        m_metricSeverity = DiagnosticSeverity::Error;
        m_lastDiagnosticCode = feat->diagnosticCode();
        m_lastOpenEndpoints3D = feat->openEndpointLocations3D();
        m_metricText = feat->diagnosticCode().isEmpty()
            ? feat->errorMessage()
            : QStringLiteral("%1: %2").arg(feat->diagnosticCode(), feat->errorMessage());
        return nullptr;
    }
    m_metricSeverity = DiagnosticSeverity::Info;
    m_metricText = QStringLiteral("Overbuild & Trim OK (%1 kept piece(s)).").arg(feat->keptPieceCount());
    return std::make_unique<AddSurfaceDocFeatureCmd>(doc, std::move(feat), QStringLiteral("Overbuild & Trim"));
}

void SurfaceOverbuildTrimTool::onCancel() {}

// ============================================================================
// SurfaceSplitPanelsTool (INS-SF-04/F04)
// ============================================================================

SurfaceSplitPanelsTool::SurfaceSplitPanelsTool(std::shared_ptr<SurfaceToolSession> session)
    : m_session(std::move(session))
{}

CommandDescriptor SurfaceSplitPanelsTool::descriptor() const
{
    return makeBRepToolDesc(QStringLiteral("surf.split_panels"), QStringLiteral("Split Panels + Gap"),
                            QStringLiteral("sf_trim_split"),
                            QStringLiteral("Split Master Shell/Solid into multi-body panels with 3-5 mm gap & stable panelUid"));
}

PropertySchema SurfaceSplitPanelsTool::propertySchema() const
{
    PropertySchema s;
    s.addField(NumericExprField{QStringLiteral("panelGapMm"), QStringLiteral("Panel Gap"), QStringLiteral("mm"), 0.5, 20.0, 0.5, m_panelGapMm});
    s.addField(SegmentedToggleField{QStringLiteral("cornerJoinStyle"), QStringLiteral("Corner Join"),
                                    {QStringLiteral("Round"), QStringLiteral("Miter")}, m_cornerJoinStyle});
    return s;
}

void SurfaceSplitPanelsTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    m_metricText = QStringLiteral("Split Panels ready (Gap = %1 mm)").arg(m_panelGapMm, 0, 'f', 2);
}

void SurfaceSplitPanelsTool::onEntityPicked(const PickHit& hit)
{
    if (hit.label.startsWith(QLatin1String("sketch_"))) {
        m_sketchId = hit.entityId > 0 ? hit.entityId : hit.label.mid(7).toInt();
    } else if (hit.entityId > 0) {
        m_targetFeatureId = hit.entityId;
    }
}

void SurfaceSplitPanelsTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = false;
    if (key == QLatin1String("panelGapMm")) {
        const double v = SurfaceToolSession::parseNumeric(value, QStringLiteral("mm"), ok);
        if (ok) m_panelGapMm = v;
    } else if (key == QLatin1String("cornerJoinStyle")) {
        m_cornerJoinStyle = SurfaceToolSession::parseChoiceIndex(value, {QStringLiteral("Round"), QStringLiteral("Miter")});
    } else if (key == QLatin1String("targetFeatureId")) {
        const double v = SurfaceToolSession::parseNumeric(value, QString(), ok);
        if (ok) m_targetFeatureId = static_cast<int>(v);
    } else if (key == QLatin1String("sketchId")) {
        const double v = SurfaceToolSession::parseNumeric(value, QString(), ok);
        if (ok) m_sketchId = static_cast<int>(v);
    }
}

ValidationSummary SurfaceSplitPanelsTool::validate() const
{
    if (!m_session || !m_session->partDocument) {
        return ValidationSummary::error(QStringLiteral("ERR_NO_DOC"), QStringLiteral("No PartDocument active."));
    }
    if (!std::isfinite(m_panelGapMm) || m_panelGapMm <= 0.0) {
        return ValidationSummary::error(QStringLiteral("ERR_INVALID_GAP"), QStringLiteral("Panel gap must be > 0 mm."));
    }
    if (!resolveTargetSurfaceFeature(m_session->partDocument, m_targetFeatureId)) {
        return ValidationSummary::error(QStringLiteral("ERR_NO_TARGET"), QStringLiteral("Finish Sub-D into a Master Shell/Solid first."));
    }
    if (!resolveLatestSketch(m_session->partDocument, m_sketchId)) {
        return ValidationSummary::error(QStringLiteral("ERR_NO_SKETCH"), QStringLiteral("Create a 2D Split Sketch first."));
    }
    return ValidationSummary::ok();
}

bool SurfaceSplitPanelsTool::isReadyToPreview() const { return validate().valid; }

std::unique_ptr<QUndoCommand> SurfaceSplitPanelsTool::commit()
{
    const auto v = validate();
    if (!v.valid) {
        m_metricSeverity = DiagnosticSeverity::Warning;
        m_metricText = firstDiagText(v);
        return nullptr;
    }
    auto* doc = m_session->partDocument.data();
    auto* target = resolveTargetSurfaceFeature(doc, m_targetFeatureId);
    auto* sk = resolveLatestSketch(doc, m_sketchId);
    const int fid = doc->nextObjectId();
    auto feat = std::make_unique<Model::SplitPanelsFeature>(fid);
    feat->setName(QStringLiteral("SplitPanels%1").arg(fid));
    feat->setTargetBody(target);
    feat->setSplitSketch(sk);
    feat->setPanelGapMm(m_panelGapMm);
    feat->setCornerJoinStyle(m_cornerJoinStyle == 1 ? SurfaceBRep::CornerJoinStyle::Miter : SurfaceBRep::CornerJoinStyle::Round);
    feat->setProjectionMode(static_cast<SurfaceBRep::ProjectionDirectionMode>(std::clamp(m_projectionMode, 0, 2)));
    m_lastDiagnosticCode.clear();
    m_lastOpenEndpoints3D.clear();
    if (!feat->recompute()) {
        m_metricSeverity = DiagnosticSeverity::Error;
        m_lastDiagnosticCode = feat->diagnosticCode();
        m_lastOpenEndpoints3D = feat->openEndpointLocations3D();
        m_metricText = feat->diagnosticCode().isEmpty()
            ? feat->errorMessage()
            : QStringLiteral("%1: %2").arg(feat->diagnosticCode(), feat->errorMessage());
        return nullptr;
    }
    m_metricSeverity = DiagnosticSeverity::Info;
    m_metricText = QStringLiteral("Split Panels OK: %1 panels (Gap %2 mm).")
        .arg(feat->panels().size()).arg(feat->measuredGapMeanMm(), 0, 'f', 2);
    return std::make_unique<AddSurfaceDocFeatureCmd>(doc, std::move(feat), QStringLiteral("Split Panels"));
}

void SurfaceSplitPanelsTool::onCancel() {}

// ============================================================================
// SurfaceFairingBossTool (INS-SF-04/F05 — Hero #17, +0.4 mm embed, OuterSkinUntouched)
// ============================================================================

SurfaceFairingBossTool::SurfaceFairingBossTool(std::shared_ptr<SurfaceToolSession> session)
    : m_session(std::move(session))
{}

CommandDescriptor SurfaceFairingBossTool::descriptor() const
{
    return makeBRepToolDesc(QStringLiteral("surf.fairing_boss"), QStringLiteral("Fairing Boss"),
                            QStringLiteral("sf_fairing_boss"),
                            QStringLiteral("1-click Up-to-Fairing Boss (+0.4 mm embed into SubDInnerSkin, OuterSkinUntouched)"));
}

PropertySchema SurfaceFairingBossTool::propertySchema() const
{
    PropertySchema s;
    s.addField(NumericExprField{QStringLiteral("embedMm"), QStringLiteral("Inner Skin Embed"), QStringLiteral("mm"), 0.05, 0.40, 0.05, m_embedMm});
    s.addField(NumericExprField{QStringLiteral("draftAngleDeg"), QStringLiteral("Boss Draft"), QStringLiteral("deg"), 0.0, 10.0, 0.5, m_draftAngleDeg});
    return s;
}

double SurfaceFairingBossTool::detectedLocalThicknessMm() const
{
    if (m_session && m_session->partDocument) {
        if (auto* target = dynamic_cast<Model::SubDSurfaceFeature*>(
                resolveTargetSurfaceFeature(m_session->partDocument, m_targetFeatureId))) {
            if (target->thickenEnabled() && target->thickenOptions().thicknessMm > 0.0) {
                return target->thickenOptions().thicknessMm;
            }
        }
    }
    return (m_session && m_session->thickenOptions.thicknessMm > 0.0) ? m_session->thickenOptions.thicknessMm : 2.50;
}

void SurfaceFairingBossTool::onActivate(ToolContext& ctx)
{
    m_ctx = ctx;
    const double tLocal = detectedLocalThicknessMm();
    const double maxSafe = std::min(0.40, 0.40 * tLocal);
    m_embedMm = std::min(0.40, maxSafe);
    m_metricText = QStringLiteral("\u2713 OuterSkin Safe (t=%1 mm · max embed %2 mm)")
        .arg(tLocal, 0, 'f', 2).arg(maxSafe, 0, 'f', 2);
}

void SurfaceFairingBossTool::onEntityPicked(const PickHit& hit)
{
    if (hit.label.startsWith(QLatin1String("sketch_"))) {
        m_sketchId = hit.entityId > 0 ? hit.entityId : hit.label.mid(7).toInt();
    } else if (hit.entityId > 0) {
        m_targetFeatureId = hit.entityId;
    }
}

void SurfaceFairingBossTool::onPropertyChanged(const QString& key, const PropertyValue& value)
{
    bool ok = false;
    if (key == QLatin1String("embedMm")) {
        const double v = SurfaceToolSession::parseNumeric(value, QStringLiteral("mm"), ok);
        if (ok) m_embedMm = v;
    } else if (key == QLatin1String("draftAngleDeg")) {
        const double v = SurfaceToolSession::parseNumeric(value, QStringLiteral("deg"), ok);
        if (ok) m_draftAngleDeg = std::clamp(v, 0.0, 10.0);
    } else if (key == QLatin1String("targetFeatureId")) {
        const double v = SurfaceToolSession::parseNumeric(value, QString(), ok);
        if (ok) m_targetFeatureId = static_cast<int>(v);
    } else if (key == QLatin1String("sketchId")) {
        const double v = SurfaceToolSession::parseNumeric(value, QString(), ok);
        if (ok) m_sketchId = static_cast<int>(v);
    }
}

ValidationSummary SurfaceFairingBossTool::validate() const
{
    if (!m_session || !m_session->partDocument) {
        return ValidationSummary::error(QStringLiteral("ERR_NO_DOC"), QStringLiteral("No PartDocument active."));
    }
    const double tLocal = detectedLocalThicknessMm();
    const double maxSafe = std::min(0.40, 0.40 * tLocal);
    if (!std::isfinite(m_embedMm) || m_embedMm <= 0.0 || m_embedMm > maxSafe + 1e-6) {
        return ValidationSummary::error(
            QStringLiteral("ERR_BOSS_BREACHED_OUTER_SKIN"),
            QStringLiteral("embed %1 mm exceeds safe limit min(0.40, 0.4*t=%2 mm).").arg(m_embedMm, 0, 'f', 2).arg(maxSafe, 0, 'f', 2));
    }
    if (!resolveTargetSurfaceFeature(m_session->partDocument, m_targetFeatureId)) {
        return ValidationSummary::error(QStringLiteral("ERR_NO_TARGET"), QStringLiteral("Finish a thickened Fairing Solid before adding a Fairing Boss."));
    }
    if (!resolveLatestSketch(m_session->partDocument, m_sketchId)) {
        return ValidationSummary::error(QStringLiteral("ERR_NO_SKETCH"), QStringLiteral("Create a Boss Profile 2D Sketch first."));
    }
    return ValidationSummary::ok();
}

bool SurfaceFairingBossTool::isReadyToPreview() const { return validate().valid; }

std::unique_ptr<QUndoCommand> SurfaceFairingBossTool::commit()
{
    const auto v = validate();
    if (!v.valid) {
        m_metricSeverity = DiagnosticSeverity::Error;
        m_metricText = firstDiagText(v);
        return nullptr;
    }
    auto* doc = m_session->partDocument.data();
    auto* target = resolveTargetSurfaceFeature(doc, m_targetFeatureId);
    auto* sk = resolveLatestSketch(doc, m_sketchId);
    const int fid = doc->nextObjectId();
    auto feat = std::make_unique<Model::ExtrudeFeature>(fid);
    feat->setName(QStringLiteral("FairingBoss%1").arg(fid));
    feat->setSketch(sk);
    feat->setDirectionMode(Model::ExtrudeDirection::UpToBody);
    feat->setMergeTargetFeature(target);
    feat->setUpToBodyShape(target->shape());
    feat->setMergeResult(true);
    feat->setUpToBodyEmbed(m_embedMm);
    feat->setEnforceOuterSkinUntouched(true);
    feat->setDraftAngle(m_draftAngleDeg);
    if (!feat->recompute()) {
        m_metricSeverity = DiagnosticSeverity::Error;
        const QString code = feat->diagnosticCode().isEmpty()
            ? QStringLiteral("ERR_BOSS_BREACHED_OUTER_SKIN") : feat->diagnosticCode();
        m_metricText = QStringLiteral("%1: %2").arg(code, feat->errorMessage());
        return nullptr;
    }
    m_metricSeverity = DiagnosticSeverity::Info;
    m_metricText = QStringLiteral("\u2713 OuterSkin Safe (0% outer touched · embed +%1 mm)").arg(m_embedMm, 0, 'f', 2);
    return std::make_unique<AddSurfaceDocFeatureCmd>(doc, std::move(feat), QStringLiteral("Up-to-Fairing Boss"));
}

void SurfaceFairingBossTool::onCancel() {}

} // namespace TubeCAD::App
