// src/app/ParametricFeatureEditOps.cpp
// Stage 2B: FeatureRegistry-driven In-Place Edit Feature schema binding, dual IEEE-754+Expr ParamBag,
// live B-Rep preview, and canonical CadTransactionUndoCommand commit + FlightRecorder DPO tracking.
#include "ParametricHistoryController.h"

#include "FusionShellController.h"
#include "SolidToolController.h"
#include "viewer/SolidFeaturePreviewOverlay.h"
#include "viewer/VTKViewerWidget.h"

#include <vtkActor.h>
#include <vtkProperty.h>

#include <TubeCAD/App/Commands/CadTransactionUndoCommand.h>
#include <TubeCAD/App/Commands/CommandDescriptor.h>
#include <TubeCAD/App/Commands/PropertySchema.h>
#include <TubeCAD/Model/Documents/PartDocument.h>
#include <TubeCAD/Model/Documents/PartHistoryOps.h>
#include <TubeCAD/Model/Features/CutExtrudeFeature.h>
#include <TubeCAD/Model/Features/ExtrudeFeature.h>
#include <TubeCAD/Model/Features/OffsetFaceFeature.h>
#include <TubeCAD/Model/Parametric/IFeatureDefinition.h>
#include <TubeCAD/Model/Sketch/Sketch.h>
#include <TubeCAD/Model/Transactions/CadTransaction.h>
#include <TubeCAD/UI/Widgets/FloatingCommandCard.h>

#include <QUndoStack>
#include <QUuid>

#include <algorithm>
#include <cmath>

namespace {

int indexInIds(const std::vector<int>& ids, int target)
{
    for (size_t i = 0; i < ids.size(); ++i) {
        if (ids[i] == target) return static_cast<int>(i);
    }
    return 0;
}

QStringList sketchLabelsForIds(TubeCAD::Model::PartDocument* doc, const std::vector<int>& ids)
{
    QStringList out;
    if (doc) {
        for (int id : ids) {
            if (auto* sk = doc->sketch(id)) out.append(sk->name());
        }
    }
    if (out.isEmpty()) out.append(QStringLiteral("(None)"));
    return out;
}

bool looksLikeExpression(const QString& raw)
{
    const QString t = raw.trimmed();
    for (QChar ch : t) {
        if (ch == QLatin1Char('+') || ch == QLatin1Char('*') || ch == QLatin1Char('/') ||
            ch == QLatin1Char('(') || ch == QLatin1Char(')') || ch.isLetter()) {
            return true;
        }
    }
    const int minusPos = t.indexOf(QLatin1Char('-'), 1);
    return minusPos > 0;
}

} // namespace

double ParametricHistoryController::editingWorkingV1() const noexcept
{
    if (m_workingBag.contains(QStringLiteral("offsetMm"))) {
        return m_workingBag.lengthOr(QStringLiteral("offsetMm"), 0.0);
    }
    return m_workingBag.lengthOr(QStringLiteral("depthMm"), 20.0);
}

bool ParametricHistoryController::editingWorkingFlagB() const noexcept
{
    return m_workingBag.boolOr(QStringLiteral("flipDirection"), false);
}

void ParametricHistoryController::openEditFeatureCard(int featureId)
{
    if (m_surfaceEditHandler && m_surfaceEditHandler(featureId)) return;
    if (!m_partDocument || !m_fusionShell || !m_fusionShell->floatingCommandCard()) return;
    auto* f = m_partDocument->feature(featureId);
    if (!f) return;
    const auto* def = TubeCAD::Model::FeatureRegistry::instance().findByFeature(*f);
    if (!def) return;

    if (m_editingFeatureId >= 0 && m_editingFeatureId != featureId) cancelEditIfActive();
    if (m_beforeOpenCardHook) m_beforeOpenCardHook();
    if (m_solidController && m_solidController->hasActiveTool()) m_solidController->cancelActiveTool();
    if (m_vtkWidget && m_vtkWidget->featureShapeActor() && m_vtkWidget->featureShapeActor()->GetProperty()) {
        m_vtkWidget->featureShapeActor()->GetProperty()->SetOpacity(0.24);
    }

    m_editingFeatureId = featureId;
    m_initialBag = def->extractParams(*f);
    m_workingBag = m_initialBag;
    m_splitPlaneShiftMm = 0.0;
    m_sketchChoiceIdsA.clear();
    m_sketchChoiceIdsB.clear();

    TubeCAD::App::CommandDescriptor desc;
    desc.id = QStringLiteral("history.edit_feature");
    desc.label = QStringLiteral("Edit %1").arg(f->name());
    desc.iconPath = def->iconName();

    using namespace TubeCAD::App;
    using TubeCAD::Model::ParamKind;
    PropertySchema schema;
    const QString tid = def->typeId();
    const QString extDirMode = m_workingBag.stringOr(QStringLiteral("directionMode"), QStringLiteral("Normal"));
    const bool isUpToExtrude = (tid == QLatin1String("solid.extrude")) &&
        (extDirMode == QLatin1String("UpToStl") || extDirMode == QLatin1String("UpToBody"));
    const QString patMode = m_workingBag.stringOr(QStringLiteral("mode"), QStringLiteral("Linear"));

    if (tid == QLatin1String("solid.sweep") || tid == QLatin1String("solid.loft")) {
        for (auto* sk : m_partDocument->sketches()) {
            if (!sk) continue;
            if (sk->isClosed()) m_sketchChoiceIdsA.push_back(sk->id());
            m_sketchChoiceIdsB.push_back(sk->id());
        }
    }

    int editableCount = 0;
    for (const auto& spec : def->paramSpecs()) {
        if (!spec.editableInCard) continue;

        if (tid == QLatin1String("solid.extrude")) {
            if (isUpToExtrude && (spec.key == QLatin1String("directionMode") ||
                                  spec.key == QLatin1String("depthMm") ||
                                  spec.key == QLatin1String("depth2Mm"))) {
                continue;
            }
            if (!isUpToExtrude && spec.key == QLatin1String("weldOffsetGapMm")) continue;
        }
        if (tid == QLatin1String("solid.pattern_3d")) {
            if (patMode == QLatin1String("Mirror") &&
                (spec.key == QLatin1String("linearSpacingMm") ||
                 spec.key == QLatin1String("totalAngleDeg") ||
                 spec.key == QLatin1String("count"))) continue;
            if (patMode == QLatin1String("Linear") && spec.key == QLatin1String("totalAngleDeg")) continue;
            if (patMode == QLatin1String("Circular") && spec.key == QLatin1String("linearSpacingMm")) continue;
        }

        switch (spec.kind) {
        case ParamKind::LengthMm:
            schema.addField(NumericExprField{
                spec.key, spec.displayLabel, QStringLiteral("mm"),
                spec.minVal, spec.maxVal, spec.stepVal,
                m_workingBag.lengthOr(spec.key, spec.defaultValue.numberVal)});
            ++editableCount;
            break;
        case ParamKind::AngleDeg:
            schema.addField(NumericExprField{
                spec.key, spec.displayLabel, QStringLiteral("deg"),
                spec.minVal, spec.maxVal, spec.stepVal,
                m_workingBag.angleOr(spec.key, spec.defaultValue.numberVal)});
            ++editableCount;
            break;
        case ParamKind::Integer:
            schema.addField(NumericExprField{
                spec.key, spec.displayLabel, QString(),
                spec.minVal, spec.maxVal, spec.stepVal,
                static_cast<double>(m_workingBag.intOr(spec.key, spec.defaultValue.intVal))});
            ++editableCount;
            break;
        case ParamKind::Boolean:
            schema.addField(CheckboxField{
                spec.key, spec.displayLabel,
                m_workingBag.boolOr(spec.key, spec.defaultValue.boolVal)});
            ++editableCount;
            break;
        case ParamKind::EnumChoice: {
            QStringList opts = spec.enumOptions;
            if (tid == QLatin1String("solid.extrude") && spec.key == QLatin1String("directionMode") && !isUpToExtrude) {
                opts = {QStringLiteral("Normal"), QStringLiteral("Symmetric"), QStringLiteral("TwoSides")};
            }
            const QString cur = m_workingBag.stringOr(spec.key, opts.value(0));
            const int curIdx = std::max(0, static_cast<int>(opts.indexOf(cur)));
            schema.addField(SegmentedToggleField{spec.key, spec.displayLabel, opts, curIdx});
            ++editableCount;
            break;
        }
        case ParamKind::ObjectIdRef:
            if (tid == QLatin1String("solid.sweep")) {
                const auto& choices = (spec.key == QLatin1String("profileSketchId")) ? m_sketchChoiceIdsA : m_sketchChoiceIdsB;
                const int curId = m_workingBag.objectRefOr(spec.key, -1);
                schema.addField(SegmentedToggleField{
                    spec.key, spec.displayLabel,
                    sketchLabelsForIds(m_partDocument, choices),
                    indexInIds(choices, curId)});
                ++editableCount;
            }
            break;
        case ParamKind::ObjectIdList:
            if (tid == QLatin1String("solid.loft") && spec.key == QLatin1String("sectionSketchIds")) {
                const auto ids = m_workingBag.objectListOr(spec.key);
                const QStringList labels = sketchLabelsForIds(m_partDocument, m_sketchChoiceIdsA);
                const size_t secCount = std::max<size_t>(2ULL, ids.size());
                for (size_t si = 0; si < secCount; ++si) {
                    const QString lbl = (si == 0) ? QStringLiteral("Start Section")
                        : ((si + 1ULL == secCount) ? QStringLiteral("End Section")
                                                   : QStringLiteral("Section %1").arg(si + 1ULL));
                    schema.addField(SegmentedToggleField{
                        QStringLiteral("__loftSec_%1").arg(si), lbl, labels,
                        si < ids.size() ? indexInIds(m_sketchChoiceIdsA, ids[si]) : 0});
                    ++editableCount;
                }
            }
            break;
        default:
            break;
        }
    }

    if (tid == QLatin1String("solid.split_body")) {
        m_splitBasePlane = m_initialBag.planeOr(QStringLiteral("splitPlane"), TubeCAD::Geometry::Plane::YZ());
        schema.addField(NumericExprField{
            QStringLiteral("__planeShiftMm"), QStringLiteral("Plane Shift"),
            QStringLiteral("mm"), -10000.0, 10000.0, 1.0, 0.0});
        ++editableCount;
    }

    if (editableCount == 0) {
        m_editingFeatureId = -1;
        if (m_vtkWidget && m_vtkWidget->featureShapeActor() && m_vtkWidget->featureShapeActor()->GetProperty()) {
            m_vtkWidget->featureShapeActor()->GetProperty()->SetOpacity(1.0);
        }
        return;
    }

    const auto children = TubeCAD::Model::PartHistoryOps::allDownstreamDependentsOf(*m_partDocument, featureId);
    int childFeatureCount = 0;
    for (int cid : children) {
        if (m_partDocument->feature(cid) != nullptr) ++childFeatureCount;
    }
    schema.addField(LiveMetricBanner{
        QStringLiteral("edit_info"), QStringLiteral("Rebuild"),
        DiagnosticSeverity::Info,
        QStringLiteral("Editing #%1 (%2) · %3 downstream child feature(s) will auto-recompute")
            .arg(featureId).arg(def->typeId()).arg(childFeatureCount)});

    auto* card = m_fusionShell->floatingCommandCard();
    card->bindSchema(desc, schema);
    card->setValidationSummary(ValidationSummary::ok());
    m_fusionShell->showFloatingCommandCard();
    updateEditFeatureLivePreview();
    emit editSessionChanged();
    emit statusMessage(tr("Edit Feature: %1 — adjust parameters with live preview and click OK (or press D)").arg(f->name()));
}

bool ParametricHistoryController::canInstant3DDriveActiveEdit() const
{
    if (m_editingFeatureId < 0 || !m_partDocument) return false;
    auto* f = m_partDocument->feature(m_editingFeatureId);
    if (auto* ext = dynamic_cast<TubeCAD::Model::ExtrudeFeature*>(f)) {
        return ext->directionMode() != TubeCAD::Model::ExtrudeDirection::UpToStl &&
               ext->directionMode() != TubeCAD::Model::ExtrudeDirection::UpToBody;
    }
    return dynamic_cast<TubeCAD::Model::CutExtrudeFeature*>(f) != nullptr ||
           dynamic_cast<TubeCAD::Model::OffsetFaceFeature*>(f) != nullptr;
}

void ParametricHistoryController::setExternalEditDepthOrOffset(double valMm)
{
    if (!canInstant3DDriveActiveEdit() || !std::isfinite(valMm)) return;
    auto* f = m_partDocument->feature(m_editingFeatureId);
    const bool isOff = (dynamic_cast<TubeCAD::Model::OffsetFaceFeature*>(f) != nullptr);
    const QString key = isOff ? QStringLiteral("offsetMm") : QStringLiteral("depthMm");
    const double clamped = isOff ? std::clamp(valMm, -10000.0, 10000.0) : std::max(0.01, valMm);
    m_workingBag.setLength(key, clamped);
    if (m_fusionShell && m_fusionShell->floatingCommandCard() &&
        m_fusionShell->floatingCommandCard()->commandId() == QLatin1String("history.edit_feature")) {
        m_fusionShell->floatingCommandCard()->syncPropertyValue(key, clamped);
    }
    updateEditFeatureLivePreview();
    emit editSessionChanged();
}

void ParametricHistoryController::updateEditFeatureLivePreview()
{
    if (m_editingFeatureId < 0 || !m_partDocument || !m_solidController || !m_solidController->featurePreviewOverlay()) return;
    auto* f = m_partDocument->feature(m_editingFeatureId);
    const auto* def = f ? TubeCAD::Model::FeatureRegistry::instance().findByFeature(*f) : nullptr;
    if (!f || !def) return;

    TubeCAD::Model::CadWorkspaceContext ctx{m_partDocument.data(), nullptr, nullptr};
    const auto valRes = def->validate(m_workingBag, ctx);
    bool ok = valRes.ok && def->applyParams(*f, m_workingBag, ctx) && f->recompute();
    if (ok) {
        if (const auto* off = dynamic_cast<const TubeCAD::Model::OffsetFaceFeature*>(f);
            off && !m_workingBag.topoRefOr(QStringLiteral("faceRef")).isValidRef() && off->faceRef().isValidRef()) {
            m_workingBag.setTopoRef(QStringLiteral("faceRef"), off->faceRef());
        }
    }
    const QString errMsg = !valRes.ok ? valRes.message : f->errorMessage();
    m_solidController->featurePreviewOverlay()->setPreviewShape(ok ? f->shape() : TopoDS_Shape(), def->isCutFeature());
    if (m_fusionShell && m_fusionShell->floatingCommandCard() &&
        m_fusionShell->floatingCommandCard()->commandId() == QLatin1String("history.edit_feature")) {
        m_fusionShell->floatingCommandCard()->setValidationSummary(
            ok ? TubeCAD::App::ValidationSummary::ok()
               : TubeCAD::App::ValidationSummary::error(
                     !valRes.ok ? valRes.errorCode : QStringLiteral("ERR_REBUILD_FAILED"),
                     errMsg.isEmpty() ? tr("Feature rebuild failed for current parameters") : errMsg));
    }

    // Restore initial canonical ParamBag so Cancel leaves PartDocument untouched until Commit
    def->applyParams(*f, m_initialBag, ctx);
    f->recompute();
}

void ParametricHistoryController::onEditCardPropertyChanged(const QString& key, const QVariant& value)
{
    if (m_editingFeatureId < 0 || !m_partDocument || !m_fusionShell || !m_fusionShell->floatingCommandCard() ||
        m_fusionShell->floatingCommandCard()->commandId() != QLatin1String("history.edit_feature")) return;
    auto* f = m_partDocument->feature(m_editingFeatureId);
    const auto* def = f ? TubeCAD::Model::FeatureRegistry::instance().findByFeature(*f) : nullptr;
    if (!def) return;

    if (key == QLatin1String("__planeShiftMm")) {
        const auto parsed = TubeCAD::Model::ParamExpression::evaluateInUnit(value.toString(), QStringLiteral("mm"));
        if (parsed.has_value() && std::isfinite(*parsed)) {
            m_splitPlaneShiftMm = *parsed;
            const auto n = m_splitBasePlane.normal().normalized();
            m_workingBag.setPlane(QStringLiteral("splitPlane"),
                TubeCAD::Geometry::Plane(m_splitBasePlane.origin() + n * m_splitPlaneShiftMm, n, m_splitBasePlane.xAxis()));
        }
        updateEditFeatureLivePreview();
        emit editSessionChanged();
        return;
    }

    if (key.startsWith(QLatin1String("__loftSec_")) ||
        key == QLatin1String("__loftStartIdx") || key == QLatin1String("__loftEndIdx")) {
        auto ids = m_workingBag.objectListOr(QStringLiteral("sectionSketchIds"));
        if (ids.size() < 2 && m_sketchChoiceIdsA.size() >= 2) ids = {m_sketchChoiceIdsA[0], m_sketchChoiceIdsA[1]};
        size_t slot = 0;
        if (key == QLatin1String("__loftEndIdx")) slot = ids.empty() ? 1 : (ids.size() - 1ULL);
        else if (key.startsWith(QLatin1String("__loftSec_"))) slot = static_cast<size_t>(std::max(0, key.mid(10).toInt()));
        const int idx = value.toInt();
        if (idx >= 0 && static_cast<size_t>(idx) < m_sketchChoiceIdsA.size() && slot < ids.size()) {
            ids[slot] = m_sketchChoiceIdsA[static_cast<size_t>(idx)];
            m_workingBag.setObjectList(QStringLiteral("sectionSketchIds"), std::move(ids));
        }
        updateEditFeatureLivePreview();
        emit editSessionChanged();
        return;
    }

    for (const auto& spec : def->paramSpecs()) {
        if (spec.key != key) continue;
        using TubeCAD::Model::ParamKind;
        switch (spec.kind) {
        case ParamKind::LengthMm: {
            const QString rawStr = value.toString();
            if (const auto pv = TubeCAD::Model::ParamValue::fromLengthExpression(rawStr); pv.has_value()) {
                m_workingBag.setLength(key, pv->numberVal, looksLikeExpression(rawStr) ? pv->expression : std::nullopt);
            }
            break;
        }
        case ParamKind::AngleDeg: {
            const QString rawStr = value.toString();
            if (const auto pv = TubeCAD::Model::ParamValue::fromAngleExpression(rawStr); pv.has_value()) {
                m_workingBag.setAngle(key, pv->numberVal, looksLikeExpression(rawStr) ? pv->expression : std::nullopt);
            }
            break;
        }
        case ParamKind::Integer: {
            const auto parsed = TubeCAD::Model::ParamExpression::evaluateInUnit(value.toString(), QString());
            if (parsed.has_value() && std::isfinite(*parsed)) {
                m_workingBag.setInt(key, static_cast<int>(std::llround(*parsed)));
                if (key == QLatin1String("faceIndex")) m_workingBag.setTopoRef(QStringLiteral("faceRef"), {});
            }
            break;
        }
        case ParamKind::Boolean:
            m_workingBag.setBool(key, value.toBool());
            break;
        case ParamKind::EnumChoice: {
            QStringList opts = spec.enumOptions;
            if (def->typeId() == QLatin1String("solid.extrude") && key == QLatin1String("directionMode")) {
                opts = {QStringLiteral("Normal"), QStringLiteral("Symmetric"), QStringLiteral("TwoSides")};
            }
            const int idx = std::clamp(value.toInt(), 0, std::max(0, static_cast<int>(opts.size()) - 1));
            if (!opts.isEmpty()) m_workingBag.setEnum(key, opts[idx], idx);
            break;
        }
        case ParamKind::ObjectIdRef: {
            const auto& choices = (key == QLatin1String("profileSketchId")) ? m_sketchChoiceIdsA : m_sketchChoiceIdsB;
            const int idx = value.toInt();
            if (idx >= 0 && static_cast<size_t>(idx) < choices.size()) {
                m_workingBag.setObjectRef(key, choices[static_cast<size_t>(idx)]);
            }
            break;
        }
        default:
            break;
        }
        break;
    }

    updateEditFeatureLivePreview();
    emit editSessionChanged();
}

void ParametricHistoryController::commitEditFeatureCard()
{
    if (m_editingFeatureId < 0 || !m_partDocument) return;
    if (m_fusionShell && m_fusionShell->floatingCommandCard() &&
        m_fusionShell->floatingCommandCard()->commandId() != QLatin1String("history.edit_feature")) return;

    const int fid = m_editingFeatureId;
    m_editingFeatureId = -1;
    if (m_vtkWidget && m_vtkWidget->featureShapeActor() && m_vtkWidget->featureShapeActor()->GetProperty()) {
        m_vtkWidget->featureShapeActor()->GetProperty()->SetOpacity(1.0);
    }
    if (m_solidController && m_solidController->featurePreviewOverlay()) {
        m_solidController->featurePreviewOverlay()->clear();
    }
    auto* f = m_partDocument->feature(fid);
    const auto* def = f ? TubeCAD::Model::FeatureRegistry::instance().findByFeature(*f) : nullptr;
    if (!f || !def) return;

    TubeCAD::Model::CadWorkspaceContext ctx{m_partDocument.data(), nullptr, nullptr};
    def->applyParams(*f, m_initialBag, ctx);
    f->recompute();

    const QString label = tr("Edit %1").arg(f->name());
    if (m_undoStack) {
        TubeCAD::Model::CadTransaction tx;
        tx.txId = QStringLiteral("tx_edit_%1_%2").arg(fid).arg(QUuid::createUuid().toString(QUuid::WithoutBraces).left(8));
        tx.actor = TubeCAD::Model::CadActorKind::UserCard;
        tx.intentSummary = label;
        tx.ops.push_back(TubeCAD::Model::UpdateFeatureParamsOp{fid, m_initialBag, m_workingBag});
        QPointer<SolidToolController> sc(m_solidController);
        QPointer<ParametricHistoryController> self(this);
        m_undoStack->push(new TubeCAD::App::CadTransactionUndoCommand(
            m_partDocument, std::move(tx), label, m_flightRecorder, [sc, self]() {
                if (sc) sc->forceRefreshViews();
                if (self) self->syncTreeAndTimelineState();
            }));
    } else {
        def->applyParams(*f, m_workingBag, ctx);
        m_partDocument->markDirty(fid);
        m_partDocument->recompute();
        if (m_solidController) m_solidController->forceRefreshViews();
    }
    if (m_fusionShell) m_fusionShell->hideFloatingCommandCard();
    emit editSessionChanged();
    emit statusMessage(tr("Rebuilt '%1' and downstream dependents").arg(f->name()));
}

void ParametricHistoryController::cancelEditIfActive()
{
    if (m_editingFeatureId < 0) return;
    const int fid = m_editingFeatureId;
    m_editingFeatureId = -1;
    if (m_vtkWidget && m_vtkWidget->featureShapeActor() && m_vtkWidget->featureShapeActor()->GetProperty()) {
        m_vtkWidget->featureShapeActor()->GetProperty()->SetOpacity(1.0);
    }
    if (m_solidController && m_solidController->featurePreviewOverlay()) {
        m_solidController->featurePreviewOverlay()->clear();
    }
    if (m_partDocument) {
        if (auto* f = m_partDocument->feature(fid)) {
            if (const auto* def = TubeCAD::Model::FeatureRegistry::instance().findByFeature(*f)) {
                TubeCAD::Model::CadWorkspaceContext ctx{m_partDocument.data(), nullptr, nullptr};
                def->applyParams(*f, m_initialBag, ctx);
                f->recompute();
            }
        }
    }
    emit editSessionChanged();
}

void ParametricHistoryController::cancelEditFeatureCard()
{
    if (m_editingFeatureId < 0) return;
    if (m_fusionShell && m_fusionShell->floatingCommandCard() &&
        m_fusionShell->floatingCommandCard()->commandId() != QLatin1String("history.edit_feature")) return;
    cancelEditIfActive();
    if (m_fusionShell) m_fusionShell->hideFloatingCommandCard();
    emit statusMessage(tr("Edit Feature cancelled (original parameters preserved)"));
}
